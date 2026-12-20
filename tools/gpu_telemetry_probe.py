#!/usr/bin/env python3
"""Read-only accelerator-statistics diagnostic; no MMIO or power policy changes."""
import argparse
import json
import plist_safe
import struct
import subprocess
import sys

MAX_INPUT = 16 * 1024 * 1024
U64_MAX = (1 << 64) - 1
# TGLCSB::Error values; retained schema 1, codes appended in RC5–RC7.
CSB_ERRORS = (
    "none", "not-initialized", "invalid-pointer", "unavailable", "rejected",
    "conflicting-sample", "reentrant-drain", "reset-during-drain",
)
# Exact observed driver keys only. Unknown fields and registry identity are omitted.
FIELDS = {
    "Device Utilization %": "percent",
    "Device Utilization % at cur p-state": "percent",
    **{f"Device Unit {i} Utilization %": "percent" for i in range(6)},
    "textureCount": "counter",
    "context2DCount": "counter",
    "contextVideoCount": "counter",
    "agpTextureCreationBytes": "texture-bytes",
    "inUseSysMemoryBytes": "texture-bytes",
    "inUseVidMemoryBytes": "texture-bytes",
    "orphanedReusableSysMemoryBytes": "texture-bytes",
    "orphanedNonReusableSysMemoryBytes": "texture-bytes",
    "gartSizeBytes": "bytes",
    "gartUsedBytes": "bytes",
    "gartCacheBytes": "bytes",
    "gartFreeBytes": "bytes",
    "vramFreeBytes": "texture-bytes",
    "agpTextureCreationCount": "counter",
    "iosurfaceTextureCreationCount": "counter",
    "recoveryCount": "counter",
}


def classify(value, kind):
    if type(value) is not int or not 0 <= value <= U64_MAX:
        return {"status": "invalid-type-or-range"}
    if value == U64_MAX:
        return {"status": "suspect-all-ones"}
    if kind == "percent" and value > 100:
        return {"status": "invalid-percent-range", "value": value}
    if kind == "texture-bytes" and value >= 1 << 63:
        # Diagnostic only: possible signed accounting artifact, not a proven
        # underflow, and not a corrected unsigned value.
        return {"status": "suspect-high-bit", "value": value}
    return {"status": "observed-zero" if value == 0 else "observed", "value": value}


def summarize(stats):
    if not isinstance(stats, dict):
        return {"status": "unavailable"}
    fields = {key: classify(stats[key], kind) if key in stats else {"status": "missing"}
              for key, kind in FIELDS.items()}
    size, used = fields["gartSizeBytes"], fields["gartUsedBytes"]
    relation = "unavailable"
    if size["status"] in ("observed", "observed-zero") and used["status"] in ("observed", "observed-zero"):
        # Report a relationship, not physical memory corruption or VRAM capacity.
        relation = "used-exceeds-reported-size" if used["value"] > size["value"] else "within-reported-size"
    return {"status": "observed", "fields": fields, "gart_relationship": relation}


def analyze(raw):
    if len(raw) > MAX_INPUT:
        raise ValueError("snapshot too large")
    roots = plist_safe.loads(raw)
    if not isinstance(roots, list) or any(not isinstance(root, dict) for root in roots):
        raise ValueError("unexpected registry structure")
    # ioreg -r -d 1 yields the matching root objects. Do not recursively
    # associate unrelated child statistics or combine different accelerators.
    return {"schema": 1, "accelerator_count": len(roots),
            "accelerators": [summarize(root.get("PerformanceStatistics")) for root in roots],
            "limitations": ["Zero is an observed value, not proof of idle GPU or zero clock.",
                            "vramFreeBytes is an unverified driver counter; physical free VRAM is unavailable.",
                            "Missing counters or opaque units are not inferred.",
                            "Snapshots cannot establish counter semantics, GPU execution or energy savings.",
                            "No raw device names, identifiers, or unrelated registry properties are exported."]}


