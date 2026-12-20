#!/usr/bin/env python3
"""Compare native and synthetic playback of the same bounded WXF1 input."""

import argparse
import json
from pathlib import Path
import struct
import subprocess


def fixture():
    stream = bytearray()
    for index in range(72):
        stamp = round(index * 1_000_000 / 30)
        stream.extend(struct.pack("<8I", 0x31465857, 64, 48, 8, 709, 8, stamp, 0))
        stream.extend(bytes(16 + ((x + index * 2 + y) % 192) for y in range(48) for x in range(64)))
        stream.extend(bytes([90, 168]) * (64 * 48 // 4))
    stream.extend(struct.pack("<8I", 0x31444e45, 0, 0, 0, 0, 0, 0, 0))
    return stream


def check(control, candidate, evidence):
    evidence.mkdir(parents=True, exist_ok=False)
    original = fixture()
    results = {}
    for name, build, enabled in (
        ("native", control, False), ("previous", control, True), ("candidate", candidate, True)
    ):
        flags = ["--frame-gen", build / "Motion.metallib"] if enabled else []
        log = evidence / f"{name}.log"
        with log.open("w") as out:
            subprocess.run([build / "XePlayer", "--stream", "--trace", "--smoke", "8", *flags],
                           input=original, stdout=out, stderr=out, timeout=18, check=True)
        metrics = json.loads(log.read_text().splitlines()[-1])
        if not metrics["smokePassed"] or not metrics["stream"]["cleanEnd"] or metrics["stream"]["pending"]:
            raise RuntimeError(f"{name}: did not drain a valid input, see {log}")
        results[name] = metrics
        print(name, metrics["distinctFreshPTS"], metrics.get("frameGeneration", {}).get("presentedGenerated", 0),
              metrics["stream"]["skippedLate"])
    (evidence / "summary.json").write_text(json.dumps(results, indent=2) + "\n")
    result = results["candidate"]
    if result["stream"]["skippedLate"] or result["distinctFreshPTS"] < 71:
        raise RuntimeError("The candidate did not preserve the WXF1 originals")
    if not result["frameGeneration"]["presentedGenerated"]:
        raise RuntimeError("The control did not cover an admitted midpoint")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("control", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("evidence", type=Path)
    args = parser.parse_args()
    check(args.control.resolve(), args.candidate.resolve(), args.evidence.resolve())
