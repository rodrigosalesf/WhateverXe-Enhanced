#!/usr/bin/env python3
"""Collect a filtered, read-only graphics and energy report on Intel macOS."""

import argparse
from datetime import datetime, timezone
import json
import math
import os
import platform
import re
import statistics
import struct
import subprocess
import sys

import checked_exec
import gpu_telemetry_probe
import plist_safe

SCENARIOS = (
    "idle-display-on",
    "idle-display-off",
    "h264",
    "hevc",
    "vp9",
    "av1",
    "metal-compute",
    "ui-load",
    "before-sleep",
    "after-wake",
)
SCHEDULER_PROPERTIES = {
    "TGLCSB12Live": "csb",
    "TGLPowerSample": "power",
    "N97GTPowerSample": "power",
    "TGLRecoveryLive": "recovery",
    "WEXEnhancedNoCCSConfigured": "noccs_configured",
}
POWER_LIMIT = 2 * 1024 * 1024
EXPECTED_SAMPLES = 60
SAMPLE_HEADER = re.compile(
    rb"^\*{3,4} Sampled system activity .+ \((\d+(?:\.\d+)?)ms elapsed\)(?: \*{3,4})?$"
)
NUMBER = rb"(\d{1,9}(?:\.\d{1,9})?)"
PACKAGE = re.compile(
    rb"Intel energy model derived package power \(CPUs\+GT\+SA\):\s*" + NUMBER + rb"\s*W"
)
CSTATES = re.compile(rb"Package 0 C-state residency:\s*" + NUMBER + rb"%\s*\(([^()]*)\)")
CSTATE = re.compile(rb"\bC(2|3|6|7|8|9|10):\s*" + NUMBER + rb"%")
GPU_ACTIVE = re.compile(rb"GPU Active(?: residency)?:\s*" + NUMBER + rb"%(?:\s*\([^()]*\))?", re.I)
CORES_ACTIVE = re.compile(rb"Cores Active:\s*" + NUMBER + rb"%(?:\s*\([^()]*\))?")
BUILD = re.compile(rb"[0-9]{2}[A-Z][0-9]{1,6}[a-z]?")
POWER_INPUT = re.compile(rb"Now drawing from '(AC Power|Battery Power|UPS Power)'")


def power_sample(lines, elapsed_ms):
    row = {"elapsed_ms": elapsed_ms}
    values = {}

    def record(name, value, maximum=100):
        # A repeated domain in one window is ambiguous, even if numerically identical.
        values[name] = value if name not in values and value <= maximum else None

    for line in lines:
        line = line.strip()
        if match := PACKAGE.fullmatch(line):
            record("package_w", float(match[1]), maximum=math.inf)
        elif match := CSTATES.fullmatch(line):
            record("package_idle_percent", float(match[1]))
            for state, percent in CSTATE.findall(match[2]):
                record(f"package_c{state.decode()}_percent", float(percent))
        elif match := GPU_ACTIVE.fullmatch(line):
            record("gpu_active_percent", float(match[1]))
        elif match := CORES_ACTIVE.fullmatch(line):
            record("cores_active_percent", float(match[1]))
    return {**row, **values}


def analyze_power(raw):
    """Summarize independent, labeled Intel sample windows."""
    if len(raw) > POWER_LIMIT:
        raise ValueError("power log exceeds input limit")
    rows = []
    lines = []
    elapsed = None
    for line in raw.splitlines():
        if not line.lstrip(b"*").startswith(b" Sampled system activity"):
            if elapsed is not None:
                lines.append(line)
            continue
        if elapsed is not None:
            rows.append(power_sample(lines, elapsed))
        if len(rows) >= EXPECTED_SAMPLES:
            raise ValueError("too many sample windows")
        lines = []
        match = SAMPLE_HEADER.fullmatch(line)
        if match is None or len(match[1]) > 20 or not 0 < float(match[1]) < 600000:
            raise ValueError("unsupported sample header")
        elapsed = float(match[1])
    if elapsed is not None:
        rows.append(power_sample(lines, elapsed))
    valid_rows = [row for row in rows if row.get("package_w") is not None]
    watts = [row["package_w"] for row in valid_rows]
    status = (
        "unavailable"
        if not watts
        else ("complete" if len(watts) == EXPECTED_SAMPLES else "partial")
    )
    summary = None
    if watts:
        valid_ms = math.fsum(row["elapsed_ms"] for row in valid_rows)
        summary = {
            "count": len(watts),
            "median_w": statistics.median(watts),
            "mean_w": statistics.mean(watts),
            "population_sd_w": statistics.pstdev(watts),
            "min_w": min(watts),
            "max_w": max(watts),
            "duration_weighted_mean_w": math.fsum(
                row["package_w"] * row["elapsed_ms"] for row in valid_rows
            )
            / valid_ms,
            "reported_elapsed_ms": valid_ms,
        }
    return {
        "status": status,
        "domain": "intel-cpus-gt-sa",
        "expected_windows": EXPECTED_SAMPLES,
        "windows": rows,
        "package_summary": summary,
    }


def power_source(raw):
    matches = [match[1] for line in raw.splitlines() if (match := POWER_INPUT.fullmatch(line))]
    if len(matches) == 1:
        return matches[0].decode()
    raise ValueError("unknown power source")


def build_version(raw):
    if BUILD.fullmatch(raw.strip()):
        return raw.strip().decode()
    raise ValueError("unknown macOS build")


def registry_roots(raw):
    roots = plist_safe.loads(raw)
    if not isinstance(roots, list) or any(not isinstance(node, dict) for node in roots):
        raise ValueError("invalid registry roots")
    return roots


