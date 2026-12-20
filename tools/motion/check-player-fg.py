#!/usr/bin/env python3
"""Run a bounded XePlayer color and pacing smoke matrix on the connected display."""

import argparse
import csv
import json
from pathlib import Path
import subprocess


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", *args], check=True, timeout=45)


def clips(out):
    paths = {}
    for width, height, fps in ((640, 360, 24), (640, 360, 30), (640, 360, 60), (1920, 1080, 30)):
        label = f"{height}p{fps}"
        target = out / f"{label}.mp4"
        ffmpeg("-f", "lavfi", "-i", f"testsrc2=size={width}x{height}:rate={fps}",
               "-f", "lavfi", "-i", "sine=frequency=523:sample_rate=48000",
               "-t", "8", "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p",
               "-c:a", "aac", "-movflags", "+faststart", target)
        paths[label] = target

    target = out / "cut.mp4"
    ffmpeg("-f", "lavfi", "-i", "color=red:size=640x360:rate=30:d=3",
           "-f", "lavfi", "-i", "color=cyan:size=640x360:rate=30:d=4",
           "-filter_complex", "[0:v][1:v]concat=n=2:v=1:a=0",
           "-c:v", "libx264", "-preset", "ultrafast", "-pix_fmt", "yuv420p", target)
    paths["cut"] = target

    for label, primaries, transfer, matrix in (
        ("p010-sdr", "bt709", "bt709", "bt709"),
        ("p010-pq", "bt2020", "smpte2084", "bt2020nc"),
    ):
        target = out / f"{label}.mp4"
        ffmpeg("-f", "lavfi", "-i", "testsrc2=size=640x360:rate=30", "-t", "8",
               "-vf", "format=yuv420p10le", "-c:v", "libx265", "-preset", "ultrafast",
               "-x265-params", "pools=2:log-level=error", "-color_primaries", primaries,
               "-color_trc", transfer, "-colorspace", matrix, "-tag:v", "hvc1", target)
        paths[label] = target
    return paths


def validate(build, output):
    output.mkdir(parents=True, exist_ok=False)
    sources = clips(output)
    motion = ["--frame-gen", build / "Motion.metallib"]
    cases = (
        ("baseline-30", "360p30", [], False, False),
        ("motion-24", "360p24", motion, True, False),
        ("motion-30", "360p30", motion, True, False),
        ("motion-60", "360p60", motion, False, False),
        ("motion-1080p30", "1080p30", motion, True, False),
        ("p010-native", "p010-sdr", [*motion, "--ten"], False, False),
        ("p010-motion", "p010-sdr", [*motion, "--p010-fg"], True, False),
        ("p010-pq-native", "p010-pq", [*motion, "--p010-fg"], False, False),
        ("hard-cut", "cut", motion, False, True),
    )
    summary = {}
    for label, source, options, should_generate, should_hold in cases:
        log = output / f"{label}.log"
        with log.open("x") as stream:
            result = subprocess.run([build / "XePlayer", "--smoke", "6", "--trace", *options, sources[source]],
                                    stdout=stream, stderr=stream, timeout=20)
        lines = log.read_text().splitlines()
        data = next((json.loads(line) for line in reversed(lines) if line.startswith("{")), None)
        if result.returncode or not data or not data["smokePassed"]:
            raise RuntimeError(f"{label}: playback smoke failed. See {log}")
        fg = data.get("frameGeneration", {})
        if should_generate != (fg.get("presentedGenerated", 0) >= 20):
            raise RuntimeError(f"{label}: unexpected number of generated frames. See {log}")
        if (not should_generate and fg.get("presentedGenerated", 0) != 0) or fg.get("failures", 0):
            raise RuntimeError(f"{label}: native fallback or GPU failed. See {log}")
        if should_hold and (not fg.get("presentedSceneHolds") or not fg.get("presentedUnchangedHolds")):
            raise RuntimeError(f"{label}: expected a cut hold and unchanged holds. See {log}")
        if label.startswith("p010-") and not any("/2016686640/" in tag for tag in data["formats"]):
            raise RuntimeError(f"{label}: decoder did not deliver video-range P010. See {log}")
        if fg.get("presentedUnqualified", 0):
            raise RuntimeError(f"{label}: unqualified drawables were counted. See {log}")

        header = next(index for index, line in enumerate(lines) if line.startswith("frame,pts_s"))
        rows = csv.DictReader(lines[header:-1])
        observed_pts = [float(row["pts_s"]) for row in rows if row["pts_s"] and row["redraw"] == "false"]
        if any(a >= b for a, b in zip(observed_pts, observed_pts[1:])):
            raise RuntimeError(f"{label}: presented PTS did not increase within this linear playback. See {log}")
        summary[label] = data
        print(f"PASS {label}: {data['positivePresentationTimes']} presented, "
              f"{fg.get('presentedGenerated', 0)} generated, {fg.get('presentedSceneHolds', 0)} holds", flush=True)
    (output / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="directory from build-player.sh")
    parser.add_argument("evidence", type=Path, help="new directory for fixtures and results")
    args = parser.parse_args()
    validate(args.build.resolve(), args.evidence.resolve())
