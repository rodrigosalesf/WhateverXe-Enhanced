#!/usr/bin/env python3
"""Check the scanout replay's bounded patch leaf without loading donor code."""

import ctypes
import unittest

from display13_scanout import Q, Replay


class PatchContract(unittest.TestCase):
    @staticmethod
    def apply(target, before, after, count=1, length=None, span=None):
        old = ctypes.create_string_buffer(before)
        new = ctypes.create_string_buffer(after)
        request = (Q * 5)(
            0,
            ctypes.addressof(old),
            ctypes.addressof(new),
            len(before) if length is None else length,
            count,
        )
        Replay.patch(
            None,
            None,
            ctypes.addressof(request),
            ctypes.addressof(target),
            len(target) if span is None else span,
        )

    def test_one_match_preserves_neighbors_and_later_matches(self):
        target = ctypes.create_string_buffer(b"LabcMabcR", 9)
        self.apply(target, b"abc", b"XYZ")
        self.assertEqual(target.raw, b"LXYZMabcR")

    def test_match_at_end_of_span(self):
        target = ctypes.create_string_buffer(b"LabcR", 5)
        self.apply(target, b"abc", b"XYZ", span=4)
        self.assertEqual(target.raw, b"LXYZR")

    def test_whole_span_match(self):
        target = ctypes.create_string_buffer(b"abc", 3)
        self.apply(target, b"abc", b"XYZ")
        self.assertEqual(target.raw, b"XYZ")

    def test_absent_or_out_of_span_match_does_not_write(self):
        for before, span in ((b"def", 7), (b"abc", 4)):
            with self.subTest(before=before, span=span):
                target = ctypes.create_string_buffer(b"LLLLabc", 7)
                self.apply(target, before, b"XYZ", span=span)
                self.assertEqual(target.raw, b"LLLLabc")

    def test_unsupported_cardinality_and_length_do_not_write(self):
        for count, length, span in ((0, 3, 5), (2, 3, 5), (1, 0, 5), (1, 6, 5), (1, 3, 0)):
            with self.subTest(count=count, length=length, span=span):
                target = ctypes.create_string_buffer(b"LabcR", 5)
                with self.assertRaisesRegex(ValueError, "single-match patch"):
                    self.apply(target, b"abc", b"XYZ", count=count, length=length, span=span)
                self.assertEqual(target.raw, b"LabcR")

    def test_refusal_precedes_pointer_reads(self):
        # Deliberately unavailable payload and destination: none may be read.
        for count, length, span in ((0, 3, 5), (2, 3, 5), (1, 0, 5), (1, 6, 5)):
            with self.subTest(count=count, length=length, span=span):
                request = (Q * 5)(0, 1, 1, length, count)
                with self.assertRaisesRegex(ValueError, "single-match patch"):
                    Replay.patch(None, None, ctypes.addressof(request), 1, span)


if __name__ == "__main__":
    unittest.main()
