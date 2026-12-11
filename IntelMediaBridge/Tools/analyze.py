#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Run Clang's path-sensitive analyzer against actual compile commands."""
import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import signal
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
    command = [compiler, "--analyze", "-Xanalyzer", "-analyzer-werror",
               "-Xanalyzer", "-analyzer-display-progress", *flags, "-o", str(report)]
    print(source.name, "analysis started (300s deadline)", flush=True)
    process = subprocess.Popen(command, cwd=entry["directory"], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, text=True, start_new_session=True)
    timed_out = False
    try:
        stdout, stderr = process.communicate(timeout=300)
    except subprocess.TimeoutExpired:
        timed_out = True
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        stdout, stderr = process.communicate()
        stderr += "\nERROR: analysis exceeded 300s; result is NOT qualified\n"
    except BaseException:
        if process.poll() is None:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            process.communicate()
        raise
    result = subprocess.CompletedProcess(command, 124 if timed_out else process.returncode,
                                         stdout, stderr)
    (output / (source.stem + ".log")).write_text(result.stdout + result.stderr)
    records.append({"file": str(source), "returncode": result.returncode,
                    "timed_out": timed_out, "deadline_seconds": 300})
    print(source.name, "passed" if result.returncode == 0 else "FAILED")
    if result.returncode:
        print(result.stdout + result.stderr, end="")
(output / "results.json").write_text(json.dumps(records, indent=2) + "\n")
if not records or any(record["returncode"] for record in records):
    raise SystemExit(1)
