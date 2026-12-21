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
    def test_xml_entities_rejected(self):
        for entity in ('SYSTEM "file:///not-a-registry-file"', '"expanded"'):
            raw = ('<?xml version="1.0"?><!DOCTYPE plist [<!ENTITY item ' + entity +
                   '>]><plist version="1.0"><array><dict><key>item</key>'
                   '<string>&item;</string></dict></array></plist>').encode()
            with self.assertRaises(plistlib.InvalidFileException):
                probe.analyze(raw)
        self.assertEqual(probe.analyze(plistlib.dumps([]))["panels"], [])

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

    def test_physical_fixture_and_rounding(self):
        raw = bytes.fromhex("00ffffffffffff000daef515000000000f1b0104952213780228659759548e271e505400000001010101010101010101010101010101b43b804a71383440503c680058c110000018000000fe004e3135364847412d4541330a20000000fe00434d4e0a202020202020202020000000fe004e3135364847412d4541330a2000d5")
        info = probe.panel(raw)
        self.assertTrue(info["reference_panel"])
        self.assertEqual(info["edid_gamma"], 2.2)
        self.assertIsNone(info["frc"])
        record = struct.pack("<6I", 1, 0, 0, 0x01800050, 0x01800050, 1)
        self.assertTrue(probe.decode("WEXE6Display13Observed", record)["reported_match"])
        record = struct.pack("<6I", 1, 0, 0, 0x01800150, 0x01800050, 0)
        self.assertFalse(probe.decode("WEXE6RoundingObserved", record)["reported_match"])
        bad = struct.pack("<6I", 1, 0, 0, 0x01800150, 0x01800050, 1)
        self.assertEqual(probe.decode("WEXE6RoundingObserved", bad)["status"], "unsupported-layout")
        self.assertEqual(probe.decode("WEXE6RoundingPlan",
                                      struct.pack("<4I", 1, 0, 0x50, 0x150))["status"], "plan-only")

    def test_experimental_receipts(self):
        for trial, before, after in ((1, 0x150, 0x154), (2, 0x150, 0x50), (3, 0x150, 0x158)):
            self.assertEqual(probe.decode("WEXE6ExperimentPlan",
                                          struct.pack("<5I", 1, 0, trial, before, after))["status"], "plan-only")
            for live in (0x50, 0x54, 0x150, 0x154, 0x158, 0xffffffff):
                match = int(live == after)
                words = (1, 0, 0, trial, after, live, match)
                self.assertEqual(probe.decode("WEXE6ExperimentObserved",
                                              struct.pack("<7I", *words))["reported_match"], bool(match))
                self.assertEqual(probe.decode("WEXE6ExperimentObserved",
                                              struct.pack("<7I", *words[:-1], 1-match))["status"],
                                 "unsupported-layout")
        self.assertEqual(probe.decode("WEXE6ExperimentPlan",
                                      struct.pack("<5I", 1, 0, 1, 0x50, 0x54))["status"], "unsupported-layout")

    def test_retained_precision_and_rounding_agree_with_kernel(self):
        for trial, word in ((1, 0x154), (2, 0x50), (3, 0x158)):
            plan = word | 0x800000
            for live in (plan, word):
                match = int(live == plan)
                args = (1, 0, 0, trial, plan, live, match)
                self.assertEqual(probe.decode("WEXE6ExperimentObserved",
                                              struct.pack("<7I", *args))["reported_match"], bool(match))
                self.assertEqual(probe.decode("WEXE6ExperimentObserved",
                                              struct.pack("<7I", *args[:-1], 1-match))["status"],
                                 "unsupported-layout")
        for key, plan in (("WEXE6Display13Observed", 0x800050),
                          ("WEXE6RoundingObserved", 0x800150)):
            for live in (plan, plan ^ 0x800000, plan ^ 0x100):
                match = int(live == plan)
                self.assertEqual(probe.decode(key, struct.pack("<6I", 1, 0, 0, plan, live, match))["reported_match"],
                                 bool(match))
                self.assertEqual(probe.decode(key, struct.pack("<6I", 1, 0, 0, plan, live, 1-match))["status"],
                                 "unsupported-layout")

    def test_reference_precision_receipts(self):
        baseline = 0x01000150
        for trial, expected in ((1, 0x01800154), (3, 0x01800158)):
            for after in (expected, expected ^ 0x800000):
                plan = struct.pack("<5I", 2, 0, trial, baseline, after)
                self.assertEqual(probe.decode("WEXE6ExperimentPlan", plan)["status"],
                                 "plan-only" if after == expected else "unsupported-layout")
            for live in (expected, expected ^ 0x800000, baseline, 0xffffffff):
                match = int(live == expected)
                observed = struct.pack("<7I", 2, 0, 0, trial, expected, live, match)
                self.assertEqual(probe.decode("WEXE6ExperimentObserved", observed)["reported_match"],
                                 bool(match))

    def test_reference_panel_exact_descriptor(self):
        raw = bytearray(edid(1))
        raw[8:12] = bytes.fromhex("0daef515")
        raw[54:72] = b"\x00\x00\x00\xfe\x00N156HGA-EA3\x0a\x20"
        for tail in (b"\n ", b" X", b"\nX", b"  ", b" \n", b"\x00\x00"):
            raw[70:72] = tail
            raw[127] = (-sum(raw[:127])) % 256
            self.assertEqual(probe.panel(bytes(raw))["reference_panel"],
                             tail in (b"\n ", b"  ", b" \n"))
        raw[70:72] = b"\x0a\x20"
        raw[127] = (-sum(raw[:127])) % 256
        self.assertTrue(probe.panel(bytes(raw))["reference_panel"])
        self.assertFalse(probe.panel(bytes(raw) + bytes(128))["reference_panel"])

    def test_gamma_receipt(self):
        r = [0]*64
        r[0], r[8], r[9], r[11] = 2, 35, 131, 1
        key = "N97FBPreGammaPipe0UploadLast"
        report = probe.analyze(plistlib.dumps([{key: struct.pack("<64Q", *r)}]))
        self.assertTrue(report["gamma_receipts"][0]["complete"])
        r[10] = 1
        self.assertFalse(probe.gamma_receipt(key, struct.pack("<64Q", *r))["complete"])

    def test_scanout_receipt(self):
        # Bind the decoder layout to the production register producer.
        source = (Path(__file__).resolve().parents[1] / "WhateverXe/kern_xe.cpp").read_text()
        start = source.index("static constexpr uint32_t regs[] {0x70180,0x701CC")
        import re
        registers = re.findall(r"0x[0-9A-Fa-f]+", source[start:source.index("};", start)])
        for index, reg in ((4, "0x70180"), (13, "0x4A480"), (30, "0x70030"), (43, "0x60400")):
            self.assertEqual(registers[index-4], reg)
        words = [0]*64
        words[0], words[1], words[45], words[46] = 4, 1, 0, 0
        words[4], words[30], words[43] = 0x84000000, 0x01800050, 0x8a200006
        def pack():
            return struct.pack("<64Q", *words)
        report = probe.scanout_receipt(pack())
        self.assertEqual(report["plane_format"], "RGB8-family")
        self.assertEqual(report["pipe_output_bpc"], 6)
        self.assertEqual(report["stream_bpc"], 6)
        words[4] = 0x82000000
        self.assertEqual(probe.scanout_receipt(pack())["plane_format"], "RGB10A2-family")
        words[4] = 0x86800000
        self.assertEqual(probe.scanout_receipt(pack())["plane_format"], "other-or-unknown")
        words[30] = 0xffffffff
        self.assertEqual(probe.scanout_receipt(pack())["status"], "unavailable")
        words[45] = 3
        self.assertEqual(probe.scanout_receipt(pack())["status"], "unsupported-layout")

    def test_quantization_model(self):
        result = probe.quantization_model()
        self.assertEqual(result["status"], "simulation-only")
        self.assertEqual(len(result["results"]), 8)
        self.assertTrue(all(row["codes"] == 64 for row in result["results"]))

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
                for band, endpoint in enumerate(((65535, 65535, 65535), (8191, 8191, 8191),
                                                 (65535, 0, 0), (0, 65535, 0),
                                                 (0, 0, 65535), (8191, 21845, 65535))):
                    row = 10 * band * (1 + 256 * 6) + 1
                    self.assertEqual(pixels[row:row+6], bytes(6))
                    self.assertEqual(struct.unpack_from(">3H", pixels, row+255*6), endpoint)
            pos += 12 + size
        with self.assertRaises(ValueError):
            probe.pattern(1, 60)


if __name__ == "__main__":
    unittest.main()
