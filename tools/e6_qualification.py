#!/usr/bin/env python3
"""Consolidated, read-only physical E6 collection and matched-arm comparison."""
import argparse
from datetime import datetime, timezone
import hashlib
import os
import struct
import json
from pathlib import Path
import re
import checked_exec
import sys
import tempfile

import e6_display_probe as probe
import gpu_memory_probe as memory

UUID = re.compile(r"[0-9A-Fa-f]{8}(?:-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}")
FLAGS = ("-wex-e6-spatial", "-wex-e6-trunc", "-wex-display13-trace", "-wex-e6-rps-response",
         "-wex-e6-st1", "-wex-e6-round", "-wex-e6-rps-v3", "-wex-e6-st2", "-wex-e6-csb-post",
         "-wex-e6-rps-rpe")
ARMS = ("upstream", "e51", "e6-off", "e6-spatial", "e6-trunc", "e6-st1", "e6-round", "e6-st2")


def flags_match(arm, flags):
    wanted = (arm in ("e6-spatial", "e6-trunc", "e6-st1", "e6-round", "e6-st2"),
              arm in ("e6-trunc", "e6-st1", "e6-st2"), arm in ("e6-st1", "e6-st2"),
              arm == "e6-round", arm == "e6-st2")
    actual = tuple(FLAGS[i] in flags for i in (0, 1, 4, 5, 7))
    return (arm in ARMS and actual == wanted and
            (not any(FLAGS[i] in flags for i in (6, 9)) or FLAGS[3] in flags))


def loaded_uuid(text):
    rows = [row for row in text.splitlines() if "org.b00t0x.WhateverXe " in row]
    if len(rows) != 1:
        raise ValueError("expected one loaded WhateverXe")
    match = UUID.search(rows[0])
    if not match:
        raise ValueError("missing UUID")
    return match.group().upper()


def cmd(args, timeout=30):
    return checked_exec.system(args, timeout)


def successful(args, timeout=30):
    result = cmd(args, timeout)
    if result.returncode:
        raise ValueError(f"{Path(args[0]).name} returned {result.returncode}")
    return result.stdout


def merge_snapshots(pieces):
    if not pieces:
        raise ValueError("missing registry evidence")
    first = pieces[0]
    for key in ("panels", "gamma_receipts", "scanout_receipts", "lifecycle_receipts"):
        first[key] = unique_rows(row for piece in pieces for row in piece[key])
    first["scanout_history"] = probe.scanout_history(first["scanout_receipts"])
    for key in probe.PROPERTIES:
        first["observations"][key] = unique_rows(
            row for piece in pieces for row in piece["observations"][key])
    return first


def unique_rows(rows):
    return list({json.dumps(row, sort_keys=True): row for row in rows}.values())


def snapshot():
    # Query each evidence key: the records need not share a registry node.
    keys = (*probe.PROPERTIES, "IODisplayEDID", "TGLWEGPort0DDCBase",
            "TGLWEGPort1DDCBase")
    keys += tuple(f"N97FB{kind}Pipe{pipe}{suffix}" for pipe in range(3)
                  for kind, suffix in (("PreGamma", "UploadLast"),
                                       ("GammaUpload", "DataLast")))
    # Gamma/EDID records may be absent even when the root has scanout trace.
    # Query only the three fixed first-sample anchors, never 96 separate keys.
    # Resource recreation receipts share a root; one anchor retrieves all eight.
    return snapshot_keys((*keys, *checked_exec.SCANOUT_ANCHORS,
                          checked_exec.RESOURCE_TRACE_ANCHOR, probe.RESOURCE_RECENT_KEY,
                          probe.ZERO_SCANOUT_RECENT_KEY, *probe.LIFECYCLE_KEYS))


def snapshot_keys(keys):
    pieces, missing, errors = [], [], []
    for key in keys:
        try:
            raw = successful(["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", key])
            if not raw.strip():
                missing.append(key)
                continue
            pieces.append(probe.analyze(raw))
        except checked_exec.Cancelled:
            raise
        except (ValueError, OSError, checked_exec.SubprocessError) as exc:
            errors.append({"key": key, "kind": type(exc).__name__})
    # Preserve usable evidence, but never treat a malformed response as a
    # valid empty registry. Required policy receipts are still mandatory.
    display = merge_snapshots(pieces) if pieces else probe.analyze(b'<?xml version="1.0"?><plist version="1.0"><array/></plist>')
    display["empty_queries"] = missing
    display["query_errors"] = errors
    return display


