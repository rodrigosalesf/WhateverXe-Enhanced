#!/usr/bin/env python3
"""Qualify an unpacked System Ascension candidate without changing system settings."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys


def run(argv, log, timeout=90, env=None):
    result = subprocess.run([str(item) for item in argv], capture_output=True, text=True, timeout=timeout, env=env)
    log.write_text(result.stdout + result.stderr)
    if result.returncode != 0:
        raise RuntimeError(f"{argv[0]} exited {result.returncode}; see {log}")
    return result.stdout


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def probe(video):
    stdout = subprocess.check_output(["ffprobe", "-v", "error", "-count_frames", "-show_streams",
                                      "-of", "json", str(video)], timeout=60)
    streams = json.loads(stdout)["streams"]
    track, = [stream for stream in streams if stream["codec_type"] == "video"]
    return {"width": track["width"], "height": track["height"], "frames": int(track["nb_read_frames"]),
            "fps": track["avg_frame_rate"], "codec": track["codec_name"], "pixel_format": track["pix_fmt"],
            "audio": sum(stream["codec_type"] == "audio" for stream in streams)}


def pixels(video):
    return subprocess.check_output(["ffmpeg", "-v", "error", "-threads", "1", "-i", str(video),
                                    "-map", "0:v:0", "-vf", "fps=1,scale=64:36",
                                    "-pix_fmt", "rgb24", "-f", "rawvideo", "-"], timeout=60)


def chroma(image):
    return sum(max(rgb) - min(rgb) for rgb in zip(image[::3], image[1::3], image[2::3])) / (len(image) // 3)


def latency(values):
    def nearest(p):
        ordered = sorted(values)
        return ordered[max(0, (len(ordered) * p + 99) // 100 - 1)]

    return dict(samples_ms=values, p50_ms=statistics.median(values),
                p95_ms=nearest(95), p99_ms=nearest(99))


def qualify_media(root, out, registry, runs, preview):
    require(shutil.which("ffmpeg") and shutil.which("ffprobe"),
            "FFmpeg and FFprobe are required for the independent video comparator")
    out.mkdir()
    exporter = root / "media/bin/wex_video_effect"
    source = root / "fixtures/nv12.mp4"
    main10 = root / "fixtures/main10-sdr.mp4"
    results = {"source": probe(source), "main10_source": probe(main10), "pairs": []}

    def export(label, source, backend):
        rendered = out / f"{label}.mp4"
        output = run([exporter, *backend, "0", "0", source, rendered], out / f"{label}.txt", 120)
        report = next(json.loads(line) for line in reversed(output.splitlines()) if line.startswith("{"))
        info = probe(rendered)
        original = probe(source)
        require(report["filteredCallbacks"] >= original["frames"],
                f"{label}: composition did not process all source frames")
        if "--metal" in backend:
            require(registry.lower() in report["renderer"].lower(), f"{label}: mismatched Metal registry")
        else:
            require(report["renderer"] == "Core Image software renderer", f"{label}: wrong reference")
        for key in ("width", "height", "frames", "fps", "audio"):
            require(info[key] == original[key], f"{label}: output changed {key}")
        rgb = pixels(rendered)
        require(rgb and len(rgb) % (64 * 36 * 3) == 0 and chroma(rgb) < 1,
                f"{label}: output was not monochrome")
        return dict(samples=info, render=report, chroma=chroma(rgb)), rgb

    require(chroma(pixels(source)) > 12, "source is unsuitable as a nontrivial color control")
    for index in range(runs):
        pair = {}
        images = {}
        modes = {"metal": ["--metal", registry], "software": ["--cpu"]}
        for name in (("metal", "software") if index % 2 == 0 else ("software", "metal")):
            pair[name], images[name] = export(f"pair-{index + 1}-{name}", source, modes[name])
        require(len(images["metal"]) == len(images["software"]), "comparison yielded different frame counts")
        error = sum(abs(a - b) for a, b in zip(images["metal"], images["software"])) / len(images["metal"])
        require(error <= 2, f"Metal and software video outputs diverged (RGB MAE {error:.3f})")
        pair["rgb_mae"] = error
        results["pairs"].append(pair)

    results["timing"] = {
        mode: latency([pair[mode]["render"]["elapsedMs"] for pair in results["pairs"]])
        for mode in ("metal", "software")
    }
    require("10" in results["main10_source"]["pixel_format"], "missing Main10 comparison fixture")
    results["main10"], _ = export("main10-metal", main10, ["--metal", registry])

    # Invalid input and publication conflicts must leave the filesystem unchanged.
    candidate = out / "pair-1-metal.mp4"
    original = digest(candidate)
    denied = out / "invalid-parameters.mp4"
    for params, output in ((["nan", "0"], denied), (["0", "0"], candidate)):
        attempted = subprocess.run([exporter, "--metal", registry, *params, source, output],
                                   capture_output=True, text=True, timeout=20)
        require(attempted.returncode != 0 and not denied.exists() and digest(candidate) == original,
                "exporter did not preserve output on rejected input")
    require(not list(out.glob(".wex-export-*")), "export staging directory leaked")

    results["preview"] = "not requested"
    if preview:
        application = root / "media/WexVideoPreview.app/Contents/MacOS/WexVideoPreview"
        evidence = run([application, "--smoke", source], out / "preview.txt", 35)
        require("readback frames=12" in evidence and registry.lower() in evidence.lower(),
                "AVPlayerView did not confirm filtered frames on the requested device")
        results["preview"] = "12 composed AVPlayerView frames read back"
        player = root / "renaissance/player"
        motion_env = dict(os.environ, WEX_MOTION_BATCHED="1", WEX_DIRECT_IOSURFACE="0")
        evidence = run([player / "XePlayer", "--gpu", registry, "--smoke", "6", "--trace",
                        "--frame-gen", player / "Motion.metallib", source],
                       out / "xeplayer.txt", 35, env=motion_env)
        smoke = next(json.loads(line) for line in reversed(evidence.splitlines()) if line.startswith("{"))
        motion = smoke["frameGeneration"]
        require(smoke["smokePassed"] and int(smoke["registryID"], 16) == int(registry, 16)
                and motion["flowEncoding"] == "batched" and motion["presentedGenerated"] > 20
                and not motion["failures"] and not motion["fallbacks"],
                "XePlayer Motion did not present generated frames through the batched runtime")
        results["xeplayer"] = {"presented": smoke["positivePresentationTimes"],
                               "generated": motion["presentedGenerated"], "mode": motion["flowEncoding"]}
    return results


def qualify(root, out, registry, runs, preview, main10=False):
    out.mkdir()
    run(["shasum", "-a", "256", "-c", root / "SHA256SUMS.txt"],
        out / "candidate-hashes.txt")
    report = {"registry": registry, "candidate": "user-space experimental", "stages": {}}

    def stage(name, command, timeout=90):
        output = run(command, out / f"{name}.txt", timeout)
        report["stages"][name] = output.strip()
        return output

    stage("os", ["sw_vers"])
    stage("loaded-kexts", ["kmutil", "showloaded", "--list-only"])
    stage("display", ["system_profiler", "SPDisplaysDataType", "-detailLevel", "mini"])
    stage("pipeline-host", [root / "pipeline/wex_pipeline", "--host"])
    stage("pipeline", [root / "pipeline/wex_pipeline", registry, root / "pipeline/Pipeline.metallib"])
    stage("renaissance-runtime", [root / "renaissance/verify-runtime.sh", root / "renaissance/runtime",
                                  registry, out / "renaissance"], 120)

    archive = out / "semantic.wexcl"
    for mode in ("write", "read"):
        stage(f"pf-{mode}", [sys.executable, root / "pf/lift.py", root / "pf/wex_gen12_disassemble",
                             root / "pf/fillBatch.gen12", root / "pf/wex_pf_fill",
                             registry, mode, archive])
        fingerprint = digest(archive)
        if mode == "write":
            write_fingerprint = fingerprint
        else:
            require(write_fingerprint == fingerprint, "semantic archive changed during reopen")
    report["media"] = qualify_media(root, out / "media", registry, runs, preview)
    if main10:
        main10_evidence = out / "main10"
        stage("qualify-main10", [
            sys.executable, root / "media/qualify_main10.py", root / "media/bin/wex_video_effect",
            registry, main10_evidence,
        ], timeout=360)
        report["main10"] = json.loads((main10_evidence / "report.json").read_text())
    report["limits"] = {"native_icb": "unqualified", "native_metal_archive": "unqualified",
                        "raw_isa": "not submitted", "system_wide": "unqualified"}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("registry")
    parser.add_argument("output", type=Path)
    parser.add_argument("--pairs", type=int, default=1)
    parser.add_argument("--preview", action="store_true", help="also open the candidate preview and verify its readback")
    parser.add_argument("--main10", action="store_true", help="also qualify 10-bit export with FFmpeg and libx265")
    args = parser.parse_args()
    if not re.fullmatch(r"0x[0-9a-fA-F]+", args.registry) or int(args.registry, 16) == 0:
        parser.error("provide the exact hexadecimal Metal registry ID")
    if args.pairs < 1:
        parser.error('select at least one benchmark pair')
    root, out = args.candidate.resolve(), args.output.resolve()
    if out.exists():
        parser.error('evidence directory must not exist')
    try:
        # All manifest names are bundle-relative. Preserve absolute evidence paths.
        os.chdir(root)
        result = qualify(root, out, args.registry, args.pairs, args.preview, args.main10)
        (out / "report.json").write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps({"status": "pass", "report": str(out / "report.json"), "media": result["media"]}))
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        if out.is_dir():
            (out / "failure.json").write_text(json.dumps({"status": "failed", "error": str(error)}) + "\n")
        parser.exit(1, f"FAIL {error}\n")


if __name__ == "__main__":
    main()
