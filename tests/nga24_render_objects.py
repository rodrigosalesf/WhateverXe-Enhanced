"""Check the object bounds used by the render compiler experiment."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/physical/nga237-icl-render"))
from compare_compiler import compare, render_objects


class RenderObjectsTests(unittest.TestCase):
    def test_uses_stage_labels_and_byte_extents(self):
        table = ("metal-framework fragment (file offset:5, size:3)\n"
                 "metal-framework vertex (file offset:0, size:4)\n")
        objects = render_objects(table, b"abcd_efg", {"vertex", "fragment"})
        self.assertEqual(objects, {"vertex": b"abcd", "fragment": b"efg"})
        self.assertFalse(compare(objects, {"vertex": b"abcD", "fragment": b"efg"})["vertex"]["equal"])

    def test_rejects_duplicate_overlapping_and_truncated_records(self):
        vertex = "metal-framework vertex (file offset:0, size:4)\n"
        for fragment in ("vertex (file offset:4, size:4)",
                         "fragment (file offset:2, size:4)",
                         "fragment (file offset:4, size:5)"):
            with self.subTest(fragment=fragment), self.assertRaises(ValueError):
                render_objects(vertex + "metal-framework " + fragment, b"abcdefgh", {"vertex", "fragment"})


if __name__ == "__main__":
    unittest.main()
