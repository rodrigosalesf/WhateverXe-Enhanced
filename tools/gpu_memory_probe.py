#!/usr/bin/env python3
"""Offline memory-accounting audit with explicit allocation and ownership evidence.

This schema is a diagnostic interchange format, not a native Apple ABI.
No allocation, task, queue or context identity is discovered by this tool.
"""
import argparse
from datetime import datetime, timedelta, timezone
import json
import re
import subprocess
import sys
import time

if __package__:
    from . import checked_exec
    from .capture_json import unique_object
else:
    import checked_exec
    from capture_json import unique_object

MAX_INPUT = 4 * 1024 * 1024
MAX_RECORDS = 8192
MAX_LINKS = 32768
MAX_SERIES_SAMPLES = 720
U64_MAX = (1 << 64) - 1
SCHEMA = "wex-memory-accounting-v1"


def uint(value, positive=False):
    return type(value) is int and int(positive) <= value < U64_MAX


def records(items, keys, identity):
    if not isinstance(items, list) or len(items) > MAX_RECORDS:
        raise ValueError("invalid record list")
    result = {}
    for item in items:
        if not isinstance(item, dict) or set(item) != keys:
            raise ValueError("invalid record shape")
        key = item[identity]
        if not uint(key, positive=True) or key in result:
            raise ValueError("invalid or duplicate record identity")
        result[key] = item
    return result


def resolve_owners(clients, contexts, queues):
    good_contexts = {}
    for cid, c in contexts.items():
        owner = c["client"]
        if uint(owner, positive=True) and owner in clients:
            good_contexts[cid] = owner
    good_queues = {}
    for qid, q in queues.items():
        owner, ctx = q["client"], q["context"]
        if (uint(owner, positive=True) and uint(ctx, positive=True) and
                good_contexts.get(ctx) == owner):
            good_queues[qid] = owner
    return good_contexts, good_queues


def allocation_links(qids, previous_links):
    if not isinstance(qids, list) or any(not uint(q, positive=True) for q in qids):
        raise ValueError("invalid allocation link")
    links = previous_links + len(qids)
    if links > MAX_LINKS:
        raise ValueError("too many allocation links")
    if len(qids) != len(set(qids)):
        raise ValueError("duplicate allocation link")
    return links

def account_allocations(clients, allocations, queues):
    """Count each allocation once and retain unattributed bytes for unresolved links."""
    exclusive = {client: 0 for client in clients}
    shared_bytes = unattributed_bytes = total_bytes = 0
    exclusive_count = shared_count = unattributed_count = invalid_sizes = links = 0
    for allocation in allocations.values():
        size = allocation["bytes"]
        qids = allocation["queues"]
        links = allocation_links(qids, links)
        if not uint(size, positive=True):
            invalid_sizes += 1
            continue
        if total_bytes > U64_MAX - 1 - size:
            raise ValueError("aggregate byte count exceeds range")
        total_bytes += size
        owners = {queues.get(q) for q in qids}
        if not owners or None in owners:
            unattributed_bytes += size
            unattributed_count += 1
            continue
        if len(owners) == 1:
            exclusive[next(iter(owners))] += size
            exclusive_count += 1
        else:
            shared_bytes += size
            shared_count += 1
    counts = {"observed": len(allocations), "invalid_size": invalid_sizes,
              "exclusive": exclusive_count, "shared": shared_count, "unattributed": unattributed_count}
    byte_counts = {"valid_observed_total": total_bytes, "exclusive": sum(exclusive.values()),
                   "shared": shared_bytes, "unattributed": unattributed_bytes}
    return exclusive, counts, byte_counts


