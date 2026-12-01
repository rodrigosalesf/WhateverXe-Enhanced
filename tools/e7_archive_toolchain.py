"""Bounded offline Apple Metal toolchain experiment; never loads a driver or archive."""
import argparse
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys

OPTIONS = {"-arch", "--arch", "-target", "--target", "-gpu-family", "--gpu-family"}
VALUE = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_.+,-]{0,127}\Z")


def safe_flags(text):
    tokens = shlex.split(text)
    if not 1 <= len(tokens) <= 128:
        raise ValueError("empty or excessive architecture flags")
    i = 0
    while i < len(tokens):
        key, eq, value = tokens[i].partition("=")
        if key not in OPTIONS:
            raise ValueError("unknown architecture option")
        if not eq:
            i += 1
            if i == len(tokens):
                raise ValueError("missing architecture value")
            value = tokens[i]
        if not VALUE.fullmatch(value):
            raise ValueError("invalid architecture value")
        i += 1
    return tokens


def self_test():
    assert safe_flags("-arch intelgpu_icl -arch=applegpu_g13g") == [
        "-arch", "intelgpu_icl", "-arch=applegpu_g13g"]
    for text in ("", "-arch", "-arch -o", "-o other", "-arch=../../foo",
                 "-arch '$(touch x)'", "-arch=good @response", "-arch a;rm",
                 "-arch good " * 65):
        try:
            safe_flags(text)
        except ValueError:
            continue
        raise AssertionError("unexpectedly admitted flags")
    print("PASS architecture argument parser positive and nine negative controls")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--family", choices=["mac2", "metal3"])
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    if not args.family or args.out is None or sys.platform != "darwin":
        parser.error("macOS, family and new output directory required")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    root = Path(__file__).resolve().parent
    report = {"family": args.family, "gpu_submission": False,
              "physical_46a3": False, "native_archive_qualified": False, "steps": []}

    def step(name, cmd, timeout=90):
        record = {"name": name}
        try:
            p = subprocess.run(cmd, capture_output=True, timeout=timeout, check=False)
            (out / (name + ".stdout")).write_bytes(p.stdout[:1048576])
            (out / (name + ".stderr")).write_bytes(p.stderr[:1048576])
            record.update(exit=p.returncode, truncated=len(p.stdout) > 1048576 or
                          len(p.stderr) > 1048576)
        except (OSError, subprocess.TimeoutExpired) as exc:
            record["error"] = type(exc).__name__
            p = None
        report["steps"].append(record)
        (out / "report.json").write_text(json.dumps(report, indent=2))
        return p if record.get("exit") == 0 and not record.get("truncated") else None

    def finish(status):
        report["status"] = status
        (out / "report.json").write_text(json.dumps(report, indent=2))
        print(status, flush=True)

    sdk = ["xcrun", "--sdk", "macosx"]
    step("toolchain-version", sdk + ["metal", "--version"])
    flags = step("native-arch-flags", sdk + ["metal-config", "--native-arch-flags",
                                             "--gpu-family=" + args.family])
    step("native-archs", sdk + ["metal-config", "--native-archs",
                               "--gpu-family=" + args.family])
    if flags is None:
        finish("toolchain-refused-architecture-query")
        return
    try:
        arch = safe_flags(flags.stdout.decode("ascii"))
    except (ValueError, UnicodeError):
        finish("architecture-flags-unqualified")
        return
    ir = out / "libE7Utility.ir.metallib"
    result = out / "libE7Utility.metallib"
    if step("compile-ir", sdk + ["metal", "-std=metal3.0", "-mmacosx-version-min=13.0",
                                 "-dynamiclib", str(root / "e7_link_utility.metal"),
                                 "-o", str(ir), "-install_name", "libE7Utility.metallib"]) is None:
        finish("ir-compiler-refused")
        return
    if step("translate-native", sdk + ["metal-tt", str(ir), "-o", str(result)] + arch,
            timeout=240) is None:
        finish("native-translator-refused")
        return
    if not result.is_file() or not 0 < result.stat().st_size <= 67108864:
        finish("invalid-translator-output")
        return
    slices = step("list-slices", sdk + ["metal-lipo", str(result), "-archs"])
    if slices is None:
        finish("slice-inventory-unavailable")
        return
    report["reported_slices"] = slices.stdout.decode("utf-8", "replace").split()[:256]
    finish("offline-slices-observed-not-device-qualified")


if __name__ == "__main__":
    main()
