#!/usr/bin/env python3
"""Analyze offline presentation or VBlank timestamps, not GPU command timings."""
import argparse
import json
import math
from pathlib import Path
import sys

if __package__:
    from .capture_json import unique_object
else:
    from capture_json import unique_object

MAX_INPUT = 4 * 1024 * 1024
MAX_SAMPLES = 60000
MAX_DURATION_NS = 24 * 60 * 60 * 10**9
SOURCES = {"presentation", "vblank", "synthetic"}


def is_long_gap(gap_ns, numerator, denominator):
    # Use the exact rational period, including at the strict 1.5-period boundary.
    return 2 * gap_ns * numerator > 3 * 10**9 * denominator


def normalized_refresh(refresh, *, cvtime=False):
    if not isinstance(refresh, dict) or set(refresh) != {"numerator", "denominator"}:
        raise ValueError("invalid refresh ratio")
    n, d = refresh["numerator"], refresh["denominator"]
    # CVDisplayLink exports the exact nominal period as Int32 scale / Int64 value.
    # A valid rate of at least 1 Hz bounds both terms by the scale.
    max_scale, max_value = (2**31 - 1, 2**31 - 1) if cvtime else (1_000_000, 10_000)
    if (type(n) is not int or type(d) is not int or
            not 1 <= n <= max_scale or not 1 <= d <= max_value or not d <= n <= 1000 * d):
        raise ValueError("refresh out of range")
    divisor = math.gcd(n, d)
    return n // divisor, d // divisor


def timestamp_intervals(samples):
    if not isinstance(samples, list) or not 2 <= len(samples) <= MAX_SAMPLES:
        raise ValueError("invalid sample count")
    if any(type(t) is not int or not 0 <= t < 2**63 for t in samples):
        raise ValueError("invalid timestamp")
    duration = samples[-1] - samples[0]
    if not 0 < duration <= MAX_DURATION_NS:
        raise ValueError("invalid duration")
    intervals = [b - a for a, b in zip(samples, samples[1:])]
    if any(gap <= 0 for gap in intervals):
        raise ValueError("timestamps must be strictly increasing")
    return intervals, duration


def analyze(trace, *, cvtime=False):
    if not isinstance(trace, dict) or set(trace) != {"source", "refresh", "timestamps_ns"}:
        raise ValueError("invalid trace schema")
    source, refresh, samples = (trace[k] for k in ("source", "refresh", "timestamps_ns"))
    if not isinstance(source, str) or source not in SOURCES:
        raise ValueError("unsupported timestamp source")
    n, d = normalized_refresh(refresh, cvtime=cvtime)
    intervals, duration = timestamp_intervals(samples)
    count = len(intervals)
    sorted_gaps = sorted(intervals)
    long_gaps = consecutive = longest = 0
    for gap in intervals:
        if is_long_gap(gap, n, d):
            long_gaps += 1
            consecutive += 1
            longest = max(longest, consecutive)
        else:
            consecutive = 0
    median = (sorted_gaps[(count - 1) // 2] + sorted_gaps[count // 2]) / 2
    p95 = sorted_gaps[(95 * count + 99) // 100 - 1]
    return {
        "schema": 1, "source": source,
        "refresh": {"numerator": n, "denominator": d},
        "samples": len(samples), "intervals": count, "duration_ns": duration,
        "nominal_period_ms": round(1000 * d / n, 6),
        "observed_event_rate_hz": round(count * 10**9 / duration, 6),
        "interval_ms": {
            "min": round(sorted_gaps[0] / 10**6, 6),
            "median": round(median / 10**6, 6),
            "p95": round(p95 / 10**6, 6),
            "p99": round(sorted_gaps[(99 * count + 99) // 100 - 1] / 10**6, 6),
            "max": round(sorted_gaps[-1] / 10**6, 6),
        },
        "max_consecutive_long_gaps": longest,
        "long_gaps": long_gaps, "long_gap_fraction": round(long_gaps / count, 6),
        "limitations": [
            "Caller-declared source and fixed nominal refresh are unverified.",
            "Use one continuous capture; never join sessions or reset epochs.",
            "Long gap means strictly more than 1.5 nominal periods; not a dropped-frame count.",
            "VBlank event rate is not application FPS. Variable refresh and capture loss may affect intervals.",
            "No GPU command completion latency is interpreted as presentation timing.",
        ],
    }


def compare(reference, candidate):
    if reference["source"] != candidate["source"] or reference["refresh"] != candidate["refresh"]:
        raise ValueError("incompatible source or nominal refresh")
    return {
        "status": "conditional-comparison",
        "reference": reference, "candidate": candidate,
        "candidate_minus_reference": {
            "median_interval_ms": round(candidate["interval_ms"]["median"] - reference["interval_ms"]["median"], 6),
            "p95_interval_ms": round(candidate["interval_ms"]["p95"] - reference["interval_ms"]["p95"], 6),
            "p99_interval_ms": round(candidate["interval_ms"]["p99"] - reference["interval_ms"]["p99"], 6),
            "long_gap_fraction": round(candidate["long_gap_fraction"] - reference["long_gap_fraction"], 6),
        },
        "limitations": "Equivalent workload, capture conditions, duration and device are not established by this tool; no performance improvement is inferred.",
    }


def load(path):
    # The offline CLI reads the trace selected by its caller.
    with Path(path).open("rb") as stream:
        data = stream.read(MAX_INPUT + 1)
    if len(data) > MAX_INPUT:
        raise ValueError("input exceeds limit")
    return analyze(json.loads(data, object_pairs_hook=unique_object))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", help="JSON presentation/VBlank timestamp trace")
    parser.add_argument("--reference", help="optional baseline JSON trace")
    args = parser.parse_args()
    try:
        report = load(args.trace)
        if args.reference:
            report = compare(load(args.reference), report)
    except (OSError, ValueError, RecursionError):
        parser.exit(2, "Invalid or incompatible frame timing trace.\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
