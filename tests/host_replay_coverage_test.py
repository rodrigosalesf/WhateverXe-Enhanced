#!/usr/bin/env python3
"""Fail closed when replay coverage cannot be tied to exact production text."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from host_replay_coverage import mapped_source


class MappingContract(unittest.TestCase):
    def test_exact_fragment_and_restore(self):
        source = "unexecuted();\nint f() {\n return 1;\n}\n"
        fragment = "int f() {\n return 1;\n}"
        fixture = "int stub();\n" + fragment + "\nint main() { return f()-1; }\n"
        result = mapped_source(fixture, source, [fragment], "native.cpp", "host.cpp")
        self.assertIn('#line 2 "native.cpp"\nint f()', result)
        self.assertIn('#line 5 "host.cpp"\nint main()', result)
        self.assertNotIn("unexecuted();", result)

    def test_ambiguous_fragment_rejected(self):
        with self.assertRaises(ValueError):
            mapped_source("x();\nx();", "x();", ["x();"], "native.cpp", "host.cpp")

    def test_partial_source_line_not_attributed(self):
        with self.assertRaises(ValueError):
            mapped_source("f();", "if (true) f();", ["f();"], "native.cpp", "host.cpp")

    def test_modified_fragment_rejected(self):
        with self.assertRaises(ValueError):
            mapped_source("return 2;", "return 1;", ["return 1;"], "native.cpp", "host.cpp")


if __name__ == "__main__":
    unittest.main()
