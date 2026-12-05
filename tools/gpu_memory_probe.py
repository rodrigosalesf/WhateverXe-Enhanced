#!/usr/bin/env python3
"""Offline memory-accounting audit with explicit allocation and ownership evidence.

This schema is a diagnostic interchange format, not a native Apple ABI.
No allocation, task, queue or context identity is discovered by this tool.
"""
import argparse
import checked_exec
from datetime import datetime, timedelta, timezone
import json
import re
import subprocess
import sys
import time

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


def analyze(snapshot):
    if (not isinstance(snapshot, dict) or
            set(snapshot) != {"schema", "clients", "contexts", "queues", "allocations"} or
            snapshot["schema"] != SCHEMA):
        raise ValueError("unsupported memory snapshot")
    clients = records(snapshot["clients"], {"id"}, "id")
    contexts = records(snapshot["contexts"], {"id", "client"}, "id")
    queues = records(snapshot["queues"], {"id", "context", "client"}, "id")
    allocations = records(snapshot["allocations"], {"id", "bytes", "queues"}, "id")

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

    # Count each allocation once, independent of the number of queue references.
    # A bad or unresolved link makes the whole allocation unattributed.
    # Do not assign shared allocation bytes to each owner as exclusive memory.
    exclusive = {client: 0 for client in clients}
    shared_bytes = unattributed_bytes = total_bytes = 0
    exclusive_count = shared_count = unattributed_count = invalid_sizes = links = 0
    for allocation in allocations.values():
        size = allocation["bytes"]
        qids = allocation["queues"]
        if not isinstance(qids, list) or any(not uint(q, positive=True) for q in qids):
            raise ValueError("invalid allocation link")
        links += len(qids)
        if links > MAX_LINKS:
            raise ValueError("too many allocation links")
        if len(qids) != len(set(qids)):
            raise ValueError("duplicate allocation link")
        if not uint(size, positive=True):
            invalid_sizes += 1
            continue
        if total_bytes > U64_MAX - 1 - size:
            raise ValueError("aggregate byte count exceeds range")
        total_bytes += size
        if not qids or any(q not in good_queues for q in qids):
            unattributed_bytes += size
            unattributed_count += 1
            continue
        owners = {good_queues[q] for q in qids}
        if len(owners) == 1:
            exclusive[next(iter(owners))] += size
            exclusive_count += 1
        else:
            shared_bytes += size
            shared_count += 1

    # Export ordinal clients in the input order, never original identifiers.
    return {
        "schema": 1,
        "clients": [{"ordinal": i + 1, "exclusive_observed_bytes": exclusive[cid]}
                    for i, cid in enumerate(clients)],
        "contexts": {"observed": len(contexts), "resolved": len(good_contexts)},
        "queues": {"observed": len(queues), "resolved": len(good_queues)},
        "allocations": {"observed": len(allocations), "invalid_size": invalid_sizes,
                        "exclusive": exclusive_count, "shared": shared_count,
                        "unattributed": unattributed_count},
        "bytes": {"valid_observed_total": total_bytes,
                  "exclusive": sum(exclusive.values()), "shared": shared_bytes,
                  "unattributed": unattributed_bytes},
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
                "agpTextureCreationBytes", "gartUsedBytes", "gartFreeBytes")
