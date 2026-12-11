#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Reconstruct the independent SOFTWARE reference for the shipped VP9 fixture.

This is an offline qualification helper, never a product decoding fallback.
FFmpeg is an external prerequisite and is not bundled or linked.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("output_directory", type=Path)
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
fixtures = root / "Tests/Fixtures"
metadata = json.loads((fixtures / "vp9-key-p0.json").read_text())
packet = (fixtures / "vp9-key-p0.vp9").read_bytes()
if hashlib.sha256(packet).hexdigest() != metadata["raw_sha256"]:
    raise SystemExit("Fixture identity mismatch")
decoder = shutil.which("ffmpeg")
if not decoder:
    raise SystemExit("Independent FFmpeg software decoder is required; no reference was generated")
output = args.output_directory.resolve()
output.mkdir(parents=True, exist_ok=False)
width, height = metadata["dimensions"]
ivf = output / "vp9-key-p0.ivf"
ivf.write_bytes(struct.pack("<4sHH4sHHIIII", b"DKIF", 0, 32, b"VP90", width, height, 30, 1, 1, 0)
                + struct.pack("<IQ", len(packet), 0) + packet)
reference = output / "vp9-key-p0-reference.nv12"
command = [decoder, "-v", "error", "-n", "-c:v", "vp9", "-i", str(ivf),
           "-frames:v", "1", "-pix_fmt", "nv12", "-f", "rawvideo", str(reference)]
subprocess.run(command, check=True, timeout=60)
raw = reference.read_bytes()
expected = metadata["independent_software_reference"]
digest = hashlib.sha256(raw).hexdigest()
if len(raw) != expected["bytes"] or digest != expected["sha256"]:
    raise SystemExit("Independent decoder output differs from the recorded reference; inspect the decoder/version before qualification")
report = {"reference": reference.name, "bytes": len(raw), "sha256": digest,
          "crc32c": expected["crc32c"], "backend": "FFmpeg native VP9 software reference",
          "hardware_output": False, "product_fallback": False,
          "ffmpeg_version": subprocess.check_output([decoder, "-version"], text=True).splitlines()[0],
          "command": command}
(output / "reference.json").write_text(json.dumps(report, indent=2) + "\n")
print(json.dumps(report))