def analyze(snapshot):
    if (not isinstance(snapshot, dict) or
            set(snapshot) != {"schema", "clients", "contexts", "queues", "allocations"} or
            snapshot["schema"] != SCHEMA):
        raise ValueError("unsupported memory snapshot")
    clients = records(snapshot["clients"], {"id"}, "id")
    contexts = records(snapshot["contexts"], {"id", "client"}, "id")
    queues = records(snapshot["queues"], {"id", "context", "client"}, "id")
    allocations = records(snapshot["allocations"], {"id", "bytes", "queues"}, "id")
    good_contexts, good_queues = resolve_owners(clients, contexts, queues)
    exclusive, allocation_counts, byte_counts = account_allocations(clients, allocations, good_queues)

    # Export ordinal clients in the input order, never original identifiers.
    return {
        "schema": 1,
        "clients": [{"ordinal": i + 1, "exclusive_observed_bytes": exclusive[cid]}
                    for i, cid in enumerate(clients)],
        "contexts": {"observed": len(contexts), "resolved": len(good_contexts)},
        "queues": {"observed": len(queues), "resolved": len(good_queues)},
        "allocations": allocation_counts,
        "bytes": byte_counts,
        "limitations": [
            "Caller-supplied identities, ownership links and byte sizes are unverified.",
            "Use a single coherent snapshot; IDs are local and must not be correlated across captures.",
            "Observed exclusive means one resolved owner among supplied links, not proof of sole physical ownership.",
            "Allocation bytes are not necessarily resident, unique physical pages, GART usage or total per-process VRAM.",
            "Invalid-sized records are excluded from byte sums and counted separately. Missing records are not inferred.",
            "No live queue inspection, kernel pointer reads, allocation or eviction changes."
        ]
    }


# Text snapshots are diagnostic evidence only. Repeated registry properties can
# be aliases of the same accelerator; never add their values together.
COUNTER_KEYS = ("inUseSysMemoryBytes", "inUseVidMemoryBytes",
                "orphanedReusableSysMemoryBytes", "orphanedNonReusableSysMemoryBytes",
                "agpTextureCreationBytes")
COUNTER_PATTERN = re.compile(
    r'"(' + "|".join(COUNTER_KEYS) + r')"\s*=\s*([^\s,}]+)'
)


def gart_relation(snapshot):
    """Check exact modular identity only within one PerformanceStatistics row."""
    rows = [line for line in snapshot.splitlines()
            if re.search(r'"PerformanceStatistics"\s*=\s*\{', line)]
    if len(rows) != 1:
        return {"status": "missing-or-ambiguous-statistics"}
    values = {}
    for key in ("gartUsedBytes", "gartFreeBytes", "orphanedReusableSysMemoryBytes",
                "inUseSysMemoryBytes"):
        tokens = re.findall(r'"' + key + r'"\s*=\s*([^\s,}]+)', rows[0])
        if len(tokens) != 1 or not re.fullmatch(r"[0-9]{1,20}", tokens[0]):
            return {"status": "missing-or-ambiguous-counter"}
        value = int(tokens[0])
        if value >= U64_MAX:
            return {"status": "invalid-or-sentinel-counter"}
        values[key] = value
    used, free, orphan, reported = values.values()
    if any(v >= 1 << 63 for v in (used, free, orphan)) or used + free > U64_MAX:
        return {"status": "invalid-accounting-operands"}
    difference = used - orphan
    return {"status": "conditional-counter-observation",
            "modular_match": reported == difference % (1 << 64),
            "negative_difference": difference < 0,
            "gart_capacity_bytes": used + free,
            "difference_bytes": str(difference),
            "reported_raw": str(reported),
            "limitation": "Same text row is not atomic or proof of allocation ownership, underflow cause, or leak."}


def analyze_registry_text(snapshot):
    if not isinstance(snapshot, str) or len(snapshot) > MAX_INPUT:
        raise ValueError("invalid registry text")
    observations = {key: {} for key in COUNTER_KEYS}
    invalid = dict.fromkeys(COUNTER_KEYS, 0)
    for match in COUNTER_PATTERN.finditer(snapshot):
        key, token = match.groups()
        if not re.fullmatch(r"[0-9]{1,20}", token):
            invalid[key] += 1
            continue
        value = int(token)
        if value > U64_MAX:
            invalid[key] += 1
            continue
        counts = observations[key]
        counts[value] = counts.get(value, 0) + 1

    counters = {}
    for key, counts in observations.items():
        samples = []
        for value, occurrences in sorted(counts.items()):
            record = {"raw_decimal": str(value), "occurrences": occurrences}
            if value == U64_MAX:
                record["status"] = "all-ones-ambiguous"
            elif value >= 1 << 63:
                record["status"] = "high-bit-set"
                record["signed_int64_candidate"] = str(value - (1 << 64))
            else:
                record["status"] = "unsigned-observed"
            samples.append(record)
        counters[key] = {"distinct_values": samples, "invalid_tokens": invalid[key]}
    return {"schema": "wex-memory-registry-text-v1", "counters": counters,
            "gart_relation": gart_relation(snapshot),
            "limitations": [
                "Text matches do not establish accelerator identity or coherent capture.",
                "Repeated values are occurrences, not separate allocations; never sum them.",
                "High bit or all-ones is suspicious, not proof of arithmetic underflow.",
                "Signed candidate is an interpretation only, not a corrected byte count.",
                "Missing fields are not zero; no driver or accounting state is changed."
            ]}


