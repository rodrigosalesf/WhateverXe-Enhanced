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
