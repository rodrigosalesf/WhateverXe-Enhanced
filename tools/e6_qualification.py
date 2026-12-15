#!/usr/bin/env python3
"""Consolidated, read-only physical E6 collection and matched-arm comparison."""
import argparse
import json
from pathlib import Path
import re
import checked_exec
import sys
import tempfile

from capture_json import unique_object
import e6_display_probe as probe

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
    for key in ("panels", "gamma_receipts", "scanout_receipts"):
        first[key] = unique_rows(row for piece in pieces for row in piece[key])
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
    return snapshot_keys(keys)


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


def policy_status(display, arm):
    observations = display.get("observations", {})
    if arm in ("e6-st1", "e6-round", "e6-st2"):
        trial = {"e6-st1": 1, "e6-round": 2, "e6-st2": 3}[arm]
        rows = observations.get("WEXE6ExperimentObserved", [])
        if not rows:
            return "missing"
        identities = set()
        for row in rows:
            if (row.get("status") != "conditional-readback" or row.get("experiment") != trial or
                    row.get("reported_match") is not True or not all(
                        row.get(side, {}).get("enabled") is True and
                        row.get(side, {}).get("target_code") == 2 and
                        row.get(side, {}).get("type_code") == {1: 1, 2: 0, 3: 2}[trial] and
                        row.get(side, {}).get("pixel_truncation_bit") is (trial != 2)
                        for side in ("plan", "live"))):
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
            if (row.get("status") != "conditional-readback" or
                    row.get("reported_match") is not True or
                    not all(row.get(side, {}).get("spatial6_bits") is True
                            for side in ("plan", "live"))):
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
    data = json.loads(run.stdout, object_pairs_hook=unique_object)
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
    output.mkdir(parents=False, exist_ok=False)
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
    (output/"ramp.png").write_bytes(probe.pattern(1920, 1080))
    (output/"report.json").write_text(json.dumps(report, indent=2, allow_nan=False)+"\n")
    return report


def successful_report(report, name):
    section = report.get(name) if isinstance(report, dict) else None
    if not isinstance(section, dict) or type(section.get("exit_code")) is not int or section["exit_code"] != 0:
        return {}
    payload = section.get("report")
    return payload if isinstance(payload, dict) else {}


def profile_signature(report):
    rows = successful_report(report, "profile").get("displays")
    if not isinstance(rows, list) or not rows:
        return None
    keys = ("built_in", "vendor", "product", "width", "height",
            "pixel_width", "pixel_height", "refresh_hz", "icc_sha256")
    if any(not isinstance(row, dict) or any(key not in row for key in keys)
           or not row["icc_sha256"] for row in rows):
        return None
    return sorted(json.dumps({key: row[key] for key in keys}, sort_keys=True) for row in rows)


# One red component per pixel in the Swift benchmark's 4096-pixel ramp.
RED_LIMITS = {"rgba8Unorm": 256, "rgb10a2Unorm": 1024, "rgba16Float": 4096}
PATTERNS = ("gray", "dark-gray", "mixed-rgb", "alpha-blend")


def valid_ramp(row, limit):
    if not isinstance(row, dict) or row.get("pattern") not in PATTERNS:
        return False
    rmse, codes = row.get("rmse"), row.get("distinct_red")
    return (type(rmse) in (float, int) and 0 <= rmse <= 1 and
            type(codes) is int and 1 <= codes <= limit)


def benchmark_metrics(report):
    payload = successful_report(report, "benchmark")
    gpu, results = payload.get("device"), payload.get("results")
    if not isinstance(gpu, str) or not gpu or not isinstance(results, list):
        return None, {}
    rows = {}
    for item in results:
        if not isinstance(item, dict) or item.get("status") != "measured-offscreen":
            return gpu, {}
        fmt, samples = item.get("format"), item.get("rows")
        if not isinstance(fmt, str) or fmt not in RED_LIMITS or not isinstance(samples, list):
            return gpu, {}
        for row in samples:
            if not valid_ramp(row, RED_LIMITS[fmt]):
                return gpu, {}
            key = (fmt, row["pattern"])
            if key in rows:
                return gpu, {}
            rows[key] = row
    # Only known, unique (format, pattern) pairs were admitted.
    return gpu, rows if len(rows) == len(RED_LIMITS) * len(PATTERNS) else {}


def compare(before, after):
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
    gpu_a, old = benchmark_metrics(before)
    gpu_b, new = benchmark_metrics(after)
    if not gpu_a or gpu_a != gpu_b:
        return {"status": "incomparable", "reason": "different or missing GPU identity"}
    if not old or not new:
        return {"status": "incomparable", "reason": "missing benchmark rows"}
    return {"status": "matched-offscreen-comparison", "before_uuid": before["uuid"],
            "after_uuid": after["uuid"], "visual_status": "manual-comparison-pending",
            "differences": [{"format": f, "pattern": p, "rmse_delta": new[(f,p)]["rmse"]-old[(f,p)]["rmse"],
                             "distinct_red_delta": new[(f,p)]["distinct_red"]-old[(f,p)]["distinct_red"]}
                            for f,p in sorted(old)],
            "limitation": "Does not prove physical dithering, scanout precision or visual improvement."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    run = sub.add_parser("collect")
    run.add_argument("--expected-uuid", required=True)
    run.add_argument("--arm", required=True, choices=ARMS)
    run.add_argument("--out", type=Path, required=True)
    run.add_argument("--run-offscreen", action="store_true",
                     help="explicit GPU workload; only after scheduler safety qualification")
    diff = sub.add_parser("compare")
    diff.add_argument("before", type=Path)
    diff.add_argument("after", type=Path)
    args = parser.parse_args()
    try:
        if args.action == "collect":
            report = collect(args.expected_uuid, args.arm, args.out, run_offscreen=args.run_offscreen)
            print(f"Report: {args.out/'report.json'}")
            return 1 if report["errors"] else 0
        report = compare(json.loads(args.before.read_text(), object_pairs_hook=unique_object),
                         json.loads(args.after.read_text(), object_pairs_hook=unique_object))
        print(json.dumps(report, indent=2, allow_nan=False))
        return 0 if report["status"] == "matched-offscreen-comparison" else 1
    except checked_exec.Cancelled as exc:
        print(f"E6 qualification cancelled by signal {exc.signum}", file=sys.stderr)
        return 128 + exc.signum
    except (ValueError, OSError, checked_exec.SubprocessError, KeyError, TypeError, RecursionError) as exc:
        print(f"E6 qualification stopped: {type(exc).__name__}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
