#!/usr/bin/env python3
"""Host-only evidence and pattern regression tests."""
import json
from pathlib import Path
import plistlib
import struct
import sys
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import e6_display_probe as probe


def edid(code):
    data = bytearray(128)
    data[:8] = b"\x00\xff\xff\xff\xff\xff\xff\x00"
    data[8:12] = bytes.fromhex("04431234")
    data[12:16] = b"SECR"
    data[18:20] = b"\x01\x04"
    data[20] = 0x85 | (code << 4)
    data[127] = (-sum(data[:127])) % 256
    return bytes(data)


class DisplayTests(unittest.TestCase):
    def test_depth_and_unknown_frc(self):
        for code, bpc in [(0, None), (1, 6), (2, 8), (3, 10), (7, None)]:
            result = probe.panel(edid(code))
            self.assertEqual(result["advertised_bpc"], bpc)
            self.assertIsNone(result["physical_bpc"])
            self.assertIsNone(result["frc"])
        self.assertEqual(probe.panel(edid(1)[:-1])["status"], "invalid-base")

    def test_separate_plan_and_retained(self):
        report = probe.analyze(plistlib.dumps([{
            "IODisplayEDID": edid(1), "IORegistryEntryName": "PRIVATE",
            "WEXE6SpatialPlan": struct.pack("<6I", 1, 0, 6, 2, 0x100, 0x150),
            "TGLRetainedDepthLast": struct.pack("<7I", 0, 1, 0x8a200006, 0x140, 0x140, 1, 1),
        }]))
        self.assertEqual(report["observations"]["WEXE6SpatialPlan"][0]["status"], "plan-only")
        self.assertFalse(report["observations"]["TGLRetainedDepthLast"][0]["after"]["spatial6_bits"])
        self.assertNotIn("PRIVATE", json.dumps(report))
        self.assertNotIn("SECR", json.dumps(report))
        self.assertEqual(report["observations"]["TGLPanelDepthLast"], [])

    def test_bad_plan_rejected(self):
        for words in ((2, 0, 6, 2, 0, 0x50), (1, 2, 6, 2, 0, 0x50),
                      (1, 0, 8, 2, 0, 0x50), (1, 0, 6, 2, 0, 0x54)):
            self.assertEqual(probe.decode("WEXE6SpatialPlan", struct.pack("<6I", *words))["status"],
                             "unsupported-layout")
        self.assertEqual(probe.decode("WEXE6SpatialPlan", b"")["status"], "unsupported-layout")

    def test_pattern_16_bit_and_exact_endpoints(self):
        raw = probe.pattern(256, 60)
        self.assertEqual(raw[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">2I5B", raw[16:29]), (256, 60, 16, 2, 0, 0, 0))
        pos = 8
        while pos < len(raw):
            size = struct.unpack_from(">I", raw, pos)[0]
            kind = raw[pos+4:pos+8]
            data = raw[pos+8:pos+8+size]
            self.assertEqual(struct.unpack_from(">I", raw, pos+8+size)[0], zlib.crc32(kind+data))
            if kind == b"IDAT":
                pixels = zlib.decompress(data)
                self.assertEqual(len(pixels), 60 * (1 + 256 * 6))
                self.assertEqual(pixels[1:7], bytes(6))
                self.assertEqual(pixels[1+255*6:1+256*6], b"\xff"*6)
            pos += 12 + size
        with self.assertRaises(ValueError):
            probe.pattern(1, 60)


if __name__ == "__main__":
    unittest.main()