def decode_csb(raw):
    """Read the exact six-engine, ten-u64 schema; never export pointers."""
    if not isinstance(raw, bytes) or len(raw) != 6 * 10 * 8:
        return {"status": "unsupported-layout"}
    engines = []
    for index in range(6):
        _, head, error, consumed, retries, fallback, resets, _, schema, ready = struct.unpack_from(
            "<10Q", raw, index * 80)
        # Unconstructed engines can report zero counters and reset head.
        if schema != 1 or head >= 12 or error >= len(CSB_ERRORS) or ready not in (0, 1):
            return {"status": "unsupported-or-inconsistent-layout"}
        engines.append({"engine_index": index, "head": head, "error": error,
                        "error_name": CSB_ERRORS[error],
                        "consumed": consumed, "retries": retries, "mmio_fallback": fallback,
                        "resets": resets, "hardware_ready": bool(ready)})
    return {"status": "observed-nonatomic", "engines": engines}


def decode_power(raw, expected_schema=285):
    """Decode TGL 285 or Display13 N97 1285, bound to its property."""
    if not isinstance(raw, bytes) or len(raw) != 16 * 8:
        return {"status": "unsupported-layout"}
    q = struct.unpack("<16Q", raw)
    if expected_schema not in (285, 1285) or q[0] != expected_schema or q[1] not in (0, 1):
        return {"status": "unsupported-layout"}
    result = {"status": "unavailable", "sample_index": q[11],
              "source_schema": q[0], "rps_calls": q[12], "rps_answers": q[13]}
    if not q[1] or q[11] >= 512:
        return result
    if any(value >= 2**32 - 1 for value in q[3:7]):
        result["status"] = "invalid-register-word"
        return result
    result.update(status="observed", time_ns=q[2], rc6_ticks=q[4],
                  actual_mhz=round(((q[3] >> 11) & 511) * 50 / 3, 3),
                  native_activity_raw=q[5], native_frequency_raw=q[6],
                  requested_raw=q[7], boost_raw=q[8], guc_flag=q[9])
    # Schema 285 carries the last answered cap; 1285 carries a current mirror.
    # Neither is an atomic pair with the response/counters. Never infer idle.
    result["actual_frequency_status"] = "observed" if result["actual_mhz"] else "observed-zero"
    result["rps_cap_source"] = "last-host-answer" if q[0] == 285 else "current-mirror"
    cap = q[15]
    lo, hi = (cap >> 16) & 255, cap & 255
    valid_cap = 0 < cap < 2**32 - 1 and 0 < lo <= hi <= 85
    result["rps_cap_status"] = "observed-nonatomic" if valid_cap else (
        "unavailable" if cap == 0 else "invalid-cap")
    if valid_cap:
        result.update(rps_rpn_mhz=lo * 50, rps_rp0_mhz=hi * 50)
    # All host answers use f*3 at bit 23, with f in [1,85].
    # A non-atomic counter mismatch is uncertainty, not a hardware failure.
    encoded = q[14]
    opcode = encoded >> 23
    result["rps_answer_status"] = "unavailable"
    if q[13] > q[12]:
        result["rps_answer_status"] = "inconsistent-counters"
    elif q[13]:
        if not (0 < encoded < 2**32 and encoded & ((1 << 23) - 1) == 0
                and 0 < opcode <= 255 and opcode % 3 == 0):
            result["rps_answer_status"] = "invalid-encoding"
        else:
            result["host_rps_answer_mhz"] = opcode * 50 // 3
            result["rps_answer_status"] = (
                "outside-observed-cap-nonatomic" if valid_cap and not lo * 3 <= opcode <= hi * 3
                else "observed-nonatomic")
    return result


def decode_recovery(raw):
    """Decode completed native recovery records only; no pointers exported."""
    if not isinstance(raw, bytes) or len(raw) != (2 + 16 * 16) * 8:
        return {"status": "unsupported-layout"}
    calls, returns = struct.unpack_from("<2Q", raw)
    records = []
    for slot in range(16):
        q = struct.unpack_from("<16Q", raw, 16 + slot * 128)
        if not q[15]:
            continue
        if q[15] != 1 or q[0] != 123 or q[1] != slot + 1 or q[3] < q[2]:
            return {"status": "unsupported-or-inconsistent-layout"}
        if q[11] not in (0, 1) or q[12] not in (0, 1, 2):
            return {"status": "unsupported-or-inconsistent-layout"}
        records.append({"sequence": q[1], "reset_ok": bool(q[11]),
                        "stamp_status": ("not-run", "complete", "timed-out")[q[12]],
                        "failures_before": q[9], "failures_after": q[10]})
    return {"status": "observed-nonatomic", "calls": calls, "returns": returns,
            "retained_records": records, "record_capacity": 16}


