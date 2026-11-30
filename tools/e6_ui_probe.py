#!/usr/bin/env python3
"""Analyze bounded presentation receipts; no inferred WindowServer or app launch FPS."""
import argparse
import json
import math
from pathlib import Path
import statistics
import sys

import frame_pacing_probe as pacing


def number(value):
    return type(value) in (int, float) and math.isfinite(value)


def analyze(data):
    if data.get("schema") != 1 or data.get("workload") != "windowed-clear-v1":
        raise ValueError("unsupported probe")
    attempts, submitted = data["attempts"], data["submitted"]
    if (type(attempts) is not int or type(submitted) is not int or
            not 0 < submitted <= attempts <= 90 or len(data["rows"]) != submitted):
        raise ValueError("invalid sample counts")
    start, ready = data["started_s"], data["queue_ready_s"]
    if not number(start) or not number(ready) or not 0 < start <= ready:
        raise ValueError("invalid host clock")
    if data["same_display"] is not True or data["command_errors"] != 0:
        raise ValueError("display changed or command error")
    stamps, gpu = [], []
    for index, row in enumerate(data["rows"]):
        if row["index"] != index:
            raise ValueError("invalid submission order")
        stamp = row.get("presented_s")
        if stamp is not None:
            if not number(stamp) or (stamp != 0 and stamp < ready):
                raise ValueError("invalid presentation time")
            if stamp:
                stamps.append(round(stamp * 1e9))
        duration = row.get("gpu_ms")
        if duration is not None:
            if not number(duration) or duration < 0:
                raise ValueError("invalid GPU duration")
            gpu.append(duration)
    if len(stamps) < 2:
        raise ValueError("insufficient presented frames")
    report = pacing.analyze({"source": "presentation", "refresh": data["refresh"],
                             "timestamps_ns": stamps})
    hz = data["refresh_hz"]
    if not number(hz) or hz < 0:
        raise ValueError("invalid CoreGraphics refresh")
    report["mode_refresh_hz"] = hz
    report["mode_refresh_consistent"] = (
        None if hz == 0 else abs(hz - data["refresh"]["numerator"] /
                                 data["refresh"]["denominator"]) <= 0.1)
    report["attempts"] = attempts
    report["submitted"] = submitted
    report["presented"] = len(stamps)
    report["missing_or_zero_presentation"] = submitted - len(stamps)
    report["queue_ready_ms"] = round((ready - start) * 1000, 3)
    report["first_present_ms"] = round((stamps[0] / 1e9 - start) * 1000, 3)
    report["gpu_duration_samples"] = len(gpu)
    report["gpu_median_ms"] = round(statistics.median(gpu), 3) if gpu else None
    report["status"] = "bounded-observation-not-qualification"
    report["limitations"].append(
        "Simple clear workload; not whole-desktop FPS or third-party app launch. "
        "Missing callbacks and zero presentations remain unresolved, not a drop count.")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    try:
        if args.capture.stat().st_size > 256 * 1024:
            raise ValueError("capture too large")
        report = analyze(json.loads(args.capture.read_text()))
    except (OSError, ValueError, KeyError, TypeError, AttributeError, OverflowError, RecursionError):
        parser.exit(2, "Invalid or incomplete bounded presentation capture.\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
