"""Opt-in GCC coverage of exact production fragments executed in host replays.

Only complete, text-matching production lines receive source locations.
Host scaffolding and simulated hardware never receive production line numbers.
The normal Clang sanitizer runs are unchanged.
"""
import json
import os
from pathlib import Path
import subprocess


def mapped_source(fixture, source, fragments, production_path, fixture_path):
    locations = {}
    fixture_lines = fixture.splitlines()
    source_lines = source.splitlines()
    for fragment in fragments:
        if not fragment or source.count(fragment) != 1 or fixture.count(fragment) != 1:
            raise ValueError("Replay fragment must be unique in production and fixture")
        original = source[:source.index(fragment)].count("\n")
        generated = fixture[:fixture.index(fragment)].count("\n")
        for offset, line in enumerate(fragment.splitlines()):
            if not line.strip():
                continue
            src, dst = original + offset, generated + offset
            # Do not attribute a partial source line or an altered stub line.
            if line.strip() != source_lines[src].strip() or line.strip() != fixture_lines[dst].strip():
                continue
            if dst in locations and locations[dst] != src + 1:
                raise ValueError("Conflicting production source mapping")
            locations[dst] = src + 1
    if not locations:
        raise ValueError("No exact production source lines mapped")
    output = []
    previous = None
    for i, line in enumerate(fixture_lines):
        current = (production_path, locations[i]) if i in locations else (fixture_path, i + 1)
        if previous is None or current != (previous[0], previous[1] + 1):
            output.append(f"#line {current[1]} {json.dumps(str(current[0]))}")
        output.append(line)
        previous = current
    return "\n".join(output) + "\n"


def record_fixture(root, name, fixture, source, fragments):
    destination = os.environ.get("WEX_COVERAGE_DIR")
    if not destination:
        return
    root = Path(root).resolve()
    out = Path(destination).resolve()
    out.mkdir(parents=True, exist_ok=True)
    cpp = out / f"replay-{name}.cpp"
    obj = out / f"replay-{name}.o"
    exe = out / f"replay-{name}"
    cpp.write_text(mapped_source(fixture, source, fragments,
                                root / "WhateverXe/kern_xe.cpp", cpp), encoding="utf-8")
    subprocess.run(["g++", "-std=c++17", "-O0", "-g", "--coverage", "-pthread",
                    "-I" + str(root / "WhateverXe"), "-c", str(cpp), "-o", str(obj)],
                   cwd=root, check=True)
    subprocess.run(["g++", "--coverage", "-pthread", str(obj), "-o", str(exe)],
                   cwd=root, check=True)
    subprocess.run([str(exe)], cwd=root, check=True)
