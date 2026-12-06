"""Opt-in GCC coverage of exact production fragments executed in host replays.

Only complete, text-matching production lines receive source locations.
Host scaffolding and simulated hardware never receive production line numbers.
The normal Clang sanitizer runs are unchanged.
"""
import json
import os
from pathlib import Path
import subprocess


def unique_line(text, fragment):
    """Reject absent or ambiguous fragment occurrences."""
    if not fragment or text.count(fragment) != 1:
        raise ValueError("Replay fragment must be unique in production and fixture")
    return text.count("\n", 0, text.index(fragment))


def fragment_locations(fragment, source, fixture, source_lines, fixture_lines):
    """Yield only complete lines that match both source and fixture."""
    original = unique_line(source, fragment)
    generated = unique_line(fixture, fragment)
    for offset, line in enumerate(fragment.splitlines()):
        stripped = line.strip()
        if not stripped:
            continue
        src, dst = original + offset, generated + offset
        if stripped != source_lines[src].strip():
            continue
        if stripped != fixture_lines[dst].strip():
            continue
        yield dst, src + 1


def matching_locations(fixture, source, fragments):
    """Reject conflicting locations and refuse an empty mapping."""
    locations = {}
    fixture_lines, source_lines = fixture.splitlines(), source.splitlines()
    for fragment in fragments:
        for dst, src in fragment_locations(fragment, source, fixture, source_lines, fixture_lines):
            if locations.setdefault(dst, src) != src:
                raise ValueError("Conflicting production source mapping")
    if not locations:
        raise ValueError("No exact production source lines mapped")
    return locations


def mapped_source(fixture, source, fragments, production_path, fixture_path):
    """Emit line directives, restoring the fixture path outside mapped code."""
    locations = matching_locations(fixture, source, fragments)
    fixture_lines = fixture.splitlines()
    output = []
    previous = None
    for i, line in enumerate(fixture_lines):
        current = (production_path, locations[i]) if i in locations else (fixture_path, i + 1)
        if previous is None or current != (previous[0], previous[1] + 1):
            output.append(f"#line {current[1]} {json.dumps(str(current[0]))}")
        output.append(line)
        previous = current
    return "\n".join(output) + "\n"


def qualified_gxx():
    """Use the system GCC installed by the Linux coverage job, not PATH."""
    path = Path("/usr/bin/g++-14")
    target = path.resolve(strict=True)
    for item in (path.parent, target, *target.parents):
        info = item.stat()
        if info.st_uid != 0 or info.st_mode & 0o022:
            raise ValueError("Untrusted GCC installation permissions")
    if not target.is_file() or not os.access(path, os.X_OK):
        raise ValueError("GCC is not executable")
    return str(path)


def record_fixture(root, name, fixture, source, fragments):
    """Execute instrumented host code with an absolute compiler and clean environment."""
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
    compiler = qualified_gxx()
    safe_env = {"PATH": "/usr/bin:/bin", "LC_ALL": "C"}
    subprocess.run([compiler, "-std=c++17", "-O0", "-g", "--coverage", "-pthread",
                    "-I" + str(root / "WhateverXe"), "-c", str(cpp), "-o", str(obj)],
                   cwd=root, env=safe_env, check=True)
    subprocess.run([compiler, "--coverage", "-pthread", str(obj), "-o", str(exe)],
                   cwd=root, env=safe_env, check=True)
    subprocess.run([str(exe)], cwd=root, env=safe_env, check=True)
