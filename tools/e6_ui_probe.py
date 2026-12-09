#!/usr/bin/env python3
"""Analyze bounded presentation receipts; no inferred WindowServer or app launch FPS."""
import argparse
import json
import math
from pathlib import Path
import statistics
import sys

if __package__:
    from . import frame_pacing_probe as pacing
else:
    import frame_pacing_probe as pacing

STAGE_TIMINGS = ("drawable_acquire_ms", "command_setup_ms", "post_setup_to_commit_ms",
                 "kernel_schedule_ms", "completion_lock_wait_ms")
COMMAND_TIMINGS = ("gpu_ms", "prepare_ms", "commit_to_present_ms",
                   "commit_to_completion_callback_ms", "commit_to_completion_entry_ms")
TIMING_KEYS = COMMAND_TIMINGS + STAGE_TIMINGS


def number(value):
    return type(value) in (int, float) and math.isfinite(value)


def summary(values):
    if not values:
        return None
    ordered = sorted(values)
    count = len(ordered)
    return {"samples": count, "median": round(statistics.median(ordered), 3),
            "p95": round(ordered[(95 * count + 99) // 100 - 1], 3),
            "p99": round(ordered[(99 * count + 99) // 100 - 1], 3)}


def stage_timing_samples(rows):
    """Keep unsupported or missing stage timings unknown, not zero."""
    values = {key: [] for key in STAGE_TIMINGS}
    for row in rows:
        for key in STAGE_TIMINGS:
            value = optional_duration(row, key)
            if value is not None:
                values[key].append(value)
    return {key: summary(samples) for key, samples in values.items()}


def capture_counts(data):
    if type(data.get("schema")) is not int or data["schema"] != 1 or data.get("workload") != "windowed-clear-v1":
        raise ValueError("unsupported probe")
    attempts, submitted = data["attempts"], data["submitted"]
    if (type(attempts) is not int or type(submitted) is not int or
            not 0 < submitted <= attempts <= 90 or len(data["rows"]) != submitted):
        raise ValueError("invalid sample counts")
    return attempts, submitted


def presentation_time(row, ready):
    stamp = row.get("presented_s")
    if stamp is None:
        return None
    if not number(stamp) or (stamp != 0 and stamp < ready):
        raise ValueError("invalid presentation time")
    return stamp


def optional_duration(row, key):
    value = row.get(key)
    if value is not None and (not number(value) or value < 0):
        raise ValueError(f"invalid {key} duration")
    return value


def completion_timings(row, commit):
    done = row.get("completed_s")
    if done is None:
        return None, None
    if commit is None or not number(done) or done < commit:
        raise ValueError("invalid completion clock")
    recorded = (done - commit) * 1000
    lock_wait = optional_duration(row, "completion_lock_wait_ms")
    if lock_wait is None:
        return recorded, None
    if lock_wait > recorded:
        raise ValueError("invalid completion lock duration")
    # completed_s is recorded after acquiring the receipt lock.
    return recorded, recorded - lock_wait


def presentation_latency(stamp, commit):
    if commit is None or not stamp:
        return None
    if stamp < commit:
        raise ValueError("presentation before commit")
    return (stamp - commit) * 1000


def frame_timings(rows, ready):
    confirmed = []
    zero_timestamps = []
    missing_timestamps = []
    timings = {key: [] for key in COMMAND_TIMINGS}
    previous_commit = ready
    for index, row in enumerate(rows):
        if type(row["index"]) is not int or row["index"] != index:
            raise ValueError("invalid submission order")
        stamp = presentation_time(row, ready)
        if stamp is None:
            missing_timestamps.append(index)
        elif stamp == 0:
            zero_timestamps.append(index)
        else:
            confirmed.append((index, round(stamp * 1e9)))
        commit = row.get("commit_s")
        if commit is not None:
            if not number(commit) or commit < previous_commit:
                raise ValueError("invalid commit clock")
            previous_commit = commit
        durations = (optional_duration(row, "gpu_ms"), optional_duration(row, "prepare_ms"),
                     presentation_latency(stamp, commit), *completion_timings(row, commit))
        for key, value in zip(COMMAND_TIMINGS, durations):
            if value is not None:
                timings[key].append(value)
    if len(confirmed) < 2:
        raise ValueError("insufficient presented frames")
    receipts = {"first_confirmed_index": confirmed[0][0], "zero_timestamp_indices": zero_timestamps,
                "missing_timestamp_indices": missing_timestamps}
    return confirmed, {key: summary(samples) for key, samples in timings.items()}, receipts


def presentation_coverage(confirmed, submitted, refresh):
    long_gap_spans = []
    for (before, start_ns), (after, end_ns) in zip(confirmed, confirmed[1:]):
        duration_ns = end_ns - start_ns
        if pacing.is_long_gap(duration_ns, refresh["numerator"], refresh["denominator"]):
            long_gap_spans.append({"from_index": before, "to_index": after, "duration_ns": duration_ns,
                                   "unconfirmed_between": after - before - 1})
    last = confirmed[-1][0]
    return {"last_confirmed_index": last, "unconfirmed_before_first": confirmed[0][0],
            "unconfirmed_after_last": submitted - last - 1, "long_gap_spans": long_gap_spans}


def capture_queue(data, attempts, submitted):
    queue = {key: data.get(key) for key in ("max_in_flight", "peak_in_flight", "pending_commands", "admission_skips")}
    if all(value is None for value in queue.values()):
        return queue
    if any(type(value) is not int or value < 0 for value in queue.values()):
        raise ValueError("invalid queue counters")
    cap, peak, pending, skips = queue.values()
    if cap > 3 or not 1 <= peak <= submitted or pending > peak or skips > attempts - submitted or (cap and peak > cap):
        raise ValueError("inconsistent queue counters")
    return queue


def analyze(data):
    attempts, submitted = capture_counts(data)
    start, ready = data["started_s"], data["queue_ready_s"]
    if not number(start) or not number(ready) or not 0 < start <= ready:
        raise ValueError("invalid host clock")
    errors = data["command_errors"]
    if data["same_display"] is not True or type(errors) is not int or errors != 0:
        raise ValueError("display changed or command error")
    confirmed, timings, receipts = frame_timings(data["rows"], ready)
    stamps = [stamp for _, stamp in confirmed]
    report = pacing.analyze({"source": "presentation", "refresh": data["refresh"],
                             "timestamps_ns": stamps}, cvtime=True)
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
    report["presentation_receipts"] = receipts
    report["presentation_coverage"] = presentation_coverage(confirmed, submitted, report["refresh"])
    report["queue_ready_ms"] = round((ready - start) * 1000, 3)
    report["first_present_ms"] = round((stamps[0] / 1e9 - start) * 1000, 3)
    gpu = timings["gpu_ms"]
    report["gpu_duration_samples"] = gpu["samples"] if gpu is not None else 0
    report["gpu_median_ms"] = gpu["median"] if gpu is not None else None
    report["status"] = "bounded-observation-not-qualification"
    report.update(timings)
    report.update(stage_timing_samples(data["rows"]))
    identity = {key: data.get(key) for key in ("registry_id", "vendor", "product", "width", "height", "workload")}
    report["identity"] = identity
    report["queue"] = capture_queue(data, attempts, submitted)
    no_submission = attempts - submitted
    skips = report["queue"]["admission_skips"]
    report["submission_coverage"] = {
        "attempts_without_submission": no_submission,
        "admission_skips": skips,
        "other_attempts_without_submission": None if skips is None else no_submission - skips,
    }
    report["limitations"].append(
        "Simple clear workload; not whole-desktop FPS or third-party app launch. "
        "Missing callbacks and zero presentations remain unresolved, not a drop count. "
        "Long-gap spans locate unresolved submissions between confirmed endpoints. "
        "Callback entry excludes measured receipt-lock wait and is not a GPU fence timestamp. "
        "Kernel scheduling is the Metal-reported CPU driver interval, not queue residence. "
        "Stage timings are probe observations, may overlap and must not be added to infer total latency.")
    return report


def validate_comparison_capture(report):
    if (report["presented"] < 60 or report["missing_or_zero_presentation"]
            or report["attempts"] != 90 or report["mode_refresh_consistent"] is not True
            or report["queue"]["pending_commands"] != 0
            or any(v is None for v in report["identity"].values())):
        raise ValueError("incomplete comparison evidence")


def paired_timing_deltas(reference, candidate):
    # Only compare a timing distribution when every submitted command has a
    # receipt in both arms. Partial timing is not a zero or an improvement.
    timing = {}
    for key in TIMING_KEYS:
        a, b = reference.get(key), candidate.get(key)
        if (a is not None and b is not None and
                a["samples"] == reference["submitted"] and b["samples"] == candidate["submitted"]):
            timing[key] = {p: round(b[p] - a[p], 3) for p in ("median", "p95", "p99")}
        else:
            timing[key] = None
    return timing


def compare(reference, candidate):
    """Compare one pair only; never certify an improvement from incomplete captures."""
    for report in (reference, candidate):
        validate_comparison_capture(report)
    if any(reference[key] != candidate[key] for key in ("identity", "refresh", "mode_refresh_hz")):
        raise ValueError("incompatible GPU/display/mode/workload")
    return {"status": "paired-observation-not-qualification",
            "timing_delta_ms": paired_timing_deltas(reference, candidate),
            "frame_pacing": pacing.compare(reference, candidate),
            "first_present_delta_ms": round(candidate["first_present_ms"] - reference["first_present_ms"], 3),
            "submitted_delta": candidate["submitted"] - reference["submitted"],
            "limitations": "One pair cannot establish gain; match OS, UUID, ICC, power, thermal and workload conditions externally. Fewer submissions may trade throughput for latency."}


def across_runs(values):
    """Describe run-level values; never concatenate timestamp epochs."""
    return {"min": min(values), "median": round(statistics.median(values), 6),
            "max": max(values)}


def series_reports(captures):
    if not 3 <= len(captures) <= 10:
        raise ValueError("series requires 3 to 10 captures")
    reports = []
    starts = set()
    for capture in captures:
        report = analyze(capture)
        if capture["started_s"] in starts:
            raise ValueError("duplicate capture start")
        starts.add(capture["started_s"])
        identity = report["identity"]
        if (not isinstance(identity["registry_id"], str)
                or not identity["registry_id"].isdigit()
                or not 0 < int(identity["registry_id"]) < 2**64
                or any(type(identity[k]) is not int or not 0 < identity[k] < 2**32
                       for k in ("vendor", "product", "width", "height"))):
            raise ValueError("invalid capture identity")
        # Reuse the pair qualification checks, including the first capture.
        compare(reports[0] if reports else report, report)
        if reports and report["queue"]["max_in_flight"] != reports[0]["queue"]["max_in_flight"]:
            raise ValueError("incompatible queue cap")
        reports.append(report)
    return reports


def summarize_series(captures):
    reports = series_reports(captures)
    first = reports[0]
    timing = {}
    for key in TIMING_KEYS:
        if all(r[key] is not None and r[key]["samples"] == r["submitted"] for r in reports):
            timing[key] = {p: across_runs([r[key][p] for r in reports]) for p in ("median", "p95", "p99")}
        else:
            timing[key] = None
    return {
        "status": "repeat-observation-not-qualification", "run_count": len(reports),
        "identity": first["identity"], "refresh": first["refresh"],
        "mode_refresh_hz": first["mode_refresh_hz"], "max_in_flight": first["queue"]["max_in_flight"],
        "interval_ms": {p: across_runs([r["interval_ms"][p] for r in reports])
                        for p in ("median", "p95", "p99", "max")},
        "timing_ms": timing,
        **{key: across_runs([r[key] for r in reports]) for key in
           ("first_present_ms", "long_gap_fraction", "observed_event_rate_hz", "submitted", "presented")},
        "admission_skips": across_runs([r["queue"]["admission_skips"] for r in reports]),
        "limitations": "Ranges describe per-run statistics, not pooled percentiles or confidence intervals. "
                       "Distinct caller-provided starts do not authenticate independent runs. "
                       "Match OS, kext UUID, ICC, power, thermal and load conditions externally. "
                       "No performance gain or desktop FPS is inferred.",
    }


def paired_series_reports(reference, candidate):
    if len(reference) != len(candidate) or not 3 <= len(reference) <= 10:
        raise ValueError("paired series requires 3 to 10 captures per arm")
    refs, candidates = series_reports(reference), series_reports(candidate)
    # These receipts have no authenticated boot/run identifier. Reject identical
    # start values across the arms too; distinct starts still prove no provenance.
    if len({c["started_s"] for c in (*reference, *candidate)}) != 2 * len(reference):
        raise ValueError("capture start reused across arms")
    if refs[0]["queue"]["max_in_flight"] != candidates[0]["queue"]["max_in_flight"]:
        raise ValueError("paired series requires the same queue cap")
    return refs, candidates


def summarize_paired_timings(pairs):
    timing = {}
    for key in TIMING_KEYS:
        values = [pair["timing_delta_ms"][key] for pair in pairs]
        timing[key] = ({p: across_runs([v[p] for v in values]) for p in ("median", "p95", "p99")}
                       if all(v is not None for v in values) else None)
    return timing


def compare_series(reference, candidate):
    """Summarize explicitly ordered, configuration-matched A/B pairs."""
    refs, candidates = paired_series_reports(reference, candidate)
    pairs = [compare(a, b) for a, b in zip(refs, candidates)]
    intervals = {p: across_runs([pair["frame_pacing"]["candidate_minus_reference"][p+"_interval_ms"]
                                for pair in pairs]) for p in ("median", "p95", "p99")}
    return {
        "status": "paired-repeat-observation-not-qualification",
        "pair_count": len(pairs),
        "identity": refs[0]["identity"], "refresh": refs[0]["refresh"],
        "mode_refresh_hz": refs[0]["mode_refresh_hz"],
        "max_in_flight": refs[0]["queue"]["max_in_flight"],
        "interval_delta_ms": intervals, "timing_delta_ms": summarize_paired_timings(pairs),
        "long_gap_fraction_delta": across_runs([
            pair["frame_pacing"]["candidate_minus_reference"]["long_gap_fraction"] for pair in pairs]),
        "first_present_delta_ms": across_runs([pair["first_present_delta_ms"] for pair in pairs]),
        "submitted_delta": across_runs([pair["submitted_delta"] for pair in pairs]),
        "admission_skips_delta": across_runs([b["queue"]["admission_skips"] - a["queue"]["admission_skips"]
                                             for a, b in zip(refs, candidates)]),
        "event_rate_delta_hz": across_runs([round(b["observed_event_rate_hz"] - a["observed_event_rate_hz"], 6)
                                           for a, b in zip(refs, candidates)]),
        "limitations": "Candidate minus reference, paired in supplied order; negative latency is lower. "
                       "Ranges are per-pair differences, not confidence intervals or pooled percentiles. "
                       "Match OS, kext UUID per arm, ICC, power, thermal and load externally. "
                       "Distinct starts do not authenticate independent runs. "
                       "Check submission and admission tradeoffs; no desktop FPS or gain certification.",
    }


def read_capture(path):
    with path.open("rb") as stream:
        data = stream.read(256 * 1024 + 1)
    if len(data) > 256 * 1024:
        raise ValueError("capture too large")
    return json.loads(data, object_pairs_hook=pacing.unique_object)


def load(path):
    return analyze(read_capture(path))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--reference", type=Path)
    group.add_argument("--repeat", type=Path, action="append", help="additional matched capture (2 to 9)")
    parser.add_argument("--reference-repeat", type=Path, action="append",
                        help="ordered reference captures (3 to 10, requires --repeat)")
    args = parser.parse_args()
    try:
        if args.reference_repeat and not args.repeat:
            raise ValueError("reference series requires candidate series")
        if args.repeat:
            paths = [args.capture, *args.repeat]
            if not 3 <= len(paths) <= 10:
                raise ValueError("series requires 3 to 10 captures")
            if args.reference_repeat:
                if len(args.reference_repeat) != len(paths):
                    raise ValueError("paired series count mismatch")
                report = compare_series([read_capture(path) for path in args.reference_repeat],
                                        [read_capture(path) for path in paths])
            else:
                report = summarize_series([read_capture(path) for path in paths])
        else:
            report = load(args.capture)
            if args.reference:
                report = compare(load(args.reference), report)
    except (OSError, ValueError, KeyError, TypeError, AttributeError, OverflowError, RecursionError):
        parser.exit(2, "Invalid or incomplete bounded presentation capture.\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
