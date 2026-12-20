#!/usr/bin/env python3
"""Check the translated-ISA recognizer and bare-metal OpenCL consumer together."""

import argparse
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

from lift import recover

PHYSICAL = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PHYSICAL))
from nga236_toolchain import cases, compile_case, TARGETS


def execute(argv, cwd=None, env=None):
    return subprocess.run([str(value) for value in argv], cwd=cwd, env=env,
                          check=True, capture_output=True, text=True, timeout=40).stdout


def build_variant(output, translator):
    output.mkdir()
    text = (PHYSICAL / "nga23_batch.metal").read_text()
    original = "(i * 17u) ^ (seed * 73u) ^ 0x9123u"
    if text.count(original) != 1:
        raise ValueError("the reference workload changed")
    (output / "variant.metal").write_text(text.replace(original, "(i * 23u) ^ (seed * 79u) ^ 0x9217u"))
    execute(["xcrun", "metal", "-std=macos-metal2.3", "-mmacosx-version-min=13.0",
             "-c", "variant.metal", "-o", "batch.air"], cwd=output)
    execute(["xcrun", "metallib", "batch.air", "-o", "batch.metallib"], cwd=output)
    name, recipe, _ = next(cases())
    script = output / f"{name}.mtlp-json"
    script.write_text(json.dumps(recipe))
    sdk = execute(["xcrun", "-sdk", "macosx", "--show-sdk-version"]).strip()
    target = TARGETS[0]
    row, native = compile_case(output, script, target,
                               ["xcrun", "intelgpu-nt", "-arch", target, "-platform_version", "macos", "13.0", sdk],
                               [target])
    if not native or len(native[1]) != 3:
        raise ValueError(f"unexpected ICL fixture build output {row['result']}")
    isa = native[1][0].isa
    original_isa = output / "variant.gen11"
    translated = output / "variant.gen12"
    original_isa.write_bytes(isa)
    first = 8 if int.from_bytes(isa[:4], "little") & (1 << 29) else 16
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("NYX_") and key != "NY_FUSE"}
    env["NYX_OFFSETS"] = f"0,{first},{len(isa)}"
    (output / "translation.txt").write_text(execute(
        [translator, original_isa, translated], env=env,
    ))
    return translated


def check_rejection(disassembly):
    for text in (
        disassembly.replace("0x04025E00", "0x04025E01", 1),
        disassembly.replace("17:w", "23:w", 1),
        disassembly.replace("EOT,", "", 1),
    ):
        try:
            recover(text)
        except ValueError:
            continue
        raise ValueError("recognizer admitted a divergent instruction, SIMD lane or termination flag")


def campaign(args):
    output = args.output
    output.mkdir()
    original = args.translated / "compute-i0-w0-0.gen12"
    icb = args.translated / "compute-i1-w0-0.gen12"
    second = build_variant(output / "variant", args.translator)
    first_archive = output / "original.wexcl"
    second_archive = output / "variant.wexcl"

    for image, expected in ((original, (17, 73, 0x9123)), (second, (23, 79, 0x9217))):
        disassembly = execute([args.disassembler, image])
        if recover(disassembly) != expected:
            raise ValueError(f"unexpected semantic coefficients in {image.name}")
    check_rejection(execute([args.disassembler, original]))
    try:
        recover(execute([args.disassembler, icb]))
    except ValueError:
        pass
    else:
        raise ValueError("recognizer admitted unrelated ICB layout")

    def invoke(image, mode, archive):
        return execute([sys.executable, Path(__file__).with_name("lift.py"), args.disassembler,
                        image, args.backend, args.registry, mode, archive])

    phases = {
        "original-write": invoke(original, "write", first_archive),
        "variant-write": invoke(second, "write", second_archive),
    }
    before = tuple(hashlib.sha256(path.read_bytes()).hexdigest() for path in (first_archive, second_archive))
    phases.update({
        "original-read": invoke(original, "read", first_archive),
        "variant-read": invoke(second, "read", second_archive),
        "variant-miss": invoke(second, "miss", first_archive),
    })
    after = tuple(hashlib.sha256(path.read_bytes()).hexdigest() for path in (first_archive, second_archive))
    if before != after:
        raise ValueError("archive was modified by replay or miss")
    (output / "results.json").write_text(json.dumps({"archives": after, "phases": phases}, indent=2) + "\n")
    print("".join(phases.values()), end="")
    print("PASS rejected divergent layout, split SIMD coefficient, missing EOT and unrelated ICB layout")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("translator", "disassembler", "translated", "backend", "output"):
        parser.add_argument(name, type=lambda text: Path(text).resolve())
    parser.add_argument("registry")
    args = parser.parse_args()
    try:
        campaign(args)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"FAIL {error}\n")


if __name__ == "__main__":
    main()