def validate_registry_timestamp(timestamp):
    if not isinstance(timestamp, str) or len(timestamp) > 64:
        raise ValueError("invalid registry sample values")
    try:
        parsed_timestamp = datetime.fromisoformat(timestamp)
    except ValueError as exc:
        raise ValueError("invalid registry timestamp") from exc
    if parsed_timestamp.tzinfo is None or parsed_timestamp.utcoffset() != timedelta(0):
        raise ValueError("registry timestamp must be UTC")


def singleton_counter(counter):
    values = counter["distinct_values"]
    if counter["invalid_tokens"] == 0 and len(values) == 1 and values[0]["occurrences"] == 1:
        return values[0]
    return None


def registry_counter_delta(previous, key, current, elapsed):
    if previous is None:
        return {"status": "no-previous-sample"}
    if previous["counters"] is None or not current["distinct_values"]:
        return {"status": "missing-observation"}
    old = singleton_counter(previous["counters"][key])
    new = singleton_counter(current)
    if old is None or new is None:
        return {"status": "ambiguous-observation"}
    if old["status"] != "unsigned-observed" or new["status"] != "unsigned-observed":
        return {"status": "suspicious-value"}
    return {"status": "computed", "bytes": int(new["raw_decimal"]) - int(old["raw_decimal"]),
            "elapsed_ns": elapsed - previous["elapsed_ns"]}


def registry_sample_report(sample, previous):
    if not isinstance(sample, dict) or set(sample) != {"elapsed_ns", "captured_at_utc", "registry_text"}:
        raise ValueError("invalid registry sample")
    elapsed, timestamp, text = (sample[key] for key in ("elapsed_ns", "captured_at_utc", "registry_text"))
    previous_elapsed = -1 if previous is None else previous["elapsed_ns"]
    if type(elapsed) is not int or not previous_elapsed < elapsed < U64_MAX:
        raise ValueError("invalid registry sample values")
    if text is not None and not isinstance(text, str):
        raise ValueError("invalid registry sample values")
    validate_registry_timestamp(timestamp)
    item = {"elapsed_ns": elapsed, "captured_at_utc": timestamp, "capture_status": "capture-failed",
            "counters": None, "gart_relation": None}
    if text is None:
        return item
    observation = analyze_registry_text(text)
    counters = observation["counters"]
    for key, current in counters.items():
        current["delta_from_previous"] = registry_counter_delta(previous, key, current, elapsed)
    return {**item, "capture_status": "ok", "counters": counters, "gart_relation": observation["gart_relation"]}


def analyze_registry_series(samples):
    """Analyze ordered, timestamped raw captures without inferring device identity."""
    if isinstance(samples, (str, bytes, dict)) or not hasattr(samples, "__iter__"):
        raise ValueError("invalid registry series")
    report_samples = []
    previous = None
    for sample in samples:
        if len(report_samples) >= MAX_SERIES_SAMPLES:
            raise ValueError("too many registry samples")
        previous = registry_sample_report(sample, previous)
        report_samples.append(previous)
    if not report_samples:
        raise ValueError("empty registry series")
    return {"schema": "wex-memory-registry-series-v1", "samples": report_samples,
            "limitations": [
                "Only exact counter values and capture timing are retained; raw IORegistry text is discarded.",
                "A delta is reported only between adjacent captures with exactly one valid occurrence per capture.",
                "Repeated values may be aliases and are never summed or treated as independent allocations.",
                "The collector does not prove accelerator identity, allocation ownership, residency or causation.",
                "High-bit and all-ones values are suspicious observations, not proof of underflow.",
                "A failed or missing capture is a gap, never a zero-valued sample.",
                "No driver, kernel, allocation policy or system configuration is changed."
            ]}


