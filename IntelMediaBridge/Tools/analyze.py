#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Run Clang's path-sensitive analyzer against actual compile commands."""
import argparse
import json
from pathlib import Path
import shlex
import shutil
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("build", type=Path)
args = parser.parse_args()
compiler = shutil.which("clang++")
if not compiler:
    raise SystemExit("clang++ is required; static analysis was NOT executed")
build = args.build.resolve()
output = build / "analysis"
output.mkdir(exist_ok=True)
commands = json.loads((build / "compile_commands.json").read_text())
records = []
for entry in commands:
    source = Path(entry["file"])
    if "Tests" in source.parts:
        continue
    original = entry.get("arguments") or shlex.split(entry["command"])
    flags = []
    skip = False
    for flag in original[1:]:
        if skip:
            skip = False
            continue
        if flag in ("-o", "-MF", "-MT", "-MQ"):
            skip = True
        elif flag in ("-c", "-MD", "-MMD") or flag.startswith("-fsanitize="):
            continue
        else:
            flags.append(flag)
    report = output / (source.stem + ".plist")
    command = [compiler, "--analyze", "-Xanalyzer", "-analyzer-werror", *flags, "-o", str(report)]
    result = subprocess.run(command, cwd=entry["directory"], capture_output=True, text=True)
    (output / (source.stem + ".log")).write_text(result.stdout + result.stderr)
    records.append({"file": str(source), "returncode": result.returncode})
    print(source.name, "passed" if result.returncode == 0 else "FAILED")
    if result.returncode:
        print(result.stdout + result.stderr, end="")
(output / "results.json").write_text(json.dumps(records, indent=2) + "\n")
if not records or any(record["returncode"] for record in records):
    raise SystemExit(1)
