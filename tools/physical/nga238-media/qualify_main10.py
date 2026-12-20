#!/usr/bin/env python3
"""Exercise the installed exporter with independent FFmpeg encode and readback."""
import argparse
import json
import statistics
import subprocess
from fractions import Fraction
from pathlib import Path
from struct import unpack_from

WIDTH, HEIGHT, FRAMES = 512, 128, 24
LUMA_SAMPLES = WIDTH * HEIGHT
CHROMA_SAMPLES = LUMA_SAMPLES // 4


def run(*args, reject=False):
    result = subprocess.run(args, capture_output=True, timeout=90, check=False)
    if (result.returncode == 0) == reject:
        raise RuntimeError(result.stderr.decode(errors="replace") or f"Unexpected exit status: {args[0]}")
    return result.stderr if reject else result.stdout


def probe(path):
    data = json.loads(run("ffprobe", "-v", "error", "-count_frames", "-show_streams", "-of", "json", path))
    video, = (stream for stream in data["streams"] if stream["codec_type"] == "video")
    audio, = (stream for stream in data["streams"] if stream["codec_type"] == "audio")
    frame_data = json.loads(run(
        "ffprobe", "-v", "error", "-select_streams", "v:0",
        "-show_entries", "frame=best_effort_timestamp", "-of", "json", path
    ))
    time_base = Fraction(video["time_base"])
    timestamps = [int(frame["best_effort_timestamp"]) * time_base for frame in frame_data["frames"]]
    return video, audio, timestamps


def readback(path):
    raw = run("ffmpeg", "-v", "error", "-i", path, "-map", "0:v:0", "-frames:v", "1",
              "-pix_fmt", "yuv420p10le", "-f", "rawvideo", "-")
    # Read the middle line so the metric excludes top and bottom frame edges.
    luma = unpack_from(f"<{WIDTH}H", raw, LUMA_SAMPLES)
    u = unpack_from(f"<{CHROMA_SAMPLES}H", raw, 2 * LUMA_SAMPLES)
    v = unpack_from(f"<{CHROMA_SAMPLES}H", raw, 2 * (LUMA_SAMPLES + CHROMA_SAMPLES))
    chroma_distance = statistics.mean(abs(x - 512) for plane in (u, v) for x in plane)
    return luma, chroma_distance


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def qualify(exporter, registry, out):
    out.mkdir()
    source = out / "source.mp4"
    run("ffmpeg", "-v", "error",
        "-f", "lavfi", "-i",
        f"nullsrc=s={WIDTH}x{HEIGHT}:r=24:d=1,format=yuv420p10le,geq=lum='320+X/4':cb=568:cr=464",
        "-f", "lavfi", "-i", "sine=frequency=880:sample_rate=48000:duration=1",
        "-c:v", "libx265", "-x265-params", "log-level=error:lossless=1:chromaloc=0",
        "-tag:v", "hvc1", "-pix_fmt", "yuv420p10le", "-colorspace", "bt709",
        "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv", "-c:a", "aac", source)
    reference, reference_chroma = readback(source)
    require(len(set(reference)) == 128 and reference_chroma == 52, "Invalid source fixture")
    _, _, reference_timestamps = probe(source)
    require(reference_timestamps == [Fraction(i, 24) for i in range(FRAMES)], "Invalid fixture cadence")
    results = {}
    for name, flags, saturation in (
        ("legacy", [], "1"), ("main10", ["--main10"], "1"), ("monochrome", ["--main10"], "0")
    ):
        output = out / f"{name}.mp4"
        render = json.loads(run(exporter, "--metal", registry, *flags, saturation, "0", source, output))
        video, audio, timestamps = probe(output)
        require(registry.lower() in render["renderer"].lower(), "Wrong Metal device")
        require((video["width"], video["height"], video["avg_frame_rate"], int(video["nb_read_frames"]))
                == (WIDTH, HEIGHT, "24/1", FRAMES), f"{name}: video dimensions or cadence changed")
        require(timestamps == reference_timestamps, f"{name}: presentation timestamps changed")
        require(audio["codec_name"] == "aac" and abs(float(audio["duration"]) - 1.0) < 0.05,
                f"{name}: missing or shortened audio")

        luma, chroma = readback(output)
        levels = len(set(luma))
        mae = statistics.mean(abs(a - b) for a, b in zip(luma, reference, strict=True))
        if flags:
            require(video["codec_name"] == "hevc" and video["pix_fmt"] == "yuv420p10le"
                    and video["profile"] == "Main 10", f"{name}: missing HEVC Main 10")
            require(all(video[key] == "bt709" for key in ("color_space", "color_transfer", "color_primaries"))
                    and video["color_range"] == "tv" and video["chroma_location"] == "left",
                    f"{name}: changed color metadata")
        if name == "legacy":
            require(video["pix_fmt"] == "yuv420p" and levels <= 40, "Legacy 8-bit control changed")
        elif name == "main10":
            require(levels >= 115 and mae <= 2 and abs(chroma - reference_chroma) <= 2,
                    "Ten-bit export failed the precision or chroma readback")
        else:
            require(chroma <= 2, "Monochrome effect was not applied")
        results[name] = dict(render=render, profile=video["profile"], lumaLevels=levels,
                             lumaMAE=mae, chromaDistance=chroma, frames=int(video["nb_read_frames"]),
                             audioDuration=float(audio["duration"]), timestampsMatched=True)

    denied = out / "denied.mp4"
    message = run(exporter, "--metal", registry, "--main10", "1", "0",
                  out / "legacy.mp4", denied, reject=True)
    require(b"The input must" in message and not denied.exists(), "Accepted eight-bit input")
    target = out / "main10.mp4"
    original = target.read_bytes()
    run(exporter, "--metal", registry, "--main10", "1", "0", source, target, reject=True)
    require(target.read_bytes() == original and not list(out.glob(".wex-export-*")),
            "Output conflict changed files or leaked staging data")
    report = {"registryID": registry, "sourceLumaLevels": len(set(reference)), "results": results,
              "rejected8BitInput": True, "preservedExistingOutput": True}
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exporter", type=Path)
    parser.add_argument("registry")
    parser.add_argument("new_output_directory", type=Path)
    args = parser.parse_args()
    qualify(args.exporter.resolve(), args.registry, args.new_output_directory)
