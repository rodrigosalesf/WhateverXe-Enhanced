#!/usr/bin/env python3
"""Translate real ICL compute slices to raw Gen12LP ISA without loading them."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import nga233_patchtokens as ctni
from nga236_toolchain import read_bounded

ICL = "intelgpu_icl_1x8x8r7"
CASES = ("compute-i0-w0", "compute-i0-w1", "compute-i1-w0", "compute-i1-w1")


def commands(executable, *args, offsets=None):
    env = {key: value for key, value in os.environ.items()
           if not key.startswith("NYX_") and key != "NY_FUSE"}
    if offsets is not None:
        env["NYX_OFFSETS"] = ",".join(map(str, offsets))
    return subprocess.run([str(executable), *map(str, args)], text=True,
                          capture_output=True, env=env, timeout=30)


def translated_case(translator, disassembler, shader, output, offsets):
    result = commands(translator, shader, output, offsets=offsets)
    if result.returncode:
        raise ValueError(result.stderr.strip())
    isa = read_bounded(output)
    if not isa:
        raise ValueError("translator emitted an empty program")
    mapping = [tuple(int(word, 16) for word in pair) for pair in
               re.findall(r"^\s*(0x[\da-f]+) -> (0x[\da-f]+)$", result.stdout, re.M)]
    if [source for source, _ in mapping] != offsets or mapping[-1][1] != len(isa):
        raise ValueError("translator failed to retain the requested relocation map")
    if any(target % 8 for _, target in mapping) or any(
        left[1] >= right[1] for left, right in zip(mapping, mapping[1:])
    ):
        raise ValueError("relocation targets are misaligned or out of order")
    decoded = commands(disassembler, output)
    if decoded.returncode or not decoded.stdout:
        raise ValueError(decoded.stderr.strip() or "Gen12LP disassembly failed")
    output.with_name(output.name + ".asm").write_text(decoded.stdout)
    return {"output": ctni.measure(isa), "offsets": mapping}


def qualify(artifacts, translator, disassembler, out):
    out.mkdir()
    results = []
    for case in CASES:
        path = artifacts / f"{case}.{ICL}.metallib"
        advertised = subprocess.run(["xcrun", "metal-lipo", str(path), "-archs"],
                                    text=True, capture_output=True, check=True, timeout=30)
        if advertised.stdout.split() != [ICL]:
            raise ValueError(f"wrong architecture in {path.name}")
        archive = read_bounded(path)
        _, kernels = ctni.metal(archive)
        for index, kernel in enumerate(kernels):
            sequence = out / f"{case}-{index}"
            source = sequence.with_suffix(".gen11")
            source.write_bytes(kernel.isa)
            second = 8 if int.from_bytes(kernel.isa[:4], "little") & (1 << 29) else 16
            offsets = [0, second, len(kernel.isa)]
            first = translated_case(translator, disassembler, source,
                                    sequence.with_suffix(".gen12"), offsets)
            repeat = translated_case(translator, disassembler, source,
                                     sequence.with_suffix(".repeat"), offsets)
            if first != repeat:
                raise ValueError("repeated translation changed output or relocation")
            results.append(dict(case=case, kernel=kernel.name, icb="-i1-" in case,
                                input=ctni.measure(kernel.isa), **first))
    first = out / "compute-i0-w0-0.gen11"
    refused = out / "interior-offset.gen12"
    reject = commands(translator, first, refused, offsets=[1])
    if reject.returncode == 0 or refused.exists() or "instruction boundary" not in reject.stderr:
        raise ValueError("translator accepted a relocation into an instruction")
    report = {"execution": "offline ISA only", "slices": results, "rejected_offset": 1}
    (out / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"PASS kernels={len(results)} ICB={sum(row['icb'] for row in results)} "
          "Gen12LP-decode=all deterministic=all rejected-interior-offset=1")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("artifacts", "translator", "disassembler", "output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    qualify(args.artifacts.resolve(), args.translator.resolve(),
            args.disassembler.resolve(), args.output.resolve())


if __name__ == "__main__":
    main()
