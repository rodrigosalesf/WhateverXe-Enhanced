#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Run one build command with an owned process group and a failing deadline."""
import argparse
import os
import signal
import subprocess
import sys

parser = argparse.ArgumentParser()
parser.add_argument("seconds", type=int)
parser.add_argument("command", nargs=argparse.REMAINDER)
args = parser.parse_args()
if not 1 <= args.seconds <= 3600 or not args.command:
    parser.error("a 1..3600 second deadline and a command are required")

process = subprocess.Popen(args.command, start_new_session=True)
try:
    result = process.wait(timeout=args.seconds)
except subprocess.TimeoutExpired:
    print(f"ERROR: build command exceeded {args.seconds}s; terminating its process group",
          file=sys.stderr, flush=True)
    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    process.wait()
    result = 124
except BaseException:
    if process.poll() is None:
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        process.wait()
    raise
raise SystemExit(result if result >= 0 else 128 - result)
