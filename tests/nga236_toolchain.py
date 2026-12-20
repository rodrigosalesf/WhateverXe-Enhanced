#!/usr/bin/env python3
"""Tests for the two-factor Metal Toolchain campaign and its table receipts."""

import sys
import unittest
import tempfile
from unittest.mock import patch
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "physical"))
import nga236_toolchain as audit


TABLE = """Object table:
    modules descriptor location reflection (pre-lowered) reflection (driver)
[0] 0 0 (file offset: 10, size: 5) (file offset:16, size:3) (file offset:16, size:3)

Object index table:
    overflow flags
"""


class ToolchainTests(unittest.TestCase):
    def test_controlled_contrasts(self):
        grid = {name: (request, fields) for name, request, fields in audit.cases()}
        self.assertEqual(len(grid), 4)
        for icb in (False, True):
            left = grid[audit.slug(icb, False)][1]
            right = grid[audit.slug(icb, True)][1]
            self.assertEqual(audit.differences(left, right), {"width_multiple": [False, True]})
        for width in (False, True):
            left = grid[audit.slug(False, width)][1]
            right = grid[audit.slug(True, width)][1]
            self.assertEqual(audit.differences(left, right), {"icb": [False, True]})

    def test_reflection_is_byte_sliced(self):
        receipt = audit.object_reflection(TABLE, bytes(range(24)))
        self.assertEqual(receipt["object"], audit.ctni.measure(bytes(range(10, 15))))
        self.assertEqual(receipt["reflection_driver"], audit.ctni.measure(bytes(range(16, 19))))
        self.assertEqual(receipt["reflection_prelowered"], receipt["reflection_driver"])

    def test_ambiguous_and_out_of_bounds_rows_fail(self):
        outcomes = (
            TABLE.replace("size:3", "size:92"),
            TABLE.replace("offset:16", "offset:12"),
            TABLE.replace("offset:16", "offset:17", 1),
            TABLE.replace("Object index", "No object index"),
            TABLE.replace("\n\nObject index", "\n[1] extra\n\nObject index"),
        )
        for bad in outcomes:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                audit.object_reflection(bad, bytes(range(24)))

    def test_same_length_isa_content_can_differ(self):
        header = {"version": 1062, "device": 6, "stepping": 0}
        baseline = audit.ctni.Kernel("fill", b"abc", 3, b"", b"", b"", b"")
        changed = audit.ctni.Kernel("fill", b"abd", 3, b"", b"", b"", b"")
        (result,) = audit.compare_native((header, [baseline]), (header, [changed]))
        self.assertEqual(result["isa_bytes"], [3, 3])
        self.assertFalse(result["identical_isa"])

    def test_backend_failure_is_classified_without_inspection(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            for status, expected in (("timed-out", "timeout"), (-9, "crashed"), (1, "rejected"), (0, "missing-output")):
                evidence = {"result": "airp-identified"}, status, "fixture"
                with self.subTest(status=status), patch.object(audit.offline, "compile_validated", return_value=evidence):
                    row, native = audit.compile_case(path, path / "test.mtlp-json", "test-target", [], [])
                    self.assertEqual(row["result"], expected)
                    self.assertIsNone(native)

    def test_typed_comparison(self):
        self.assertEqual(audit.differences({"icb": True}, {"icb": 1}), {"icb": [True, 1]})
        with self.assertRaises(ValueError):
            audit.differences({"icb": True}, {"width": 1})


if __name__ == "__main__":
    unittest.main()
