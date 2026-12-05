#!/usr/bin/env python3
"""Host-only evidence and pattern regression tests."""
import contextlib
import io
import json
from pathlib import Path
import plistlib
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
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

    def test_inspect_errors_do_not_disclose_private_registry_keys(self):
        raw = b'<plist><array><dict><key>PRIVATE_UNPAIRED_KEY</key></dict></array></plist>'
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'snapshot.plist'
            path.write_bytes(raw)
            err = io.StringIO()
            out = io.StringIO()
            with patch.object(sys, 'argv', ['probe', 'inspect', str(path)]), \
                    contextlib.redirect_stderr(err), contextlib.redirect_stdout(out):
                with self.assertRaises(SystemExit) as caught:
                    probe.main()
            self.assertEqual(caught.exception.code, 2)
            self.assertEqual(out.getvalue(), '')
            self.assertNotIn('PRIVATE_UNPAIRED_KEY', err.getvalue())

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

    def test_reference_panel_manufacturer_reserved_bit(self):
        raw = bytearray(edid(1))
        raw[8:12] = bytes.fromhex("0daef515")
        raw[54:72] = b"\x00\x00\x00\xfe\x00N156HGA-EA3\x0a\x20"
        raw[127] = (-sum(raw[:127])) % 256
        self.assertTrue(probe.panel(bytes(raw))["reference_panel"])
        self.assertEqual(probe.panel(bytes(raw))["manufacturer"], "CMN")
        raw[8] |= 0x80
        raw[127] = (-sum(raw[:127])) % 256
        report = probe.panel(bytes(raw))
        self.assertFalse(report["reference_panel"])
        self.assertIsNone(report["manufacturer"])
        self.assertEqual(report["advertised_bpc"], 6)
        self.assertIsNone(report["physical_bpc"])
        self.assertIsNone(report["frc"])

    def test_reference_panel_input_encodings(self):
        raw = bytearray(edid(1))
        raw[8:12] = bytes.fromhex("0daef515")
        raw[54:72] = b"\x00\x00\x00\xfe\x00N156HGA-EA3\x0a\x20"
        for value in range(256):
            raw[20] = value
            raw[127] = (-sum(raw[:127])) % 256
            report = probe.panel(bytes(raw))
            self.assertEqual(report.get("reference_panel", False), value == 0x95)

    def test_reference_panel_exact_descriptor(self):
        raw = bytearray(edid(1))
        raw[8:12] = bytes.fromhex("0daef515")
        raw[54:72] = b"\x00\x00\x00\xfe\x00N156HGA-EA3\x0a\x20"
        for tail in (b"\x0a\x20", b" X", b"\x0aX", b"  ", b"\x00\x00"):
            raw[70:72] = tail
            raw[127] = (-sum(raw[:127])) % 256
            self.assertEqual(probe.panel(bytes(raw))["reference_panel"],
                             tail == b"\x0a\x20")
        raw[70:72] = b"\x0a\x20"
        raw[127] = (-sum(raw[:127])) % 256
        self.assertTrue(probe.panel(bytes(raw))["reference_panel"])
        self.assertFalse(probe.panel(bytes(raw) + bytes(128))["reference_panel"])

    def test_gamma_receipt(self):
        r = [0]*64
        r[0], r[3], r[4], r[8], r[9], r[11] = 2, 1, 1, 35, 131, 1
        key = "N97FBPreGammaPipe0UploadLast"
        report = probe.analyze(plistlib.dumps([{key: struct.pack("<64Q", *r)}]))
        self.assertTrue(report["gamma_receipts"][0]["complete"])
        r[10] = 1
        self.assertFalse(probe.gamma_receipt(key, struct.pack("<64Q", *r))["complete"])

    def test_gamma_receipt_pipe_and_ownership(self):
        for pipe in range(3):
            key = f"N97FBPreGammaPipe{pipe}UploadLast"
            r = [0] * 64
            r[0], r[3], r[4], r[8], r[9], r[11], r[17] = 2, 1, 1, 35, 131, 1, pipe
            self.assertTrue(probe.gamma_receipt(key, struct.pack("<64Q", *r))["complete"])
            for peer in range(3):
                if peer != pipe:
                    self.assertEqual(probe.gamma_receipt(
                        f"N97FBPreGammaPipe{peer}UploadLast", struct.pack("<64Q", *r)
                    )["status"], "unsupported-layout")
            for index in (3, 4):
                r[index] = 0
                self.assertFalse(probe.gamma_receipt(key, struct.pack("<64Q", *r))["complete"])
                r[index] = 1
            r[11] = 2
            self.assertEqual(probe.gamma_receipt(key, struct.pack("<64Q", *r))["status"],
                             "unsupported-layout")

    def test_post_gamma_receipt_statistics(self):
        for pipe in range(3):
            key = f"N97FBGammaUploadPipe{pipe}DataLast"
            r = [0] * 128
            r[0], r[3], r[19], r[20], r[22], r[24] = 2, pipe, 1, 1, 1024, 1
            r[80:89] = [1023, 1, 0, 2047, 2, 3, 65535, 0, 1]
            report = probe.gamma_receipt(key, struct.pack("<128Q", *r))
            self.assertTrue(report["complete_table_receipt"])
            self.assertEqual(report["channel_maxima"], [1023, 2047, 65535])
            self.assertEqual(report["channel_zero_counts"], [1, 2, 0])
            self.assertEqual(report["channel_descents"], [0, 3, 1])
            for peer in range(3):
                if peer != pipe:
                    self.assertEqual(probe.gamma_receipt(
                        f"N97FBGammaUploadPipe{peer}DataLast", struct.pack("<128Q", *r)
                    )["status"], "unsupported-layout")
            for index, invalid in ((19, 2), (24, 2), (80, 65536), (81, 1025), (82, 1024)):
                old = r[index]
                r[index] = invalid
                self.assertEqual(probe.gamma_receipt(key, struct.pack("<128Q", *r))["status"],
                                 "unsupported-layout")
                r[index] = old
            r[24] = 0
            report = probe.gamma_receipt(key, struct.pack("<128Q", *r))
            self.assertFalse(report["complete_table_receipt"])
            for field in ("channel_maxima", "channel_zero_counts", "channel_descents"):
                self.assertIsNone(report[field])
            r[24], r[80:89] = 1, [0, 1024, 0] * 3
            report = probe.gamma_receipt(key, struct.pack("<128Q", *r))
            self.assertEqual(report["channel_maxima"], [0, 0, 0])
            self.assertEqual(report["channel_zero_counts"], [1024, 1024, 1024])
            for index, invalid in ((20, 2), (22, 1023), (23, 1), (25, 1), (26, 1)):
                old = r[index]
                r[index] = invalid
                self.assertFalse(probe.gamma_receipt(key, struct.pack("<128Q", *r))[
                    "complete_table_receipt"])
                r[index] = old

    def test_post_gamma_endpoint_evidence(self):
        for pipe in range(3):
            key = f"N97FBGammaUploadPipe{pipe}DataLast"
            r = [0] * 128
            r[0], r[3], r[19], r[20], r[22], r[24] = 2, pipe, 1, 1, 1024, 1
            r[47], r[63], r[79] = 1023, 512, 0
            r[80:89] = [1023, 1, 0, 512, 1, 0, 0, 1024, 0]

            def read():
                return probe.gamma_receipt(key, struct.pack("<128Q", *r))

            self.assertEqual(read()["channel_last_samples"], [1023, 512, 0])
            self.assertIsNone(read()["endpoint_original_slots"])
            r[105:107] = [1, 0]
            r[107], r[113] = 1023, 65536
            self.assertEqual(read()["endpoint_original_slots"], [1023, 0, 0, 0, 0, 0])
            self.assertEqual(read()["endpoint_actual_slots"], [65536, 0, 0, 0, 0, 0])
            r[24] = 0
            r[105] = 0
            self.assertIsNone(read()["channel_last_samples"])
            self.assertIsNone(read()["endpoint_actual_slots"])

    def test_post_gamma_endpoint_malformed(self):
        key = "N97FBGammaUploadPipe0DataLast"
        r = [0] * 128
        r[0], r[19], r[20], r[22], r[24] = 2, 1, 1, 1024, 1
        r[80:89] = [1023, 1, 0] * 3
        r[105] = 1
        for index, bad in ((47, 1024), (63, 65536), (106, 2), (105, 2**32),
                           (107, 2**32), (113, 2**32)):
            with self.subTest(index=index):
                previous = r[index]
                r[index] = bad
                self.assertEqual(probe.gamma_receipt(key, struct.pack("<128Q", *r))["status"],
                                 "unsupported-layout")
                r[index] = previous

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
        report = probe.scanout_receipt("N97FBColorScanoutPipe0Sample1", pack())
        self.assertEqual(report["plane_format"], "RGB8-family")
        self.assertEqual(report["pipe_output_bpc"], 6)
        self.assertEqual(report["stream_bpc"], 6)
        words[4] = 0x82000000
        self.assertEqual(probe.scanout_receipt("N97FBColorScanoutPipe0Sample1", pack())["plane_format"], "RGB10A2-family")
        words[4] = 0x86800000
        self.assertEqual(probe.scanout_receipt("N97FBColorScanoutPipe0Sample1", pack())["plane_format"], "other-or-unknown")
        words[30] = 0xffffffff
        self.assertEqual(probe.scanout_receipt("N97FBColorScanoutPipe0Sample1", pack())["status"], "unavailable")
        words[45] = 3
        self.assertEqual(probe.scanout_receipt("N97FBColorScanoutPipe0Sample1", pack())["status"], "unsupported-layout")

    def test_scanout_plane_layout(self):
        source = (Path(__file__).resolve().parents[1] / "WhateverXe/kern_xe.cpp").read_text()
        start = source.index("static constexpr uint32_t regs[] {0x70180,0x701CC")
        import re
        registers = re.findall(r"0x[0-9A-Fa-f]+", source[start:source.index("};", start)])
        for index, reg in ((4, "0x70180"), (6, "0x70188"), (8, "0x7019C")):
            self.assertEqual(registers[index-4], reg)
        words = [0] * 64
        words[0], words[1] = 4, 1
        key = "N97FBColorScanoutPipe0Sample1"

        def read():
            return probe.scanout_receipt(key, struct.pack("<64Q", *words))

        for tiling in range(8):
            for order in (0, 1):
                words[4] = 0x84000000 | tiling << 10 | order << 20
                words[6], words[8] = 120, 0
                report = read()
                self.assertEqual(report["plane_tiling_code"], tiling)
                self.assertIs(report["plane_rgb_order_bit"], bool(order))
                self.assertEqual(report["plane_stride_raw"], 120)
                self.assertIs(report["plane_surface_word_zero"], True)
        words[8] = 0x12345000
        self.assertIs(read()["plane_surface_word_zero"], False)
        self.assertNotIn("plane_surface_raw", read())
        for bad in (0xffffffff, 2**32):
            words[6], words[8] = bad, bad
            self.assertIsNone(read()["plane_stride_raw"])
            self.assertIsNone(read()["plane_surface_word_zero"])

    def test_shutdown_layout_and_lifecycle_receipts(self):
        words = [0] * 64
        words[0], words[1], words[45] = 4, 1, 0
        words[4], words[6], words[7] = 0x94001008, 0x3c, 0x0437077f
        words[8], words[9] = 0x12345000, 0
        key = "N97FBColorScanoutPipe0Sample1"
        report = probe.scanout_receipt(key, struct.pack("<64Q", *words))
        self.assertEqual((report["plane_width"], report["plane_height"]), (1920, 1080))
        self.assertIs(report["plane_surface_word_zero"], False)
        self.assertIs(report["plane_live_surface_word_zero"], True)
        for bad in (0xffffffff, 2**32):
            words[7], words[9] = bad, bad
            report = probe.scanout_receipt(key, struct.pack("<64Q", *words))
            self.assertIsNone(report["plane_width"])
            self.assertIsNone(report["plane_height"])
            self.assertIsNone(report["plane_live_surface_word_zero"])
        words[7] = 0x0437277f
        report = probe.scanout_receipt(key, struct.pack("<64Q", *words))
        self.assertIsNone(report["plane_width"])
        words[4], words[7] = 0, 0x0437077f
        report = probe.scanout_receipt(key, struct.pack("<64Q", *words))
        self.assertIsNone(report["plane_width"])

        boot = "WEXBootResourceDecision"
        decision = struct.pack("<5I", 1, 0x12345000, 3, 1, 1)
        report = probe.lifecycle_receipt(boot, decision)
        self.assertEqual(report["status"], "conditional-boot-decision")
        self.assertIs(report["surface_word_zero"], False)
        self.assertIs(report["converted"], True)
        self.assertNotIn("surface_raw", report)
        for invalid in ((0, 0, 3, 1, 1), (1, 0, 3, 0, 1), (1, 0, 3, 2, 0)):
            self.assertEqual(probe.lifecycle_receipt(boot, struct.pack("<5I", *invalid))["status"],
                             "unsupported-layout")
        self.assertEqual(probe.lifecycle_receipt(boot, b"")["status"], "unsupported-layout")
        self.assertIs(probe.lifecycle_receipt("WEXBootResourceHookReady", True)["ready"], True)
        self.assertEqual(probe.lifecycle_receipt("WEXBootResourceHookReady", 1)["status"],
                         "unsupported-layout")

    def test_recent_zero_scanout_history(self):
        key = "WEXScanoutZeroRecent"
        slots = [0] * 64
        for seq in range(5, 13):
            offset = (seq - 1) % 8 * 8
            slots[offset:offset + 8] = [1, seq, seq % 3, 0x84001000, 15, 0x0437077F, 1, 0]
        raw = struct.pack("<66Q", 1, 12, *slots)
        result = probe.analyze(plistlib.dumps([{key: raw}]))["lifecycle_receipts"][0]
        self.assertEqual(result["status"], "historical-zero-scanout-window")
        self.assertEqual(result["total"], 12)
        self.assertEqual(result["overwritten"], 4)
        self.assertEqual([row["sample"] for row in result["records"]], list(range(5, 13)))
        self.assertIs(result["records"][0]["plane_surface_word_zero"], True)
        self.assertIs(result["records"][0]["plane_live_surface_word_zero"], False)
        self.assertEqual(result["records"][0]["plane_tiling_code"], 4)
        self.assertEqual(result["records"][0]["plane_width"], 1920)
        self.assertEqual(result["records"][0]["plane_height"], 1080)
        empty = struct.pack("<66Q", 1, 0, *([0] * 64))
        self.assertEqual(probe.lifecycle_receipt(key, empty)["records"], [])
        self.assertEqual(probe.lifecycle_receipt(key, raw[:-1])["status"], "unsupported-layout")
        for index, invalid in ((0, 2), (1, 99), (2, 3), (3, 2**32), (6, 3), (7, 3)):
            malformed = list(slots)
            malformed[index] = invalid
            bad = struct.pack("<66Q", 1, 12, *malformed)
            self.assertEqual(probe.lifecycle_receipt(key, bad)["status"], "unsupported-layout")
        slots[6:8] = [2, 2]
        unknown = probe.lifecycle_receipt(key, struct.pack("<66Q", 1, 12, *slots))
        row = next(row for row in unknown["records"] if row["sample"] == 9)
        self.assertIsNone(row["plane_surface_word_zero"])
        self.assertIsNone(row["plane_live_surface_word_zero"])

    def test_recent_boot_resource_history(self):
        key = "WEXBootResourceRecent"
        slots = [0] * 112
        for sequence in range(5, 13):
            offset = (sequence - 1) % 8 * 14
            slots[offset:offset + 14] = [1, sequence, 0, 3, 3, 1920, 1080, 7680,
                                         4, 0xc0, 7680, 1, 0, 0]
        raw = struct.pack("<114Q", 1, 12, *slots)
        report = probe.analyze(plistlib.dumps([{key: raw}]))
        receipt = report["lifecycle_receipts"][0]
        self.assertEqual(receipt["status"], "historical-resource-window")
        self.assertEqual(receipt["total"], 12)
        self.assertEqual([row["sample"] for row in receipt["records"]], list(range(5, 13)))
        self.assertEqual(probe.lifecycle_receipt(key, raw[:-1])["status"], "unsupported-layout")
        slots[1] = 99
        bad = struct.pack("<114Q", 1, 12, *slots)
        self.assertEqual(probe.lifecycle_receipt(key, bad)["status"], "unsupported-layout")
        empty = struct.pack("<114Q", 1, 0, *([0] * 112))
        self.assertEqual(probe.lifecycle_receipt(key, empty)["records"], [])

    def test_boot_resource_trace_receipt(self):
        key = "WEXBootResourceTrace1"
        words = [1, 1, 1, 3, 0, 1920, 1080, 7680, 4, 0xc0, 7680, 1, 1, 1]

        def read(name=key):
            return probe.lifecycle_receipt(name, struct.pack("<14Q", *words))

        receipt = read()
        self.assertEqual(receipt["status"], "conditional-resource-recreation")
        self.assertEqual((receipt["tile_before"], receipt["tile_after"]), (3, 0))
        self.assertEqual((receipt["width"], receipt["height"], receipt["pitch"]), (1920, 1080, 7680))
        self.assertTrue(receipt["converted"])
        self.assertTrue(receipt["backing_equal"])
        self.assertEqual(read("WEXBootResourceTrace2")["status"], "unsupported-layout")
        for index, invalid in ((0, 2), (1, 9), (2, 0), (3, 2**32), (4, 3),
                               (5, 65536), (6, 65536), (8, 256), (9, 2**32),
                               (10, 2**32), (11, 0), (12, 0), (13, 2)):
            previous = words[index]
            words[index] = invalid
            self.assertEqual(read()["status"], "unsupported-layout", index)
            words[index] = previous
        self.assertEqual(probe.lifecycle_receipt(key, bytes(111))["status"], "unsupported-layout")
        words[1:5] = [8, 0, 3, 3]
        words[12:14] = [0, 0]
        self.assertFalse(read("WEXBootResourceTrace8")["converted"])
        report = probe.analyze(plistlib.dumps([{
            "WEXBootResourceHookReady": True,
            "WEXBootResourceTrace8": struct.pack("<14Q", *words),
            "WEXBootResourceTrace9": struct.pack("<14Q", *words),
        }]))
        self.assertEqual({row["property"] for row in report["lifecycle_receipts"]},
                         {"WEXBootResourceHookReady", "WEXBootResourceTrace8"})

    def test_scanout_history_distinguishes_missing_and_conflicting_samples(self):
        def sample(index, surface, live):
            words = [0] * 64
            words[0], words[1], words[45] = 4, index, 0
            words[4], words[6], words[7] = 0x94001008, 60, 0x0437077f
            words[8], words[9] = surface, live
            return {"property": f"N97FBColorScanoutPipe0Sample{index}",
                    **probe.scanout_receipt(f"N97FBColorScanoutPipe0Sample{index}",
                                           struct.pack("<64Q", *words))}
        first, third = sample(1, 0, 0), sample(3, 4096, 0)
        history = probe.scanout_history([third, first, first])[0]
        self.assertEqual(history["sample_indices"], [1, 3])
        self.assertEqual(history["missing_indices"], [2])
        self.assertEqual(history["programmed_zero_count"], 1)
        self.assertEqual(history["live_zero_count"], 2)
        self.assertEqual(history["status"], "historical-only")
        conflict = sample(3, 0, 0)
        history = probe.scanout_history([first, third, conflict])[0]
        self.assertEqual(history["status"], "ambiguous")
        self.assertEqual(history["conflicting_indices"], [3])
        self.assertIsNone(history["programmed_zero_count"])

    def test_scanout_property_identity(self):
        for pipe in range(3):
            for sample in (1, 32):
                words = [0]*64
                words[0], words[1], words[45] = 4, sample, pipe
                raw = struct.pack("<64Q", *words)
                good = f"N97FBColorScanoutPipe{pipe}Sample{sample}"
                for key in (good, f"N97FBColorScanoutPipe{(pipe+1)%3}Sample{sample}",
                            f"N97FBColorScanoutPipe{pipe}Sample{33-sample}"):
                    with self.subTest(key=key, pipe=pipe, sample=sample):
                        report = probe.analyze(plistlib.dumps([{key: raw}]))
                        self.assertEqual(report["scanout_receipts"][0]["status"],
                                         "conditional-scanout-sample" if key == good else "unsupported-layout")

    def test_csc_scanout_evidence(self):
        # Bind every exposed word to the production register list. The
        # output post-offset words are deliberately captured out of order.
        source = (Path(__file__).resolve().parents[1] / "WhateverXe/kern_xe.cpp").read_text()
        start = source.index("static constexpr uint32_t regs[] {0x70180,0x701CC")
        import re
        registers = re.findall(r"0x[0-9A-Fa-f]+", source[start:source.index("};", start)])
        groups = {"pipe_coefficients_raw": (range(15, 21), range(0x49010, 0x49028, 4)),
                  "output_coefficients_raw": (range(21, 27), range(0x49050, 0x49068, 4)),
                  "output_pre_offsets_raw": ((31, 32, 33), range(0x49068, 0x49074, 4)),
                  "output_post_offsets_raw": ((36, 34, 35), range(0x49074, 0x49080, 4))}
        self.assertEqual(int(registers[14-4], 16), 0x49028)
        for indices, addresses in groups.values():
            self.assertEqual([int(registers[i-4], 16) for i in indices], list(addresses))
        for pipe in range(3):
            words = list(range(64))
            words[0], words[1], words[45], words[46] = 4, 1, pipe, 0
            key = f"N97FBColorScanoutPipe{pipe}Sample1"

            def read():
                report = probe.analyze(plistlib.dumps([{key: struct.pack("<64Q", *words)}]))
                return report["scanout_receipts"][0]["csc"]

            for mode in (0, 1 << 31, 1 << 30, 3 << 30):
                words[14] = mode
                csc = read()
                self.assertEqual(csc["mode_raw"], mode)
                self.assertEqual(csc["pipe_enabled"], bool(mode & (1 << 31)))
                self.assertEqual(csc["output_enabled"], bool(mode & (1 << 30)))
                self.assertEqual(csc["pipe_offsets_status"], "not-captured")
                for field, (indices, _) in groups.items():
                    self.assertEqual(csc[field], list(indices))
            for field, (indices, _) in groups.items():
                for i in indices:
                    for bad in (0xffffffff, 2**32):
                        with self.subTest(pipe=pipe, field=field, index=i, bad=bad):
                            words[i] = bad
                            csc = read()
                            self.assertIsNone(csc[field])
                            for peer in groups.keys() - {field}:
                                self.assertIsNotNone(csc[peer])
                            words[i] = i
            for bad in (0xffffffff, 2**32):
                words[14] = bad
                csc = read()
                for field in ("mode_raw", "pipe_enabled", "output_enabled"):
                    self.assertIsNone(csc[field])
                self.assertEqual(csc["pipe_coefficients_raw"], list(range(15, 21)))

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
        image_chunks = []
        found_end = False
        while pos < len(raw):
            self.assertFalse(found_end, "unexpected data after IEND")
            self.assertGreaterEqual(len(raw) - pos, 12)
            size = struct.unpack_from(">I", raw, pos)[0]
            self.assertLessEqual(size, len(raw) - pos - 12)
            kind = raw[pos+4:pos+8]
            data = raw[pos+8:pos+8+size]
            self.assertEqual(struct.unpack_from(">I", raw, pos+8+size)[0], zlib.crc32(kind+data))
            if kind == b"IDAT":
                image_chunks.append(data)
            elif kind == b"IEND":
                self.assertEqual(size, 0)
                found_end = True
            pos += 12 + size
        self.assertTrue(image_chunks, "missing IDAT")
        self.assertTrue(found_end, "missing IEND")
        pixels = zlib.decompress(b"".join(image_chunks))
        self.assertEqual(len(pixels), 60 * (1 + 256 * 6))
        self.assertEqual(pixels[1:7], bytes(6))
        self.assertEqual(pixels[1+255*6:1+256*6], b"\xff"*6)
        with self.assertRaises(ValueError):
            probe.pattern(1, 60)


if __name__ == "__main__":
    unittest.main()
