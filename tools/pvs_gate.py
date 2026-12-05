#!/usr/bin/env python3
"""Compare the complete PVS report and source annotations to reviewed evidence."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys

REPORT = re.compile(r"(.+?):(\d+):\d+: (error|warning|note): (V\d+) (.+)")
# Exact informational footer emitted by plog-converter; never skip other Help lines.
VENDOR_HELP = ("pvs-studio.com/en/docs/warnings/:1:1: error: Help: "
               "The documentation for all analyzer warnings is available here: "
               "https://pvs-studio.com/en/docs/warnings/.")
MARK = re.compile(r"//\s*-[Vv](\d+)\b")
NONLOCAL_MARK = re.compile(r"//\s*-[Vv]\s*:|^\s*#\s*pragma\s+pvs\s*\(\s*disable\b", re.IGNORECASE)
EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".hh", ".hxx", ".inl", ".inc", ".mm"}


def context(lines, number):
    if not 1 <= number <= len(lines):
        raise ValueError("diagnostic line outside source")
    return "\n".join(MARK.sub("", line).strip()
                     for line in lines[max(0, number - 2):number + 1])


def source_path(root, name):
    path = (root / name).resolve()
    path.relative_to(root)
    if not path.is_file():
        raise ValueError(f"missing diagnostic source: {name}")
    return path


def collect_findings(root, report):
    findings = Counter()
    for raw in report.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line == VENDOR_HELP:
            continue
        match = REPORT.fullmatch(line)
        if not match:
            raise ValueError(f"unrecognized report line: {raw}")
        name, number, severity, rule, message = match.groups()
        path = source_path(root, name)
        lines = path.read_text(encoding="utf-8").splitlines()
        entry = (path.relative_to(root).as_posix(), severity, rule,
                 message, context(lines, int(number)))
        findings[entry] += 1
    return findings


def collect_source_marks(root, path):
    relative = path.relative_to(root).as_posix()
    lines = path.read_text(encoding="utf-8").splitlines()
    for number, line in enumerate(lines, 1):
        if NONLOCAL_MARK.search(line):
            raise ValueError(f"nonlocal PVS suppression: {relative}:{number}")
        for match in MARK.finditer(line):
            yield relative, "V" + match.group(1), context(lines, number)


def collect_marks(root):
    marks = Counter()
    for directory in ("WhateverXe", "tests"):
        folder = root / directory
        if not folder.is_dir():
            raise ValueError(f"missing audited directory: {directory}")
        for path in sorted(folder.rglob("*")):
            if path.suffix in EXTENSIONS and path.is_file():
                marks.update(collect_source_marks(root, source_path(root, path)))
    return marks


def collect(root, report):
    root = root.resolve()
    return {"findings": collect_findings(root, report), "marks": collect_marks(root)}


def unique_baseline_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate baseline key: {key}")
        result[key] = value
    return result


def read_baseline(path):
    raw = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_baseline_object)
    if not isinstance(raw, dict) or set(raw) != {"findings", "marks"}:
        raise ValueError("invalid baseline keys")
    result = {}
    for key, width in (("findings", 5), ("marks", 3)):
        entries = raw[key]
        if not isinstance(entries, list) or any(
                not isinstance(item, list) or len(item) != width or
                not all(isinstance(value, str) and value for value in item)
                for item in entries):
            raise ValueError(f"invalid baseline entries: {key}")
        result[key] = Counter(map(tuple, entries))
    return result


def check(root, report, baseline):
    current = collect(root, report)
    expected = read_baseline(baseline)
    failed = False
    for key in ("findings", "marks"):
        print(f"PVS {key}: actual={sum(current[key].values())}, "
              f"reviewed={sum(expected[key].values())}")
        for label, delta in (("new", current[key] - expected[key]),
                             ("stale", expected[key] - current[key])):
            for entry, count in sorted(delta.items()):
                print(f"{key} {label} x{count}: {entry!r}")
                failed = True
    return int(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--all", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, required=True)
    args = parser.parse_args()
    try:
        return check(args.root, args.all, args.baseline)
    except (OSError, ValueError) as error:
        print(f"PVS gate failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
