#!/usr/bin/env python3
"""Recover a closed unsigned fill operation from the known translated SIMD32 layout."""

import argparse
import re
import stat
import subprocess
from pathlib import Path

LAYOUT = Path(__file__).with_name("fill-batch.layout")
IMMEDIATE = re.compile(r"(0x[0-9a-fA-F]{1,8}|[0-9]{1,10}):(w|uw)")


def instruction(line):
    stripped = line.split("//", 1)[0].strip()
    body, suffix, modifiers = stripped.partition("{")
    if suffix and not re.fullmatch(r"[^{}]+}", modifiers):
        raise ValueError("unsupported instruction modifiers")
    if "}" in body:
        raise ValueError("unsupported instruction modifiers")
    fields = tuple(field.strip() for field in modifiers[:-1].split(",")) if suffix else ()
    return " ".join(body.split()), fields


def recover(disassembly):
    instructions = [item for line in disassembly.splitlines() if (item := instruction(line))[0]]
    if not instructions or not re.fullmatch(r"L[0-9]+:", instructions[-1][0]) or instructions[-1][1]:
        raise ValueError("unsupported terminal label")
    expected = [instruction(line) for line in LAYOUT.read_text().splitlines()]
    instructions.pop()
    if len(instructions) != len(expected):
        raise ValueError("unsupported instruction count")
    coefficients = {}
    for (line, modifiers), (template, required) in zip(instructions, expected):
        if modifiers != required:
            raise ValueError("unsupported instruction modifiers")
        prefix, placeholder, parameter = template.partition(" @")
        if not placeholder:
            if line != template:
                raise ValueError("unsupported instruction layout")
            continue
        if not line.startswith(prefix + " "):
            raise ValueError("unsupported dataflow")
        literal = IMMEDIATE.fullmatch(line[len(prefix) + 1:])
        signed = parameter in ("index", "seed")
        if not literal or literal[2] != ("w" if signed else "uw"):
            raise ValueError("unsupported immediate type")
        value = int(literal[1], 16 if literal[1].startswith("0x") else 10)
        if value > (32767 if signed else 65535):
            raise ValueError("unsupported immediate range")
        if coefficients.setdefault(parameter, value) != value:
            raise ValueError("SIMD halves disagree")
    return tuple(coefficients[name] for name in ("index", "seed", "mask"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disassembler", type=Path)
    parser.add_argument("isa", type=Path)
    parser.add_argument("backend", type=Path)
    parser.add_argument("registry")
    parser.add_argument("mode", choices=("write", "read", "miss"))
    parser.add_argument("archive", type=Path)
    arguments = parser.parse_args()
    try:
        isa = arguments.isa.resolve()
        info = isa.stat()
        # The recognized 25-instruction layout cannot occupy more than 1 KiB.
        if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= 1024:
            raise ValueError("expected a bounded raw ISA file")
        decoded = subprocess.run(
            [str(arguments.disassembler.resolve()), str(isa)],
            capture_output=True, text=True, timeout=15, check=True,
        )
        if decoded.stderr.strip():
            raise ValueError("IGA reported disassembly diagnostics")
        coefficients = recover(decoded.stdout)
        print(f"lifted fill coefficients={coefficients} mode={arguments.mode}", flush=True)
        subprocess.run([
            str(arguments.backend.resolve()), arguments.registry, arguments.mode, str(arguments.archive.resolve()),
            *map(str, coefficients),
        ], check=True, timeout=30)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"FAIL {error}\n")


if __name__ == "__main__":
    main()
