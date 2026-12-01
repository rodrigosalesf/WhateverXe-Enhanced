#!/usr/bin/env python3
"""Run the authored no-submission macOS probes one at a time; never install or enable Metal3."""
import argparse
import json
import platform
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
CASES = [
    ("metal", "--compile-msl2"), ("metal", "--compile-msl3"),
    ("metal", "--compile-render-msl2"), ("metal", "--compile-render-msl3"),
    ("metal", "--compile-argument-msl2"), ("metal", "--compile-binding-msl3"),
    *(("metal", "--compile-compute", mode) for mode in ("matrix", "threadgroup", "simd", "atomic")),
    *(("resource", mode) for mode in ("architecture", "heap", "icb", "render-icb", "archive",
                                      "dynamic-library", "dynamic-library-msl3")),
    ("resource", "offline-library", "msl2.metallib"),
    ("resource", "offline-library", "msl3.metallib"),
    ("resource", "offline-dynamic-library", "libE7Utility.metallib"),
]

def command(case, registry):
    kind, *args = case
    exe = ROOT / ("e7_metal3_probe" if kind == "metal" else "e7_resource_probe")
    if args[-1].endswith(".metallib"):
        args[-1] = str(ROOT / args[-1])
    return [str(exe), "--registry-id", registry, *args]

def self_test():
    assert len(CASES) == 20
    assert len({tuple(c) for c in CASES}) == len(CASES)
    for case in CASES:
        cmd = command(case, "123")
        assert cmd[1:3] == ["--registry-id", "123"]
        assert not any("execute" in a or "scheduler-qualified" in a for a in cmd)
    print("host-only no-submission command matrix PASS")

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--registry-id")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if platform.system() != "Darwin":
        parser.error("macOS only")
    if args.registry_id is None:
        subprocess.run([str(ROOT / "e7_metal3_probe"), "--inventory"], check=True, timeout=30)
        print("Run again with --registry-id DECIMAL for the exact Intel GPU.")
        return
    registry = args.registry_id
    if not registry.isascii() or not registry.isdecimal() or not 0 < int(registry) < 2**64:
        parser.error("invalid registry ID")
    out = Path(tempfile.mkdtemp(prefix="wex-e7-mac-", dir=Path.cwd()))
    manifest = []
    for i, case in enumerate(CASES):
        cmd = command(case, registry)
        record = {"case": list(case), "gpu_submission_requested": False}
        try:
            p = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=30)
            record["exit"] = p.returncode
            (out / f"{i:02d}.stdout").write_text(p.stdout)
            (out / f"{i:02d}.stderr").write_text(p.stderr)
        except (subprocess.TimeoutExpired, OSError) as exc:
            record["error"] = type(exc).__name__
        manifest.append(record)
        (out / "manifest.json").write_text(json.dumps(manifest, indent=2))
        print(case, record.get("exit", record.get("error")), flush=True)
        if "error" in record or record.get("exit", 0) < 0:
            print("Stopped on timeout, process crash or unavailable executable.")
            break
    print("Receipts:", out, "\nExit status alone is not functional GPU qualification.")

if __name__ == "__main__":
    main()
