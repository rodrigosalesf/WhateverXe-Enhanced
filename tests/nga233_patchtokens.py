#!/usr/bin/env python3
"""Control lengths independently of the parser's Intel/Apple wrapping code."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.physical import nga233_patchtokens as tokens


def program(isa=b"A" * 16):
    prologue = struct.pack("<4s6I", b"CTNI", 1062, 15, 8, 1, 7, 0)
    kernel = struct.pack("<IQ7I", 0, 0, 4, 3, len(isa) + 8, 0, 4, 4, len(isa))
    return prologue + kernel + b"add\x00" + isa + bytes(8) + b"dyn!sur!bag"


class Contracts(unittest.TestCase):
    def test_kernel_heaps_and_patch_list_boundaries(self):
        header, kernels = tokens.parse(program())
        self.assertEqual(header["device"], 15)
        self.assertEqual(kernels[0].name, "add")
        self.assertEqual(kernels[0].isa, b"A" * 16)
        self.assertEqual(kernels[0].heap_size, 24)
        self.assertEqual(kernels[0].dynamic, b"dyn!")
        self.assertEqual(kernels[0].surface, b"sur!")
        self.assertEqual(kernels[0].patch, b"bag")

    def test_metal_section_must_fit_owning_segment(self):
        payload = program()
        end = 20 + len(payload)
        section = struct.pack("<5I", 1, 1, 16, end, 4) + payload + bytes((-end) % 16)
        offset = 32 + 72 + 80
        header = struct.pack("<IiiIIIII", 0xfeedfacf, 0x01000015, 0, 2, 1, 152, 0, 0)
        segment = struct.pack("<II16sQQQQiiII", 0x19, 152, b"__TEXT", 0, len(section),
                              offset, len(section), 1, 1, 1, 0)
        descriptor = struct.pack("<16s16sQQ8I", b"__compute", b"__TEXT", 0, len(section),
                                 offset, 0, 0, 0, 0, 0, 0, 0)
        blob = header + segment + descriptor + section
        self.assertEqual(tokens.metal(blob)[1][0].name, "add")
        size_field = 32 + 48
        invalid = blob[:size_field] + bytes(8) + blob[size_field + 8:]
        with self.assertRaisesRegex(tokens.FormatError, "owning segment"):
            tokens.metal(invalid)

    def test_compare_repeated_patch_records_by_order(self):
        def record(data):
            return struct.pack("<II", 17, 8 + len(data)) + data

        before = record(b"ab") + record(b"cd")
        after = record(b"ab") + record(b"ce")
        comparison = tokens.compare_patch_records(before, after)
        self.assertEqual(comparison, {"same_layout": True, "record_count": 2, "changes": [
            {"record_offset": 10, "tag": 17, "record_bytes": 10, "payload_offsets": [1]},
        ]})
        self.assertFalse(tokens.compare_patch_records(before, record(b"a"))["same_layout"])
        for malformed in (before[:-1], struct.pack("<II", 17, 7)):
            with self.assertRaises(tokens.FormatError):
                list(tokens.patch_records(malformed))

    def test_truncation_and_invalid_lengths(self):
        blob = program()
        for size in range(len(blob)):
            with self.subTest(size=size), self.assertRaises(tokens.FormatError):
                tokens.parse(blob[:size])
        for offset, value in ((4, 999), (16, 0), (28 + 20, 0xffffffff), (28 + 36, 0xffffffff)):
            with self.subTest(offset=offset), self.assertRaises(tokens.FormatError):
                tokens.parse(blob[:offset] + struct.pack("<I", value) + blob[offset + 4:])
        with self.assertRaises(tokens.FormatError):
            tokens.parse(blob + b"unexpected tail")


if __name__ == "__main__":
    unittest.main()