COUNTER_PATTERN = re.compile(
    r'"(' + "|".join(COUNTER_KEYS) + r')"\s*=\s*([^\s,}]*)'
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
        tokens = re.findall(r'"' + key + r'"\s*=\s*([^\s,}]*)', rows[0])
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


def counter_segments(samples):
    """Summarize adjacent usable text observations, never bridging invalid samples."""
    result = {}
    for key in COUNTER_KEYS:
        segments = []
        active = None
        valid_samples = 0
        for sample in samples:
            counters = sample["counters"]
            row = counters[key] if counters is not None else None
            values = row["distinct_values"] if row is not None else []
            if (row is None or row["invalid_tokens"] or len(values) != 1 or
                    values[0]["occurrences"] != 1 or values[0]["status"] != "unsigned-observed"):
                active = None
                continue
            value = int(values[0]["raw_decimal"])
            elapsed = sample["elapsed_ns"]
            valid_samples += 1
            if active is None:
                active = {"first_elapsed_ns": elapsed, "last_elapsed_ns": elapsed,
                          "samples": 1, "first_bytes": value, "last_bytes": value,
                          "minimum_bytes": value, "peak_bytes": value, "change_bytes": None}
                segments.append(active)
            else:
                active["last_elapsed_ns"] = elapsed
                active["samples"] += 1
                active["last_bytes"] = value
                active["minimum_bytes"] = min(active["minimum_bytes"], value)
                active["peak_bytes"] = max(active["peak_bytes"], value)
                active["change_bytes"] = value - active["first_bytes"]
        result[key] = {"valid_samples": valid_samples, "unusable_samples": len(samples) - valid_samples,
                       "segments": segments}
    return result


def analyze_registry_series(samples):
    """Analyze ordered, timestamped raw captures without inferring device identity."""
    if isinstance(samples, (str, bytes, dict)) or not hasattr(samples, "__iter__"):
        raise ValueError("invalid registry series")
    report_samples = []
    previous = None
    previous_elapsed = -1
    for sample in samples:
        if len(report_samples) >= MAX_SERIES_SAMPLES:
            raise ValueError("too many registry samples")
        if (not isinstance(sample, dict) or
                set(sample) != {"elapsed_ns", "captured_at_utc", "registry_text"}):
            raise ValueError("invalid registry sample")
        elapsed = sample["elapsed_ns"]
        timestamp = sample["captured_at_utc"]
        text = sample["registry_text"]
        if (type(elapsed) is not int or not 0 <= elapsed < U64_MAX or
                elapsed <= previous_elapsed or not isinstance(timestamp, str) or
                len(timestamp) > 64 or not isinstance(text, (str, type(None)))):
            raise ValueError("invalid registry sample values")
        try:
            parsed_timestamp = datetime.fromisoformat(timestamp)
        except ValueError as exc:
            raise ValueError("invalid registry timestamp") from exc
        if parsed_timestamp.tzinfo is None or parsed_timestamp.utcoffset() != timedelta(0):
            raise ValueError("registry timestamp must be UTC")
        observation = analyze_registry_text(text) if text is not None else None
        counters = observation["counters"] if observation is not None else None
        item = {"elapsed_ns": elapsed, "captured_at_utc": timestamp,
                "capture_status": "ok" if counters is not None else "capture-failed",
                "counters": counters,
                "gart_relation": observation["gart_relation"] if observation is not None else None}
        for key in COUNTER_KEYS:
            if counters is None:
                continue
            prior = previous["counters"][key] if previous and previous["counters"] else None
            current = counters[key]
            delta = {"status": "missing-observation"}
            if previous is None:
                delta = {"status": "no-previous-sample"}
            elif prior is not None and current["distinct_values"]:
                one_prior = (prior["invalid_tokens"] == 0 and
                             len(prior["distinct_values"]) == 1 and
                             prior["distinct_values"][0]["occurrences"] == 1)
                one_current = (current["invalid_tokens"] == 0 and
                               len(current["distinct_values"]) == 1 and
                               current["distinct_values"][0]["occurrences"] == 1)
                if not one_prior or not one_current:
                    delta = {"status": "ambiguous-observation"}
                else:
                    old, new = prior["distinct_values"][0], current["distinct_values"][0]
                    if old["status"] != "unsigned-observed" or new["status"] != "unsigned-observed":
                        delta = {"status": "suspicious-value"}
                    else:
                        delta = {"status": "computed",
                                 "bytes": int(new["raw_decimal"]) - int(old["raw_decimal"]),
                                 "elapsed_ns": elapsed - previous["elapsed_ns"]}
            current["delta_from_previous"] = delta
        report_samples.append(item)
        previous = item
        previous_elapsed = elapsed
    if not report_samples:
        raise ValueError("empty registry series")
    return {"schema": "wex-memory-registry-series-v1", "samples": report_samples,
            "counter_segments": counter_segments(report_samples),
            "limitations": [
                "Only exact counter values and capture timing are retained; raw IORegistry text is discarded.",
                "A delta is reported only between adjacent captures with exactly one valid occurrence per capture.",
                "Repeated values may be aliases and are never summed or treated as independent allocations.",
                "The collector does not prove accelerator identity, allocation ownership, residency or causation.",
                "High-bit and all-ones values are suspicious observations, not proof of underflow.",
                "A failed or missing capture is a gap, never a zero-valued sample.",
                "Segments summarize adjacent usable observations, not continuous residency or a leak verdict.",
                "GART used/free counters describe observed address-space accounting, not physical RAM or fragmentation.",
                "No driver, kernel, allocation policy or system configuration is changed."
            ]}


def collect_registry_series(duration_seconds, interval_seconds, run_capture=None,
                            sleep=time.sleep, monotonic_ns=time.monotonic_ns,
                            utc_now=lambda: datetime.now(timezone.utc).isoformat(timespec="milliseconds")):
    """Capture read-only snapshots with a minimum quiet interval after each capture."""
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

    def captures():
        target = start
        for _ in range(sample_count):
            now = monotonic_ns()
            if now >= deadline or target >= deadline:
                break
            while now < target:
                sleep((target - now) / 1_000_000_000)
                now = monotonic_ns()
            remaining_ns = deadline - now
            if remaining_ns <= 0:
                break
            text = None
            try:
                timeout = min(15, remaining_ns / 1_000_000_000)
                if run_capture is None:
                    result = checked_exec.accelerator_snapshot(xml=False, timeout=timeout)
                    candidate = result.stdout.decode("utf-8")
                else:
                    # Explicit test seam; the live operation never uses free argv.
                    result = run_capture(["/usr/sbin/ioreg", "-r", "-c", "IOAccelerator", "-d", "1", "-l", "-w0"],
                                         capture_output=True, text=True, check=True, timeout=timeout)
                    candidate = result.stdout
                if isinstance(candidate, str) and len(candidate.encode("utf-8")) <= MAX_INPUT:
                    text = candidate
            except checked_exec.Cancelled:
                raise
            except (OSError, subprocess.SubprocessError, UnicodeError):
                pass
            finished = monotonic_ns()
            # Never catch up by launching consecutive expensive registry reads.
            target = finished + interval_ns
            # Spawn/cleanup overhead may outlast the subprocess timeout.
            # Keep the true timestamp, but do not accept late observations.
            if finished > deadline:
                text = None
            yield {"elapsed_ns": finished - start,
                   "captured_at_utc": utc_now(), "registry_text": text}
    report = analyze_registry_series(captures())
    report["collection"] = {"requested_duration_seconds": duration_seconds,
                            "minimum_quiet_seconds": interval_seconds,
                            "samples_collected": len(report["samples"])}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("snapshot", nargs="?", help="offline normalized allocation/ownership JSON or registry text")
    parser.add_argument("--registry-text", action="store_true",
                        help="inspect raw byte-counter observations without attribution")
    parser.add_argument("--collect-duration", type=int,
                        help="collect read-only IORegistry samples for this many seconds")
    parser.add_argument("--interval", type=int, default=5,
                        help="minimum quiet seconds after each capture (default: 5)")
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
                  else analyze(json.loads(data)))
    except checked_exec.Cancelled as error:
        return 128 + error.signum
    except (OSError, ValueError, RecursionError, RuntimeError):
        parser.exit(2, "Invalid or unsupported memory snapshot.\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
