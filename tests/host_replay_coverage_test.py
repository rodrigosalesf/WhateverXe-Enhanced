#!/usr/bin/env python3
"""Fail closed when replay coverage cannot be tied to exact production text."""
from pathlib import Path
import gzip
import json
import os
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from host_replay_coverage import mapped_source, qualified_gxx, record_fixture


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


    def test_partial_fixture_line_not_attributed(self):
        with self.assertRaises(ValueError):
            mapped_source("if (true) f();", "f();", ["f();"], "native.cpp", "host.cpp")

    @unittest.skipUnless(os.environ.get("WEX_REQUIRE_GCOV") == "1",
                         "Real GCC/GCOV witness runs in the dedicated Linux coverage job")
    def test_measured_gcov_excludes_host_and_unexecuted_branch(self):
        self.assertEqual(qualified_gxx(), "/usr/bin/g++-14")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "WhateverXe").mkdir()
            source = "int f(bool yes) {\n if (yes) {\n  return 7;\n }\n return 9;\n}\n"
            (root / "WhateverXe/kern_xe.cpp").write_text(source)
            fixture = source + "int main() { return f(true)==7?0:1; }\n"
            out = root / "objects"
            with patch.dict(os.environ, {"WEX_COVERAGE_DIR": str(out)}):
                record_fixture(root, "proof", fixture, source, [source])
            subprocess.run(["/usr/bin/gcov-14", "--json-format", "-b",
                            str(out / "replay-proof.gcno")],
                           cwd=root, check=True, capture_output=True)
            reports = list(root.glob("*.gcov.json.gz"))
            self.assertEqual(len(reports), 1, "Expected exactly one GCOV JSON report")
            data = json.loads(gzip.decompress(reports[0].read_bytes()))
            matches = [f for f in data["files"] if f["file"].endswith("WhateverXe/kern_xe.cpp")]
            self.assertEqual(len(matches), 1, "Expected exactly one production source entry")
            native = matches[0]
            counts = {line["line_number"]: line["count"] for line in native["lines"]}
            self.assertGreater(counts[3], 0)
            self.assertEqual(counts[5], 0)
            self.assertNotIn(7, counts)


if __name__ == "__main__":
    unittest.main()