def collect_registry_series(duration_seconds, interval_seconds,
                            run_capture=checked_exec.ioaccelerator_registry,
                            sleep=time.sleep, monotonic_ns=time.monotonic_ns,
                            utc_now=lambda: datetime.now(timezone.utc).isoformat(timespec="milliseconds")):
    """Capture read-only ioreg snapshots on an absolute monotonic schedule."""
    if (type(duration_seconds) is not int or not 2 <= duration_seconds <= 3600 or
            type(interval_seconds) is not int or not 1 <= interval_seconds <= 300):
        raise ValueError("invalid collection bounds")
    # The deadline is exclusive for capture starts.
    sample_count = (duration_seconds + interval_seconds - 1) // interval_seconds
    if sample_count > MAX_SERIES_SAMPLES:
        raise ValueError("too many collection samples")
    start = monotonic_ns()
    interval_ns = interval_seconds * 1_000_000_000
    deadline = start + duration_seconds * 1_000_000_000
    windows = []

    def captures():
        previous_finished = start
        for index in range(sample_count):
            target = start + index * interval_ns
            now = monotonic_ns()
            if now >= deadline:
                break
            # Missed slots cannot be recovered by issuing back-to-back reads.
            if target < previous_finished:
                continue
            if target > now:
                sleep((target - now) / 1_000_000_000)
            now = monotonic_ns()
            remaining_ns = deadline - now
            if remaining_ns <= 0:
                break
            if now >= target + interval_ns:
                continue
            capture_start = now
            text = None
            try:
                data = run_capture(timeout=min(15, remaining_ns / 1_000_000_000), limit=MAX_INPUT)
                text = data.decode("utf-8")
            except checked_exec.Cancelled:
                raise
            except (OSError, subprocess.SubprocessError, UnicodeError):
                pass
            finished = monotonic_ns()
            # Spawn/cleanup overhead may outlast the subprocess timeout.
            # Keep the true timestamp, but do not accept late observations.
            if finished > deadline:
                text = None
            windows.append({"slot": index, "scheduled_ns": target - start,
                            "started_ns": capture_start - start, "duration_ns": finished - capture_start,
                            "finished_after_deadline": finished > deadline})
            previous_finished = finished
            yield {"elapsed_ns": finished - start,
                   "captured_at_utc": utc_now(), "registry_text": text}
    report = analyze_registry_series(captures())
    for sample, window in zip(report["samples"], windows):
        sample["collection_window"] = window
    report["schedule"] = {"slots": sample_count, "interval_ns": interval_ns, "duration_ns": deadline - start}
    report["skipped_schedule_slots"] = sample_count - len(windows)
    report["limitations"].append(
        "Collection windows measure ioreg and reader overhead; counter deltas use capture finish times.")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("snapshot", nargs="?", help="offline normalized allocation/ownership JSON or registry text")
    parser.add_argument("--registry-text", action="store_true",
                        help="inspect raw byte-counter observations without attribution")
    parser.add_argument("--collect-duration", type=int,
                        help="collect read-only IORegistry samples for this many seconds")
    parser.add_argument("--interval", type=int, default=5,
                        help="seconds between samples when using --collect-duration (default: 5)")
    parser.add_argument("--output", help="write the filtered time-series JSON to this path")
    args = parser.parse_args()
    try:
        if args.collect_duration is not None:
            if args.snapshot or not args.output or args.registry_text:
                parser.error("collection requires --output and cannot be combined with a snapshot or --registry-text")
            report = collect_registry_series(args.collect_duration, args.interval)
            encoded = json.dumps(report, indent=2, sort_keys=True) + "\n"
            with open(args.output, "w", encoding="utf-8") as f:
                f.write(encoded)
            print(encoded, end="")
            return 0
        if not args.snapshot or args.output:
            parser.error("a snapshot is required unless --collect-duration is used")
        with open(args.snapshot, "rb") as f:
            data = f.read(MAX_INPUT + 1)
        if len(data) > MAX_INPUT:
            raise ValueError("input exceeds limit")
        report = (analyze_registry_text(data.decode('utf-8')) if args.registry_text
                  else analyze(json.loads(data, object_pairs_hook=unique_object)))
    except checked_exec.Cancelled as exc:
        return 128 + exc.signum
    except (OSError, ValueError, RecursionError):
        parser.exit(2, "Invalid or unsupported memory snapshot.\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