def pci_identity(raw):
    devices = []
    for node in registry_roots(raw):
        identity = node.get("WEXEnhancedPhysicalPCI")
        effective = node.get("WEXEnhancedEffectivePCI")
        revision = node.get("WEXEnhancedRevision")
        if type(identity) is not int or not 0 < identity < 0xFFFFFFFF:
            continue
        devices.append(
            {
                "physical": f"{identity & 0xFFFF:04x}:{identity >> 16:04x}",
                "effective": f"{effective & 0xFFFF:04x}:{effective >> 16:04x}"
                if type(effective) is int and 0 < effective < 0xFFFFFFFF
                else None,
                "revision": revision if type(revision) is int and 0 <= revision < 0xFF else None,
            }
        )
    return devices


def dmc_policy(raw):
    policies = []
    for node in registry_roots(raw):
        data = node.get("N97FBDMCPolicy")
        if not isinstance(data, bytes) or len(data) != 8:
            continue
        donor, selected = struct.unpack("<2I", data)
        policies.append({"donor_dc6config": donor, "selected_dc6config": selected})
    return policies


def capture(command, decode, run, timeout=15):
    try:
        result = run(command, timeout=timeout)
        if result.returncode:
            return {"status": "command-failed", "exit_code": result.returncode}
        return {"status": "captured", "data": decode(result.stdout)}
    except checked_exec.Cancelled:
        raise
    except subprocess.TimeoutExpired:
        return {"status": "timeout"}
    except checked_exec.OutputLimitError:
        return {"status": "output-limit"}
    except OSError:
        return {"status": "command-unavailable"}
    except (ValueError, TypeError, OverflowError, RecursionError):
        return {"status": "invalid-output"}


def registry_property(key, decode, run):
    return capture(("/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-k", key), decode, run)


def snapshot(run):
    scheduler = {}
    for key, field in SCHEDULER_PROPERTIES.items():

        def decode(raw):
            return gpu_telemetry_probe.analyze_scheduler(raw)[field]

        scheduler[key] = registry_property(key, decode, run)
    return {
        "accelerators": capture(checked_exec.ACCELERATOR_PLIST, gpu_telemetry_probe.analyze, run),
        "scheduler_properties": scheduler,
        "display_dmc_policy": registry_property("N97FBDMCPolicy", dmc_policy, run),
        "free_vram_bytes": {"status": "unavailable"},
    }


def collect(args, run=checked_exec.system):
    report = {
        "schema": "wex-gpe-diagnostic-v1",
        "captured_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "mode": args.mode,
        "scenario_declared": args.scenario,
        "arm_declared": args.arm,
        "brightness_percent_declared": args.brightness,
        "external_display_declared": args.external_display,
        "macos_build": capture(("/usr/bin/sw_vers", "-buildVersion"), build_version, run),
        "wex_pci_identity": registry_property("WEXEnhancedPhysicalPCI", pci_identity, run),
        "power_source_before": capture(checked_exec.POWER_SOURCE, power_source, run),
        "before": snapshot(run),
        "power": {"status": "quick-mode"},
        "limitations": [
            "Each IORegistry read is separate and is not an atomic hardware snapshot.",
            "Accelerator records are not associated with a verified physical PCI identity.",
            "A missing value is unavailable; GART counters do not measure free VRAM.",
            "Package watts use the Intel CPUs+GT+SA domain. Power samples and registry endpoints are separate.",
            "Median, mean and dispersion treat samples equally; the duration-weighted mean uses reported intervals.",
            "This report does not establish codec routing, RC6/DC residency, or sleep duration.",
            "The DMC policy record is a driver choice, not firmware or DC-state readback.",
        ],
    }
    if args.mode == "full":
        if args.power_log is None:
            energy = capture(checked_exec.INTEL_POWER_SAMPLE, analyze_power, run, timeout=85)
            report["power"] = {"source": "live-powermetrics", **energy}
        else:
            with open(args.power_log, "rb") as stream:
                energy = analyze_power(stream.read(POWER_LIMIT + 1))
            report["power"] = {"source": "separate-file-unpaired", "data": energy}
        report["after"] = snapshot(run)
        report["power_source_after"] = capture(checked_exec.POWER_SOURCE, power_source, run)
        before = report["power_source_before"].get("data")
        after = report["power_source_after"].get("data")
        report["power_source_endpoints"] = (
            "unavailable"
            if before is None or after is None
            else "same-at-endpoints"
            if before == after
            else "changed"
        )
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=("quick", "full"), default="quick")
    parser.add_argument("--scenario", choices=SCENARIOS)
    parser.add_argument("--arm", choices=("A1", "B1", "A2"))
    parser.add_argument("--brightness", type=int, choices=range(101), metavar="0–100")
    parser.add_argument("--external-display", choices=("connected", "disconnected"))
    parser.add_argument("--power-log", help="Full only. Analyze a separate historical log.")
    args = parser.parse_args()
    if args.power_log and args.mode != "full":
        parser.error("--power-log requires --mode full")
    if sys.platform != "darwin" or platform.machine() != "x86_64":
        parser.error("live collection requires Intel macOS")
    if os.geteuid() == 0:
        parser.error("run the diagnostic as the desktop user")
    if not hasattr(os, "waitid"):
        parser.error("use Python 3.13 or newer with POSIX waitid support")
    try:
        json.dump(collect(args), sys.stdout, indent=2, sort_keys=True, allow_nan=False)
        print()
    except checked_exec.Cancelled as exc:
        return 128 + exc.signum
    except (OSError, ValueError):
        parser.exit(2, "Unable to read power log or write diagnostic report.\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
