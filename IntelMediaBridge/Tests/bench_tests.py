#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Exercise the real CLI: absent hardware must fail; corruption must be detected.
The generated raw buffers test the comparator, never decoder/GPU functionality.
"""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

binary = str(Path(sys.argv[1]).resolve())


def invoke(*args, expected):
    result = subprocess.run([binary, *map(str, args)], capture_output=True, text=True, timeout=20)
    assert result.returncode == expected, (args, result.returncode, result.stdout, result.stderr)
    return [json.loads(line) for line in result.stdout.splitlines()]


report = invoke("capabilities", expected=0)[-1]
assert report["hardware_codec_mask"] == 0 and report["device_observed"] is False
for codec in ("vp9", "av1"):
    for depth in (8, 10):
        report = invoke("require-hardware", codec, depth, 3840, 2160, expected=3)[-1]
        assert report["status"] in ("backend_unavailable", "backend_partial")
        assert report["decoded_frames"] == 0 and report["software_fallback"] is False

with tempfile.TemporaryDirectory(prefix="imb-bench-") as directory:
    root = Path(directory)
    reference, candidate = root / "reference.raw", root / "candidate.raw"
    # Two distinct frames make a swapped order detectable, even with same sizes.
    reference.write_bytes(bytes(range(12)) + bytes(range(24, 36)))
    candidate.write_bytes(reference.read_bytes())
    report = invoke("compare", "nv12", 4, 2, reference, candidate, expected=0)[-1]
    assert report["frames"] == 2 and report["hardware_execution_proven"] is False
    candidate.write_bytes(bytes(range(24, 36)) + bytes(range(12)))
    assert invoke("compare", "nv12", 4, 2, reference, candidate, expected=4)[-1]["mismatches"] == 2
    candidate.write_bytes(reference.read_bytes()[:-1])
    assert invoke("compare", "nv12", 4, 2, reference, candidate, expected=2)[-1]["status"] == "raw_size_or_frame_count_mismatch"
    reference.write_bytes(b"\x40\x00" * 12)
    candidate.write_bytes(reference.read_bytes())
    invoke("compare", "p010", 4, 2, reference, candidate, expected=0)
    candidate.write_bytes(b"\x41\x00" + candidate.read_bytes()[2:])
    assert invoke("compare", "p010", 4, 2, reference, candidate, expected=2)[-1]["status"] == "invalid_p010_low_bits"
    reference.write_bytes(b"")
    candidate.write_bytes(b"")
    assert invoke("compare", "nv12", 4, 2, reference, candidate, expected=2)[-1]["status"] == "no_output_frames"
    ivf = root / "malformed.ivf"
    header = struct.pack("<4sHH4sHHIIII", b"DKIF", 0, 32, b"VP90", 1920, 1080, 60, 1, 1, 0)
    ivf.write_bytes(header + struct.pack("<IQ", 32 * 1024 * 1024 + 1, 0))
    assert invoke("inspect", ivf, expected=2)[-1]["status"] == "packet_size_limit"
    ivf.write_bytes(header + struct.pack("<IQ", 8, 0) + b"\x00")
    assert invoke("inspect", ivf, expected=2)[-1]["status"] == "truncated_ivf_packet"
print("CLI controls passed: no backend, no CPU fallback, mismatched frames/order, invalid P010, truncated IVF.")
