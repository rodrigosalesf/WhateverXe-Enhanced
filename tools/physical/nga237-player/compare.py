#!/usr/bin/env python3
"""Compare the same XePlayer build with Core Video and direct IOSurface imports."""

import argparse
import json
import os
from pathlib import Path
import subprocess


def require(condition, detail):
    if not condition:
        raise RuntimeError(detail)


def run_case(player, out, name, clip, motion, direct, layout):
    mode = "direct" if direct else "corevideo"
    log = out / f"{name}-{mode}.txt"
    env = dict(os.environ, WEX_DIRECT_IOSURFACE="1" if direct else "0")
    with log.open("x", encoding="utf-8") as stream:
        status = subprocess.run([str(player), "--smoke", "6", "--trace", *motion, str(clip)],
                                env=env, stdout=stream, stderr=stream, check=False, timeout=25).returncode
    result = next((json.loads(line) for line in reversed(log.read_text().splitlines()) if line.startswith("{")), None)
    require(status == 0 and result and result["smokePassed"], f"{log}: smoke failed")
    imports = result["planeImport"]
    require(imports["requested"] is direct and imports["samples"] >= 20, f"{log}: wrong import route")
    require(imports["directFrames"] == (imports["samples"] if direct else 0), f"{log}: mixed import route")
    require(imports["fallbackFrames"] == 0, f"{log}: fallback used")
    require(result["positivePresentationTimes"] >= 20 and result["appBlits"] == 0, f"{log}: missing presentation proof")
    require(any(f"/{layout}/" in value for value in result["formats"]), f"{log}: wrong pixel format")
    if "--frame-gen" in motion:
        require(result["frameGeneration"]["presentedGenerated"] >= 20, f"{log}: Motion path did not execute")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("nv12", type=Path)
    parser.add_argument("p010", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--include-motion", action="store_true", help="also require a successful generated-frame control")
    options = parser.parse_args()
    out = options.output.resolve()
    out.mkdir()
    build = options.build.resolve()
    player = build / "XePlayer"
    cases = [
        ("nv12", options.nv12.resolve(), [], 875704438),
        ("p010", options.p010.resolve(), ["--ten"], 2016686640),
    ]
    if options.include_motion:
        cases.append(("nv12-motion", options.nv12.resolve(), ["--frame-gen", str(build / "Motion.metallib")], 875704438))
    results = {}
    for index, (name, clip, arguments, layout) in enumerate(cases):
        results[name] = {}
        for direct in ([False, True] if index % 2 == 0 else [True, False]):
            result = run_case(player, out, name, clip, arguments, direct, layout)
            mode = "direct" if direct else "corevideo"
            results[name][mode] = result
            print(f"PASS {name} {mode} presented={result['positivePresentationTimes']} "
                  f"imports={result['planeImport']['samples']} "
                  f"generated={result.get('frameGeneration', {}).get('presentedGenerated', 0)}", flush=True)
    (out / "summary.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
