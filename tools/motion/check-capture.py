#!/usr/bin/env python3
"""Replay one selected fixture window with the same workload and display."""

import argparse
import json
from pathlib import Path
import subprocess
import time


def check(app, fixture, output, video, modes, source_kind):
    root = app / "Contents"
    executable = root / "MacOS/WEXMotion"
    library = root / "Resources/Motion.metallib"
    output.mkdir(parents=True, exist_ok=False)
    source = subprocess.Popen([fixture, *([video] if video else [])])
    try:
        target = None
        for _ in range(15):
            listing = subprocess.check_output([executable, "--list"], text=True, timeout=9)
            target = next((line.split("\t")[0] for line in listing.splitlines()
                           if line.endswith("\tWEX Independent Source")), None)
            if target is not None and source_kind != "window":
                listing = subprocess.check_output([executable, "--list-sources"], text=True, timeout=9)
                prefix = f"app:{source.pid}:" if source_kind == "application" else "display:"
                target = next((line.split("\t")[0] for line in listing.splitlines()
                               if line.startswith(prefix)), None)
            if target is not None:
                break
            time.sleep(0.2)
        if target is None:
            raise RuntimeError("Controlled source window was not listed")

        options_by_mode = {
            "auto": ["--fg"],
            "cap30": ["--fg", "--source-30"],
            "native": ["--source-30"],
        }
        for name in modes:
            options = options_by_mode[name]
            path = output / (name + ".log")
            with path.open("w") as log:
                subprocess.run([executable, target, library, "easu", "--smoke", "180", *options],
                               stdout=log, stderr=log, timeout=30, check=True)
            data = json.loads(path.read_text().splitlines()[-1])
            rows = data["presentationsKindHostArrival"]
            times = sorted(row[1] for row in rows)
            gaps = sorted((b - a) * 1000 for a, b in zip(times, times[1:]))
            lags = sorted((row[1] - row[2]) * 1000 for row in rows)
            if name == "cap30" and data["generated"] < 30:
                raise RuntimeError(f"{name}: too few synthetic presentations for the controlled source")
            if name == "native" and data["generated"]:
                raise RuntimeError("Generated frame in native control")
            print(name, "originals", data["native"], "generated", data["generated"],
                  "replaced", data["capture"]["replaced"], "P95 interval", round(gaps[-10], 2),
                  "P95 arrival-to-present", round(lags[-10], 2),
                  "presentations/s", round((len(times) - 1) / (times[-1] - times[0]), 2), flush=True)
    finally:
        source.terminate()
        source.wait(timeout=5)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--video", type=Path, help="AVKit fixture source, a local unprotected video")
    parser.add_argument("--modes", nargs="+", choices=["auto", "cap30", "native"],
                        default=["auto", "cap30", "native"])
    parser.add_argument("--source", choices=["window", "application", "display"], default="window")
    args = parser.parse_args()
    check(args.app.resolve(), args.fixture.resolve(), args.output.resolve(),
          args.video.resolve() if args.video else None, args.modes, args.source)