def decode_csb_catchup(raw):
    if not isinstance(raw, bytes) or len(raw) != 32:
        return {"status": "unsupported-layout"}
    schema, attached, batches, events = struct.unpack("<4Q", raw)
    if schema != 1 or attached not in (0, 1):
        return {"status": "unsupported-layout"}
    return {"status": "observed-nonatomic", "attached": bool(attached),
            "batches": batches, "events": events}


def analyze_scheduler(raw):
    if len(raw) > MAX_INPUT:
        raise ValueError("snapshot too large")
    roots = plist_safe.loads(raw)
    if not isinstance(roots, list) or any(not isinstance(root, dict) for root in roots):
        raise ValueError("unexpected registry structure")
    # Traverse explicitly supplied snapshot; retain observations separately.
    # No registry IDs, names, pointers or raw event payloads are exported.
    found = {"csb": [], "csb_catchup": [], "power": [], "recovery": [], "noccs_configured": []}
    stack = list(roots)
    seen = 0
    while stack:
        node = stack.pop()
        seen += 1
        if seen > 100000 or not isinstance(node, dict):
            raise ValueError("invalid registry tree")
        if "TGLCSB12Live" in node:
            found["csb"].append(decode_csb(node["TGLCSB12Live"]))
        if "WEXADLPRCSCatchup" in node:
            found["csb_catchup"].append(decode_csb_catchup(node["WEXADLPRCSCatchup"]))
        if "TGLPowerSample" in node:
            found["power"].append(decode_power(node["TGLPowerSample"]))
        if "N97GTPowerSample" in node:
            found["power"].append(decode_power(node["N97GTPowerSample"], 1285))
        if "TGLRecoveryLive" in node:
            found["recovery"].append(decode_recovery(node["TGLRecoveryLive"]))
        if type(node.get("WEXEnhancedNoCCSConfigured")) is bool:
            found["noccs_configured"].append(node["WEXEnhancedNoCCSConfigured"])
        children = node.get("IORegistryEntryChildren", [])
        if not isinstance(children, list):
            raise ValueError("invalid children")
        stack.extend(children)
    return {"schema": 1, **found, "limitations": [
        "CSB and power data are not an atomic snapshot.",
        "Engine indexes identify donor records, not independently verified hardware engine types.",
        "A requested frequency is not the measured frequency; zero is not proof of idle.",
        "NoCCS configuration readback is not proof of compute engine routing.",
        "RC6 residency requires a verified same-epoch interval; no percentage inferred.",
        "No new MMIO access, power policy or recovery operation is performed."]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--snapshot", help="offline accelerator ioreg XML or binary plist")
    mode.add_argument("--scheduler-snapshot", help="offline full ioreg plist; exact CSB/power schemas")
    mode.add_argument("--scheduler-live", action="store_true", help="read live scheduler registry counters")
    args = parser.parse_args()
    try:
        if args.snapshot or args.scheduler_snapshot:
            with open(args.snapshot or args.scheduler_snapshot, "rb") as f:
                raw = f.read(MAX_INPUT + 1)
        else:
            if sys.platform != "darwin":
                parser.error("live collection requires macOS; use --snapshot on CI")
            # Read-only IORegistry query; no privileged operations.
            location = "IORegistryEntry" if args.scheduler_live else "IOAccelerator"
            p = subprocess.run(["/usr/sbin/ioreg", "-a", "-r", "-d", "1", "-c", location],
                               stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                               timeout=15, check=False)
            if p.returncode:
                raise ValueError("registry unavailable")
            raw = p.stdout
        report = analyze_scheduler(raw) if args.scheduler_snapshot or args.scheduler_live else analyze(raw)
    except (OSError, ValueError, TypeError, OverflowError, RecursionError,
            subprocess.TimeoutExpired):
        parser.exit(2, "Invalid or unavailable accelerator snapshot.\n")
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
