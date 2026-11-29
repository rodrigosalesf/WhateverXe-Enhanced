#!/usr/bin/env python3
"""Host-only tests of bounded qualification evidence."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import e51_qualification as probe


def sample():
    engines = [dict(engine_index=i, hardware_ready=i < 4, error=int(i == 4),
                    consumed=100 if i < 4 else 0, resets=int(i < 4),
                    retries=0, mmio_fallback=0) for i in range(6)]
    return {"csb": [{"status": "observed-nonatomic", "engines": engines}],
            "recovery": [{"status": "observed-nonatomic", "calls": 0, "returns": 0}],
            "noccs_configured": []}


class QualificationTests(unittest.TestCase):
    def test_duration_bounds(self):
        for value in ("180", "1800", "3600"):
            self.assertEqual(probe.duration_seconds(value), int(value))
        for value in ("179", "3601"):
            with self.assertRaises(probe.argparse.ArgumentTypeError):
                probe.duration_seconds(value)

    def test_preflight_rejects_unready_and_unbalanced_recovery(self):
        old = sample()
        self.assertEqual(probe.preflight(old), [])
        old["recovery"][0]["calls"] = 1
        self.assertIn("recovery-unbalanced", probe.preflight(old))
        old = sample()
        for engine in old["csb"][0]["engines"]:
            engine["hardware_ready"] = False
        self.assertIn("no-ready-engine", probe.preflight(old))
        old = sample()
        old["csb"][0]["engines"][0]["error"] = 4
        self.assertIn("active-engine-error", probe.preflight(old))
        old["csb"][0]["engines"][0]["engine_index"] = 6
        self.assertIn("unexpected-engine-layout", probe.preflight(old))

    def test_uuid(self):
        value = "4AE64DEA-7599-38C6-BEDC-A497C6036275"
        row = "60 org.b00t0x.WhateverXe (0.8.6) " + value.lower()
        self.assertEqual(probe.loaded_uuid(row), value)
        for bad in ("", row + "\n" + row, "org.b00t0x.WhateverXe (0.8.6)"):
            with self.assertRaises(ValueError):
                probe.loaded_uuid(bad)

    def test_good_progress_and_inactive_engine(self):
        old = sample()
        new = copy.deepcopy(old)
        new["csb"][0]["engines"][2]["consumed"] += 100
        new["csb"][0]["engines"][2]["retries"] += 1
        self.assertEqual(probe.compare(old, new), [])
        self.assertIn("no-active-engine-progress", probe.compare(old, old))

    def test_faults_are_not_passes(self):
        old = sample()
        new = copy.deepcopy(old)
        new["csb"][0]["engines"][0]["consumed"] += 1
        for key, val in (("error", 5), ("resets", 2), ("mmio_fallback", 1),
                         ("hardware_ready", False), ("consumed", 1)):
            bad = copy.deepcopy(new)
            bad["csb"][0]["engines"][1][key] = val
            self.assertTrue(probe.compare(old, bad))
        new["recovery"][0]["calls"] = 1
        self.assertIn("recovery-count-changed", probe.compare(old, new))
        self.assertTrue(probe.compare(old, {**new, "csb": []}))

    def test_both_exact_passes_required(self):
        a = "PASS registry-id=0x123 compute-output-verified iterations=1000"
        b = "PASS registry-id=0x123 render-pixels-verified iterations=1000"
        self.assertTrue(probe.verified(a + "\n" + b, "0x123"))
        self.assertFalse(probe.verified(a, "0x123"))
        self.assertFalse(probe.verified(a + "\n" + b, "0x124"))


if __name__ == "__main__":
    unittest.main()
