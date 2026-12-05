#!/usr/bin/env python3
"""Fail-closed PVS baseline contract, independent of the licensed analyzer."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import pvs_gate


class GateContract(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name).resolve()
        (self.root / "WhateverXe").mkdir()
        (self.root / "tests").mkdir()
        self.source = self.root / "WhateverXe" / "a.hpp"
        self.original = "first();\nif (bad) return; //-V547\nlast();\n"
        self.source.write_text(self.original, encoding="utf-8")
        self.report = self.root / "all.txt"
        self.line = f"{self.source}:2:1: error: V547 Expression is always false."
        self.report.write_text(self.line + "\n", encoding="utf-8")
        self.baseline = self.root / "baseline.json"
        context = "first();\nif (bad) return;\nlast();"
        expected = {
            "findings": [["WhateverXe/a.hpp", "error", "V547",
                          "Expression is always false.", context]],
            "marks": [["WhateverXe/a.hpp", "V547", context]],
        }
        self.baseline.write_text(json.dumps(expected), encoding="utf-8")

    def result(self):
        with contextlib.redirect_stdout(io.StringIO()):
            return pvs_gate.check(self.root, self.report, self.baseline)

    def test_identical(self):
        self.assertEqual(self.result(), 0)

    def test_shift_without_context_change(self):
        self.source.write_text("\n" + self.original, encoding="utf-8")
        self.report.write_text(self.line.replace(":2:1:", ":3:1:"), encoding="utf-8")
        self.assertEqual(self.result(), 0)

    def test_new_finding(self):
        self.report.write_text(self.line + "\n" + self.line.replace("V547", "V560"),
                               encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_duplicate_finding(self):
        self.report.write_text((self.line + "\n") * 2, encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_severity_change(self):
        self.report.write_text(self.line.replace("error:", "warning:"), encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_stale_finding(self):
        self.report.write_text("", encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_changed_mark_rule(self):
        self.source.write_text(self.original.replace("V547", "V560"), encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_moved_mark(self):
        self.source.write_text("first(); //-V547\nif (bad) return;\nlast();\n",
                               encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_changed_context(self):
        self.source.write_text(self.original.replace("first()", "other()"), encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_mark_in_another_file(self):
        (self.root / "tests" / "b.cpp").write_text("int n; //-V547\n", encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_include_file_suppressions_are_audited(self):
        include = self.root / "WhateverXe" / "hidden.inc"
        include.write_text("int n; //-V547\n", encoding="utf-8")
        self.assertEqual(self.result(), 1)
        include.write_text("//-V::547\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "nonlocal PVS suppression"):
            self.result()

    def test_duplicate_baseline_keys(self):
        baseline = self.baseline.read_text(encoding="utf-8")
        self.baseline.write_text('{"findings": [], ' + baseline[1:], encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate baseline key"):
            self.result()

    def test_reject_global_suppression_directives(self):
        for directive in ("//-V::547", "// -V:bad:547", "//-V::547:1,2,3",
                          "//-v::547", "//-V::547::{message}"):
            with self.subTest(directive=directive):
                (self.root / "tests" / "b.cpp").write_text(
                    "int n;\n" + directive + "\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "nonlocal PVS suppression"):
                    self.result()

    def test_reject_pragma_suppression(self):
        for directive in ("#pragma pvs(disable: 547)",
                          "  # pragma pvs ( disable : 547, 560 )",
                          "#pragma pvs(disable: 547)\n#pragma pvs(enable: 547)"):
            with self.subTest(directive=directive):
                (self.root / "tests" / "b.cpp").write_text(
                    directive + "\nint n;\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "nonlocal PVS suppression"):
                    self.result()

    def test_lowercase_inline_mark_is_counted(self):
        (self.root / "tests" / "b.cpp").write_text(
            "int n; //-v547\n", encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_malformed_report(self):
        self.report.write_text(self.line.replace(":1: error:", ": error:"), encoding="utf-8")
        with self.assertRaises(ValueError):
            self.result()

    def test_vendor_help_footer(self):
        footer = ("pvs-studio.com/en/docs/warnings/:1:1: error: Help: "
                  "The documentation for all analyzer warnings is available here: "
                  "https://pvs-studio.com/en/docs/warnings/.")
        self.report.write_text(self.line + "\n" + footer + "\n", encoding="utf-8")
        self.assertEqual(self.result(), 0)

    def test_unknown_help_message(self):
        self.report.write_text(self.line + "\n" +
                               "pvs-studio.com/en/docs/warnings/:1:1: error: Help: Analysis failed.\n",
                               encoding="utf-8")
        with self.assertRaises(ValueError):
            self.result()

    def test_vendor_help_does_not_hide_missing_findings(self):
        footer = ("pvs-studio.com/en/docs/warnings/:1:1: error: Help: "
                  "The documentation for all analyzer warnings is available here: "
                  "https://pvs-studio.com/en/docs/warnings/.")
        self.report.write_text(footer + "\n", encoding="utf-8")
        self.assertEqual(self.result(), 1)

    def test_missing_audit_directory(self):
        (self.root / "tests").rmdir()
        with self.assertRaises(ValueError):
            self.result()

    def test_missing_source(self):
        self.source.unlink()
        with self.assertRaises(ValueError):
            self.result()


if __name__ == "__main__":
    unittest.main()
