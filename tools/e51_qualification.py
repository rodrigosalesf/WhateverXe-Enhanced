#!/usr/bin/env python3
"""Bounded E5.1 qualification; no EFI changes or long-duration certification."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import time

import checked_exec
import gpu_telemetry_probe as telemetry
import plist_safe
import q6_checkpoint as checkpoint

ROOT = Path(__file__).resolve().parents[1]
DURATION = 180
MAX_DURATION = 3600


def duration_seconds(value):
    seconds = int(value)
    if not DURATION <= seconds <= MAX_DURATION:
        raise argparse.ArgumentTypeError("duration must be 180 to 3600 seconds")
    return seconds
ITERATIONS = 1000
UUID_RE = re.compile(r"\b[0-9A-Fa-f]{8}(?:-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}\b")


def loaded_uuid(text):
    rows = [row for row in text.splitlines() if "org.b00t0x.WhateverXe " in row]
    if len(rows) != 1:
        raise ValueError("expected exactly one loaded WhateverXe")
    match = UUID_RE.search(rows[0])
    if not match:
        raise ValueError("loaded kext UUID unavailable")
    return match.group().upper()


def command(*args, timeout=30):
    return subprocess.check_output(args, stderr=subprocess.STDOUT, timeout=timeout, text=True)


def system_text(*args):
    result = checked_exec.system(args)
    result.check_returncode()
    return result.stdout.decode()


def single_accelerator_matches(raw, registry):
    roots = plist_safe.loads(raw)
    if not isinstance(roots, list) or len(roots) != 1 or not isinstance(roots[0], dict):
        return False
    identity = roots[0].get("IORegistryEntryID")
    return type(identity) is int and 0 < identity < 2**64 and hex(identity) == registry


def snapshot(registry):
    # The live CSB receipt is global, not attached to an accelerator. Do not
    # certify a multi-accelerator machine from ambiguous scheduler evidence.
    before = checked_exec.accelerator_snapshot(xml=True, timeout=15)
    result = checked_exec.system(["/usr/sbin/ioreg", "-a", "-r", "-d", "1",
                                  "-k", "TGLCSB12Live"], timeout=15)
    result.check_returncode()
    after = checked_exec.accelerator_snapshot(xml=True, timeout=15)
    report = telemetry.analyze_scheduler(result.stdout)
    report["single_accelerator_matches"] = (
        single_accelerator_matches(before.stdout, registry) and
        single_accelerator_matches(after.stdout, registry))
    return report


def preflight(report):
    if report.get("single_accelerator_matches") is not True:
        return ["unverified-or-ambiguous-scheduler-device"]
    if (len(report.get("csb", [])) != 1 or len(report.get("recovery", [])) != 1 or
            report["csb"][0].get("status") != "observed-nonatomic" or
            report["recovery"][0].get("status") != "observed-nonatomic"):
        return ["missing-or-ambiguous-scheduler-evidence"]
    engines = report["csb"][0]["engines"]
    if len(engines) != 6 or any(row["engine_index"] != i for i, row in enumerate(engines)):
        return ["unexpected-engine-layout"]
    findings = []
    if not any(row["hardware_ready"] for row in engines):
        findings.append("no-ready-engine")
    if any(row["error"] for row in engines if row["hardware_ready"]):
        findings.append("active-engine-error")
    if any(row["error"] not in (0, 1) for row in engines if not row["hardware_ready"]):
        findings.append("inactive-engine-error")
    recovery = report["recovery"][0]
    if recovery["calls"] != recovery["returns"]:
        findings.append("recovery-unbalanced")
    if any(report["noccs_configured"]):
        findings.append("noccs-experiment-enabled")
    return findings


def compare(before, after):
    findings = sorted(set(preflight(before) + preflight(after)))
    if any(item in findings for item in ("unverified-or-ambiguous-scheduler-device",
                                        "missing-or-ambiguous-scheduler-evidence",
                                        "unexpected-engine-layout")):
        return findings
    old, new = before["csb"][0]["engines"], after["csb"][0]["engines"]
    if len(old) != 6 or len(new) != 6:
        return ["unexpected-engine-count"]
    progress = 0
    for index, (a, b) in enumerate(zip(old, new)):
        if a["engine_index"] != index or b["engine_index"] != index:
            return ["unexpected-engine-index"]
        if a["hardware_ready"] != b["hardware_ready"]:
            findings.append(f"engine-{index}-readiness-changed")
        if a["hardware_ready"] or b["hardware_ready"]:
            if a["error"] or b["error"]:
                findings.append(f"engine-{index}-error")
        elif a["error"] != b["error"] or b["error"] not in (0, 1):
            findings.append(f"engine-{index}-inactive-error")
        for key in ("consumed", "retries", "mmio_fallback", "resets"):
            if b[key] < a[key]:
                findings.append(f"engine-{index}-{key}-regressed")
        for key in ("resets", "mmio_fallback"):
            if b[key] != a[key]:
                findings.append(f"engine-{index}-{key}-changed")
        if a["hardware_ready"] and b["hardware_ready"]:
            progress += max(0, b["consumed"] - a["consumed"])
    if not progress:
        findings.append("no-active-engine-progress")
    a, b = before["recovery"][0], after["recovery"][0]
    if a["calls"] != b["calls"] or a["returns"] != b["returns"]:
        findings.append("recovery-count-changed")
    if any(before["noccs_configured"] + after["noccs_configured"]):
        findings.append("noccs-experiment-enabled")
    return findings


def verified(text, registry):
    return all(f"PASS registry-id={registry} {name} iterations={ITERATIONS}" in text.splitlines()
               for name in ("compute-output-verified", "render-pixels-verified"))


def worker(probe, registry, duration=DURATION, sample_dir=None):
    start = time.monotonic()
    cycles = 0
    previous = None
    if sample_dir is not None:
        previous = json.loads((sample_dir / "scheduler-before.json").read_text())
        if preflight(previous):
            return 1
    while time.monotonic() - start < duration:
        print(f"Stress GPU: {int(time.monotonic() - start)} / {duration}", flush=True)
        if sample_dir is not None:
            checkpoint.checkpoint(sample_dir / "cycle-live.json",
                                  {"cycle": cycles + 1, "state": "running",
                                   "elapsed_seconds": round(time.monotonic()-start, 3)})
        try:
            output = command(str(probe), "--registry-id", registry, "--iterations",
                             str(ITERATIONS), timeout=90)
        except subprocess.CalledProcessError as error:
            if error.output:
                print(error.output, end="", flush=True)
            raise
        print(output, end="", flush=True)
        if not verified(output, registry):
            return 1
        cycles += 1
        now = time.monotonic()
        if previous is not None:
            current = snapshot(registry)
            findings = compare(previous, current)
            checkpoint.checkpoint(sample_dir / "scheduler-live.json",
                                  {"elapsed_seconds": round(now-start, 3), "cycles": cycles,
                                   "findings": findings, "scheduler": current})
            if findings:
                print(json.dumps({"scheduler_findings": findings}), flush=True)
                return 1
            previous = current
            checkpoint.checkpoint(sample_dir / "cycle-live.json",
                                  {"cycle": cycles, "state": "verified",
                                   "elapsed_seconds": round(now-start, 3)})
    print(f"Verified complete cycles: {cycles}", flush=True)
    if cycles == 0:
        return 1
    return 0


def run(args):
    if sys.platform != "darwin":
        raise ValueError("physical test requires macOS")
    expected = args.expected_uuid.upper()
    if not UUID_RE.fullmatch(expected):
        raise ValueError("invalid expected CI package UUID")
    before_uuid = loaded_uuid(system_text("/usr/bin/kmutil", "showloaded"))
    if before_uuid != expected:
        raise ValueError("loaded UUID does not match expected CI artifact")
    boot = checkpoint.boot_identity()
    if not boot:
        raise ValueError("boot session unavailable")
    if "-wex-noccs" in system_text("/usr/sbin/sysctl", "-n", "kern.bootargs").split():
        raise ValueError("disable experimental NoCCS before baseline")
    output = args.out.resolve()
    output.mkdir(mode=0o700, parents=True, exist_ok=False)
    probe = output / "metal_probe"
    subprocess.run(["/usr/bin/xcrun", "swiftc", "-swift-version", "5",
                    str(ROOT / "tools/metal_probe.swift"), "-o", str(probe)],
                   check=True, timeout=120)
    before = snapshot(args.registry_id)
    checkpoint.checkpoint(output / "scheduler-before.json", before)
    initial_findings = preflight(before)
    if initial_findings:
        checkpoint.checkpoint(output / "summary.json",
                              {"status": "baseline-rejected", "findings": initial_findings,
                               "long_duration_verified": False})
        return 1
    meta = {"commit": command("/usr/bin/git", "-C", str(ROOT), "rev-parse", "HEAD").strip(),
            "loaded_uuid": before_uuid,
            "macos_build": system_text("/usr/bin/sw_vers", "-buildVersion").strip(),
            "registry_id": args.registry_id, "requested_seconds": args.duration}
    rc = checkpoint.execute(output / "stress", "E5.1-bounded", meta,
                            [sys.executable, str(Path(__file__).resolve()), "worker",
                             "--probe", str(probe), "--registry-id", args.registry_id,
                             "--duration", str(args.duration), "--sample-dir", str(output)], 2)
    if rc:
        checkpoint.checkpoint(output / "summary.json", {"status": "workload-failed",
                              "metadata": meta, "long_duration_verified": False})
        return rc
    after = snapshot(args.registry_id)
    checkpoint.checkpoint(output / "scheduler-after.json", after)
    findings = compare(before, after)
    if checkpoint.boot_identity() != boot:
        findings.append("boot-session-changed")
    if loaded_uuid(system_text("/usr/bin/kmutil", "showloaded")) != before_uuid:
        findings.append("loaded-uuid-changed")
    record = {"status": "review-required" if findings else (
                  "short-workload-pass" if args.duration == DURATION else "extended-workload-pass"),
              "findings": findings, "metadata": meta, "long_duration_verified": False,
              "manual_review_required": ["display-and-input", "video-playback",
                                         "ordinary-use", "rollback", "panic-history"]}
    checkpoint.checkpoint(output / "summary.json", record)
    print(json.dumps(record, indent=2))
    return int(bool(findings))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    local = sub.add_parser("run")
    local.add_argument("--expected-uuid", required=True)
    local.add_argument("--out", type=Path, required=True)
    child = sub.add_parser("worker")
    child.add_argument("--probe", type=Path, required=True)
    child.add_argument("--sample-dir", type=Path)
    for item in (local, child):
        item.add_argument("--registry-id", required=True)
        item.add_argument("--duration", type=duration_seconds, default=DURATION)
    args = parser.parse_args()
    if not re.fullmatch(r"0x[0-9a-f]+", args.registry_id):
        parser.error("registry-id must be lowercase hexadecimal")
    registry = int(args.registry_id, 16)
    if not 0 < registry < 2**64:
        parser.error("registry-id must be a nonzero uint64")
    args.registry_id = hex(registry)
    try:
        return run(args) if args.action == "run" else worker(args.probe, args.registry_id, args.duration, args.sample_dir)
    except (OSError, ValueError,
            subprocess.SubprocessError) as error:
        parser.exit(2, f"Qualification stopped: {error}\n")


if __name__ == "__main__":
    sys.exit(main())