CHECKPOINT_KEYS = (probe.RESOURCE_RECENT_KEY, probe.ZERO_SCANOUT_RECENT_KEY, *probe.LIFECYCLE_KEYS)


def checkpoint_identity(expected):
    actual = loaded_uuid(successful(["/usr/bin/kmutil", "showloaded"], 5).decode())
    session = successful(["/usr/sbin/sysctl", "-n", "kern.bootsessionuuid"], 5).decode().strip().upper()
    if actual != expected or UUID.fullmatch(session) is None:
        raise ValueError("invalid or unexpected loaded/boot identity")
    return actual, hashlib.sha256(session.encode("ascii")).hexdigest()


def write_checkpoint(output, report):
    # A new private directory is required; never replace an earlier capture.
    # The temporary file is not the published receipt until fully written.
    output.mkdir(mode=0o700, parents=False, exist_ok=False)
    temporary = output / ".checkpoint.tmp"
    try:
        with os.fdopen(os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL |
                               os.O_NOFOLLOW, 0o600), "w", encoding="utf-8") as stream:
            json.dump(report, stream, indent=2, allow_nan=False)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        temporary.rename(output / "checkpoint.json")
        for path in (output, output.parent):
            descriptor = os.open(path, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(descriptor)
            finally:
                os.close(descriptor)
    finally:
        temporary.unlink(missing_ok=True)
        # Before publication, release only the empty directory we created.
        # A renamed receipt survives even if a later directory fsync fails.
        if not (output / "checkpoint.json").exists():
            output.rmdir()


def memory_identity(expected):
    actual, session = checkpoint_identity(expected)
    flags = successful(["/usr/sbin/sysctl", "-n", "kern.bootargs"], 5).strip()
    build = successful(["/usr/bin/sw_vers", "-buildVersion"], 5).decode().strip()
    if re.fullmatch(r"[0-9]{2}[A-Z][0-9]+[a-z]?", build) is None:
        raise ValueError("invalid OS build")
    return {"uuid": actual, "boot_session_sha256": session,
            "bootargs_sha256": hashlib.sha256(flags).hexdigest(), "os_build": build}


def memory_checkpoint(expected, phase, output):
    expected = expected.upper()
    if UUID.fullmatch(expected) is None or phase not in ("early", "late") or output.exists():
        raise ValueError("invalid memory checkpoint request")
    identity = memory_identity(expected)
    started = datetime.now(timezone.utc).isoformat()
    series = memory.collect_registry_series(180, 10)
    if memory_identity(expected) != identity:
        raise ValueError("boot identity or configuration changed during capture")
    samples = series["samples"]
    successful_captures = sum(row["capture_status"] == "ok" for row in samples)
    report = {"schema": 1, "phase": phase, "identity": identity,
              "status": "captured-observation" if len(samples) >= 2 and successful_captures == len(samples)
                        else "partial-observation",
              "hardware_verdict": "UNASSESSED", "successful_captures": successful_captures,
              "started_utc": started, "finished_utc": datetime.now(timezone.utc).isoformat(),
              "memory": series,
              "limitation": "Short read-only observation; capture success does not imply usable counters, "
                            "same accelerator identity, stable performance, or absence of a leak. "
                            "Compare matched ordinary workloads and record actual symptoms separately."}
    write_checkpoint(output, report)
    return report


def shutdown_checkpoint(expected, output):
    expected = expected.upper()
    if UUID.fullmatch(expected) is None:
        raise ValueError("invalid expected UUID")
    started = datetime.now(timezone.utc).isoformat()
    identity = checkpoint_identity(expected)
    flags = successful(["/usr/sbin/sysctl", "-n", "kern.bootargs"], 5).decode().split()
    if "-wex-display13-trace" not in flags:
        raise ValueError("trace flag is required")
    build = successful(["/usr/bin/sw_vers", "-buildVersion"], 5).decode().strip()
    if re.fullmatch(r"[0-9]{2}[A-Z][0-9]+[a-z]?", build) is None:
        raise ValueError("invalid OS build")
    evidence = {}
    errors = []
    for key in CHECKPOINT_KEYS:
        try:
            raw = successful(["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", key], 5)
            rows = unique_rows(row for row in probe.analyze(raw)["lifecycle_receipts"]
                               if row["property"] == key) if raw.strip() else []
            if len(rows) != 1:
                evidence[key] = {"status": "missing" if not rows else "ambiguous"}
            else:
                evidence[key] = rows[0]
        except checked_exec.Cancelled:
            raise
        except (ValueError, OSError, checked_exec.SubprocessError) as exc:
            evidence[key] = {"status": "query-error"}
            errors.append({"key": key, "kind": type(exc).__name__})
    if checkpoint_identity(expected) != identity:
        raise ValueError("boot session changed during capture")
    complete = (not errors and
                evidence[probe.RESOURCE_RECENT_KEY]["status"] == "historical-resource-window" and
                evidence[probe.ZERO_SCANOUT_RECENT_KEY]["status"] == "historical-zero-scanout-window" and
                all(evidence[key].get("ready") is True for key in probe.LIFECYCLE_KEYS[:2]))
    report = {"schema": 1, "status": "checkpoint-captured" if complete else "partial-checkpoint",
              "uuid": identity[0], "boot_session_sha256": identity[1], "os_build": build,
              "flags": [flag for flag in FLAGS if flag in flags],
              "started_utc": started, "finished_utc": datetime.now(timezone.utc).isoformat(),
              "evidence": evidence, "errors": errors,
              "limitation": "User-space checkpoint only; separate queries are not atomic. "
                            "Missing/empty evidence is inconclusive. Does not capture events after export, "
                            "certify the shutdown frame, or guarantee survival of abrupt power loss."}
    write_checkpoint(output, report)
    return report


SHUTDOWN_MARKER = re.compile(
    r"WEX shutdown phase v1 marker=([0-9]{1,2}) phase=([123]) result=([0-9a-fA-F]{8}) "
    r"cached=([012]) seq=([0-9]{1,19}) pipe=([0-3]) ctl=([0-9a-fA-F]{8}) "
    r"stride=([0-9a-fA-F]{8}) size=([0-9a-fA-F]{8}) programmedZero=([012]) liveZero=([012])\s*\Z")


def decode_shutdown_marker(message):
    match = SHUTDOWN_MARKER.search(message) if isinstance(message, str) and len(message) <= 4096 else None
    if match is None:
        return None
    fields = match.groups()
    marker, phase, result, cached, seq, pipe, control, stride, size, programmed, live = (
        int(value, 16 if index in (2, 6, 7, 8) else 10) for index, value in enumerate(fields))
    if not 1 <= marker <= 24 or (phase != 3 and result != 0):
        return None
    sample = None
    if cached == 1:
        if not 1 <= seq <= 2**63 - 1 or pipe >= 3:
            return None
        sample = probe.zero_scanout_receipt(
            seq, struct.pack("<8Q", 1, seq, pipe, control, stride, size, programmed, live))
        if sample["status"] == "unsupported-layout":
            return None
    elif (seq, pipe, control, stride, size, programmed, live) != (0, 3, 0xffffffff, 0xffffffff, 0xffffffff, 2, 2):
        return None
    return {"marker": marker, "phase": {1: "native-entry", 2: "before-power-override", 3: "native-return"}[phase],
            "native_result": result if phase == 3 else None,
            "cache_status": {0: "empty", 1: "observed", 2: "overlap"}[cached],
            "cached_scanout": sample}


def recover_shutdown_markers(checkpoint, logs):
    if not isinstance(checkpoint, dict) or type(checkpoint.get("schema")) is not int or checkpoint["schema"] != 1:
        raise ValueError("invalid checkpoint schema")
    digest, uuid, flags = (checkpoint.get(key) for key in ("boot_session_sha256", "uuid", "flags"))
    if (not isinstance(digest, str) or re.fullmatch(r"[0-9a-f]{64}", digest) is None or
            not isinstance(uuid, str) or UUID.fullmatch(uuid) is None or
            not isinstance(flags, list) or "-wex-display13-trace" not in flags or
            checkpoint.get("status") not in ("checkpoint-captured", "partial-checkpoint") or
            not isinstance(logs, list) or len(logs) > 4096):
        raise ValueError("invalid checkpoint or log export")
    records, conflicts = {}, set()
    rejected = foreign = 0
    for event in logs:
        if not isinstance(event, dict):
            rejected += 1
            continue
        message = event.get("eventMessage")
        if not isinstance(message, str) or "WEX shutdown phase v1 " not in message:
            continue
        session = event.get("bootUUID")
        if (not isinstance(session, str) or UUID.fullmatch(session) is None or
                hashlib.sha256(session.upper().encode("ascii")).hexdigest() != digest):
            foreign += 1
            continue
        process = event.get("processImagePath")
        row = decode_shutdown_marker(message)
        if not isinstance(process, str) or Path(process).name != "kernel" or row is None:
            rejected += 1
            continue
        marker = row["marker"]
        if marker in records and records[marker] != row:
            conflicts.add(marker)
        records[marker] = row
    return {"schema": 1, "status": ("ambiguous-markers" if conflicts else
                                    "matched-phase-markers" if records else "no-matched-markers"),
            "checkpoint_uuid": uuid, "boot_session_sha256": digest,
            "markers": [records[n] for n in sorted(records) if n not in conflicts],
            "conflicting_markers": sorted(conflicts), "rejected": rejected,
            "foreign_or_unknown_boot": foreign,
            "limitation": "Boot-matched exported log markers are not authenticated live samples. "
                          "Cached observations may precede shutdown. Admission sequence is not call pairing. "
                          "Absent markers may have been lost; power-off versus restart is not established."}


def read_shutdown_json(path):
    with path.open("rb") as stream:
        raw = stream.read(4 * 1024 * 1024 + 1)
    if len(raw) > 4 * 1024 * 1024:
        raise ValueError("shutdown evidence exceeds input budget")
    return json.loads(raw)


def valid_observation_identity(row):
    return (isinstance(row, dict) and type(row.get("ddi")) is int and 0 <= row["ddi"] <= 1 and
            type(row.get("pipe")) is int and 0 <= row["pipe"] < 3)


def policy_status(display, arm):
    observations = display.get("observations", {})
    if arm in ("e6-st1", "e6-round", "e6-st2"):
        trial = {"e6-st1": 1, "e6-round": 2, "e6-st2": 3}[arm]
        rows = observations.get("WEXE6ExperimentObserved", [])
        if not rows:
            return "missing"
        identities = set()
        for row in rows:
            if (not valid_observation_identity(row) or row.get("status") != "conditional-readback" or row.get("experiment") != trial or
                    row.get("reported_match") is not True or not all(
                        row.get(side, {}).get("enabled") is True and
                        row.get(side, {}).get("target_code") == 2 and
                        row.get(side, {}).get("type_code") == {1: 1, 2: 0, 3: 2}[trial] and
                        row.get(side, {}).get("pixel_truncation_bit") is (trial != 2) and
                        type(row.get(side, {}).get("pipe_precision_bit")) is bool
                        for side in ("plan", "live")) or
                    row["plan"]["pipe_precision_bit"] != row["live"]["pipe_precision_bit"]):
                return "unconfirmed"
            identities.add((row.get("ddi"), row.get("pipe")))
        return "conditional-match" if len(identities) == 1 else "ambiguous"
    if arm not in ("e6-spatial", "e6-trunc"):
        return "not-requested"
    keys = ["WEXE6Display13Observed"]
    if arm == "e6-trunc":
        keys.append("WEXE6RoundingObserved")
    identities = []
    for key in keys:
        rows = observations.get(key, [])
        if not rows:
            return "missing"
        for row in rows:
            if (not valid_observation_identity(row) or row.get("status") != "conditional-readback" or
                    row.get("reported_match") is not True or
                    not all(row.get(side, {}).get("spatial6_bits") is True and
                            type(row.get(side, {}).get("pipe_precision_bit")) is bool
                            for side in ("plan", "live")) or
                    row["plan"]["pipe_precision_bit"] != row["live"]["pipe_precision_bit"]):
                return "unconfirmed"
            if arm == "e6-trunc" and not all(
                    row.get(side, {}).get("pixel_truncation_bit") is True
                    for side in ("plan", "live")):
                return "unconfirmed"
            identities.append((row.get("ddi"), row.get("pipe")))
    if len(set(identities)) != 1:
        return "ambiguous"
    return "conditional-match"


def swift(name, directory):
    if name not in ("e6_color_profile", "e6_color_benchmark"):
        raise ValueError("unknown Swift probe")
    run = checked_exec.swift_probe(name, directory)
    data = json.loads(run.stdout)
    if not isinstance(data, dict):
        raise ValueError("invalid Swift report")
    return {"exit_code": run.returncode, "report": data}


def collect(expected, arm, output, *, run_offscreen=False):
    expected = expected.upper()
    if UUID.fullmatch(expected) is None:
        raise ValueError("invalid expected UUID")
    actual = loaded_uuid(successful(["/usr/bin/kmutil", "showloaded"]).decode())
    if actual != expected:
        raise ValueError("loaded kext UUID differs from expected")
    flags = successful(["/usr/sbin/sysctl", "-n", "kern.bootargs"]).decode().split()
    chosen = [flag for flag in FLAGS if flag in flags]
    if not flags_match(arm, chosen):
        raise ValueError("boot flags do not match comparison arm")
    report = {"schema": 1, "arm": arm, "uuid": actual, "flags": chosen,
              "visual_status": "manual-comparison-pending", "errors": []}
    # Reject an existing destination before starting optional GPU work.
    if output.exists() or output.is_symlink():
        raise FileExistsError("qualification destination already exists")
    if not output.parent.is_dir():
        raise FileNotFoundError("qualification destination parent is unavailable")
    for key, action in (("display", snapshot),
                        ("os_build", lambda: successful(["/usr/bin/sw_vers", "-buildVersion"]).decode().strip())):
        try:
            report[key] = action()
        except checked_exec.Cancelled:
            raise
        except (ValueError, OSError, checked_exec.SubprocessError) as exc:
            report["errors"].append({"stage": key, "kind": type(exc).__name__})
    for error in report.get("display", {}).get("query_errors", []):
        report["errors"].append({"stage": "display-query", **error})
    report["hardware_policy_status"] = policy_status(report.get("display", {}), arm)
    if report["hardware_policy_status"] not in ("not-requested", "conditional-match"):
        report["errors"].append({"stage": "hardware-policy",
                                 "kind": report["hardware_policy_status"]})
    # Metadata collection must not silently launch a GPU workload.
    stages = [("profile", "e6_color_profile")]
    report["benchmark_status"] = "not-run"
    if run_offscreen:
        stages.append(("benchmark", "e6_color_benchmark"))
        report["benchmark_status"] = "requested"
    with tempfile.TemporaryDirectory() as temp:
        for key, name in stages:
            try:
                report[key] = swift(name, temp)
                if report[key]["exit_code"]:
                    report["errors"].append({"stage": key, "kind": "nonzero-exit"})
            except checked_exec.Cancelled:
                raise
            except (ValueError, OSError, checked_exec.SubprocessError) as exc:
                report["errors"].append({"stage": key, "kind": type(exc).__name__})
    ramp = probe.pattern(1920, 1080)
    report_text = json.dumps(report, indent=2, allow_nan=False)+"\n"
    # Reserve the destination only after collection, so cancellation leaves
    # the same path retryable. mkdir still rejects a concurrent publisher.
    output.mkdir(parents=False, exist_ok=False)
    (output/"ramp.png").write_bytes(ramp)
    (output/"report.json").write_text(report_text)
    return report


def profile_signature(report):
    profile = report.get("profile")
    if not isinstance(profile, dict) or type(profile.get("exit_code")) is not int or profile["exit_code"] != 0:
        return None
    payload = profile.get("report")
    if (not isinstance(payload, dict) or type(payload.get("schema")) is not int or
            payload["schema"] != 1 or payload.get("status") != "user-space-observation"):
        return None
    rows = payload.get("displays")
    if not isinstance(rows, list) or not 1 <= len(rows) <= 32:
        return None
    keys = ("vendor", "product", "width", "height", "pixel_width", "pixel_height")
    signature = []
    for row in rows:
        if not isinstance(row, dict) or type(row.get("built_in")) is not bool:
            return None
        if any(type(row.get(key)) is not int or not 0 < row[key] < 2**32 for key in keys):
            return None
        refresh, digest = row.get("refresh_hz"), row.get("icc_sha256")
        if type(refresh) not in (int, float) or not 0 < refresh < float("inf"):
            return None
        if not isinstance(digest, str) or re.fullmatch(r"[0-9a-fA-F]{64}", digest) is None:
            return None
        signature.append((row["built_in"], *(row[key] for key in keys), refresh, digest.lower()))
    return sorted(signature)


def valid_comparison_report(report):
    if not isinstance(report, dict) or type(report.get("schema")) is not int or report["schema"] != 1:
        return False
    arm, flags, uuid, build = (report.get(key) for key in ("arm", "flags", "uuid", "os_build"))
    if (not isinstance(arm, str) or not isinstance(uuid, str) or UUID.fullmatch(uuid) is None or
            not isinstance(build, str) or not build or build != build.strip() or
            not isinstance(flags, list) or not all(isinstance(flag, str) and flag in FLAGS for flag in flags) or
            len(set(flags)) != len(flags) or not flags_match(arm, flags) or
            report.get("errors") != [] or report.get("benchmark_status") != "requested"):
        return False
    display = report.get("display")
    if not isinstance(display, dict) or not isinstance(display.get("observations"), dict):
        return False
    if display.get("query_errors", []):
        return False
    expected = "not-requested" if arm in ("upstream", "e51", "e6-off") else "conditional-match"
    if report.get("hardware_policy_status") != expected:
        return False
    try:
        return policy_status(display, arm) == expected
    except (AttributeError, TypeError):
        return False


def compare(before, after):
    if not valid_comparison_report(before) or not valid_comparison_report(after):
        return {"status": "incomparable", "reason": "invalid or incomplete comparison metadata"}
    a, b = profile_signature(before), profile_signature(after)
    same = (a is not None and a == b and bool(before.get("os_build")) and
            before.get("os_build") == after.get("os_build"))
    # Matching display profiles is necessary, not sufficient: physical camera,
    # brightness, angle and donor payload are independent manual controls.
    if not same or before.get("errors") or after.get("errors"):
        return {"status": "incomparable", "reason": "missing evidence or OS/profile/mode mismatch"}
    if (FLAGS[2] in before.get("flags", [])) != (FLAGS[2] in after.get("flags", [])):
        return {"status": "incomparable", "reason": "trace configuration mismatch"}
    if any((FLAGS[i] in before.get("flags", [])) != (FLAGS[i] in after.get("flags", []))
           for i in (3, 6, 9)):
        return {"status": "incomparable", "reason": "RPS response configuration mismatch"}
    if (FLAGS[8] in before.get("flags", [])) != (FLAGS[8] in after.get("flags", [])):
        return {"status": "incomparable", "reason": "CSB posting-read configuration mismatch"}
    expected = {(f, p) for f in ("rgba8Unorm", "rgb10a2Unorm", "rgba16Float")
                for p in ("gray", "dark-gray", "mixed-rgb", "alpha-blend")}

    def benchmark_payload(report):
        benchmark = report.get("benchmark")
        if (not isinstance(benchmark, dict) or type(benchmark.get("exit_code")) is not int or
                benchmark["exit_code"] != 0):
            return {}
        payload = benchmark.get("report")
        if (not isinstance(payload, dict) or type(payload.get("schema")) is not int or
                payload["schema"] != 2 or payload.get("status") != "offscreen-only" or
                type(payload.get("width")) is not int or payload["width"] != 4096 or
                type(payload.get("height")) is not int or payload["height"] != 4):
            return {}
        return payload

    def metrics(payload):
        results = payload.get("results")
        if not isinstance(results, list) or len(results) != 3:
            return {}
        rows = {}
        for item in results:
            if not isinstance(item, dict) or item.get("status") != "measured-offscreen":
                return {}
            fmt, entries = item.get("format"), item.get("rows")
            if not isinstance(fmt, str) or not isinstance(entries, list) or len(entries) != 4:
                return {}
            for row in entries:
                if not isinstance(row, dict) or not isinstance(row.get("pattern"), str):
                    return {}
                key = (fmt, row["pattern"])
                rmse, codes = row.get("rmse"), row.get("distinct_red")
                bias, peak = row.get("bias"), row.get("max_error")
                reversals = row.get("red_reversals")
                # All are normalized RGB errors. Allow only rounding slack
                # in the inequalities |mean error| <= RMS <= peak error.
                if (key not in expected or key in rows or
                        type(rmse) not in (float, int) or not 0 <= rmse <= 1 or
                        type(bias) not in (float, int) or not -1 <= bias <= 1 or
                        type(peak) not in (float, int) or not 0 <= peak <= 1 or
                        abs(bias) > rmse + 1e-12 or rmse > peak + 1e-12 or
                        type(codes) is not int or not 1 <= codes <= 4096 or
                        type(reversals) is not int or not 0 <= reversals < 4096):
                    return {}
                rows[key] = row
        return rows

    payload_a, payload_b = benchmark_payload(before), benchmark_payload(after)
    def gpu_identity(payload):
        name, identity = payload.get("device"), payload.get("device_identity")
        if (not isinstance(name, str) or not name or not isinstance(identity, dict) or
                set(identity) != {"location", "number"} or identity["location"] != "built-in" or
                type(identity["number"]) is not int or identity["number"] not in (0, 1)):
            return None
        return name, identity["location"], identity["number"]

    gpu_a, gpu_b = gpu_identity(payload_a), gpu_identity(payload_b)
    if gpu_a is None or gpu_a != gpu_b:
        return {"status": "incomparable", "reason": "different or missing built-in GPU identity"}
    old, new = metrics(payload_a), metrics(payload_b)
    if set(old) != expected or set(new) != expected:
        return {"status": "incomparable", "reason": "missing or invalid benchmark rows"}
    return {"status": "matched-offscreen-comparison", "before_uuid": before["uuid"],
            "after_uuid": after["uuid"], "visual_status": "manual-comparison-pending",
            "differences": [{"format": f, "pattern": p,
                             **{f"{metric}_delta": new[(f, p)][metric] - old[(f, p)][metric]
                                for metric in ("rmse", "distinct_red", "bias", "max_error",
                                               "red_reversals")}}
                            for f, p in sorted(old)],
            "limitation": "Same unchanged machine only; does not prove physical dithering, scanout precision or visual improvement."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    run = sub.add_parser("collect")
    run.add_argument("--expected-uuid", required=True)
    run.add_argument("--arm", required=True, choices=ARMS)
    run.add_argument("--out", type=Path, required=True)
    run.add_argument("--run-offscreen", action="store_true",
                     help="explicit GPU workload; only after scheduler safety qualification")
    checkpoint = sub.add_parser("shutdown-checkpoint")
    checkpoint.add_argument("--expected-uuid", required=True)
    checkpoint.add_argument("--out", type=Path, required=True)
    memory_run = sub.add_parser("memory-checkpoint")
    memory_run.add_argument("--expected-uuid", required=True)
    memory_run.add_argument("--phase", choices=("early", "late"), required=True)
    memory_run.add_argument("--out", type=Path, required=True)
    recovery = sub.add_parser("shutdown-log")
    recovery.add_argument("--checkpoint", type=Path, required=True)
    recovery.add_argument("--log-json", type=Path, required=True)
    diff = sub.add_parser("compare")
    diff.add_argument("before", type=Path)
    diff.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        if args.action == "collect":
            report = collect(args.expected_uuid, args.arm, args.out, run_offscreen=args.run_offscreen)
            print(f"Report: {args.out/'report.json'}")
            return 1 if report["errors"] else 0
        if args.action == "shutdown-checkpoint":
            report = shutdown_checkpoint(args.expected_uuid, args.out)
            print(f"Checkpoint: {args.out/'checkpoint.json'}")
            return 0 if report["status"] == "checkpoint-captured" else 1
        if args.action == "memory-checkpoint":
            report = memory_checkpoint(args.expected_uuid, args.phase, args.out)
            print(f"Checkpoint: {args.out/'checkpoint.json'}")
            return 0 if report["status"] == "captured-observation" else 1
        if args.action == "shutdown-log":
            report = recover_shutdown_markers(read_shutdown_json(args.checkpoint), read_shutdown_json(args.log_json))
            print(json.dumps(report, indent=2, allow_nan=False))
            return 0 if report["status"] == "matched-phase-markers" else 1
        report = compare(json.loads(args.before.read_text()), json.loads(args.after.read_text()))
        print(json.dumps(report, indent=2, allow_nan=False))
        return 0 if report["status"] == "matched-offscreen-comparison" else 1
    except checked_exec.Cancelled as exc:
        print(f"E6 qualification cancelled by signal {exc.signum}", file=sys.stderr)
        return 128 + exc.signum
    except (ValueError, OSError, checked_exec.SubprocessError, KeyError, TypeError) as exc:
        print(f"E6 qualification stopped: {type(exc).__name__}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
