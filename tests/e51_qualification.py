#!/usr/bin/env python3
"""Host-only tests of bounded qualification evidence."""
import contextlib
import io
import copy
import plistlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import e51_qualification as probe


def sample():
    engines = [dict(engine_index=i, hardware_ready=i < 4, error=int(i == 4),
                    consumed=100 if i < 4 else 0, resets=int(i < 4),
                    retries=0, mmio_fallback=0) for i in range(6)]
    return {"single_accelerator_matches": True, "csb": [{"status": "observed-nonatomic", "engines": engines}],
            "recovery": [{"status": "observed-nonatomic", "calls": 0, "returns": 0}],
            "noccs_configured": []}


class QualificationTests(unittest.TestCase):
    def test_global_scheduler_requires_exact_single_accelerator(self):
        for nodes, expected in (
                ([{"IORegistryEntryID": 0x123}], True),
                ([{"IORegistryEntryID": 0x124}], False),
                ([{"IORegistryEntryID": 0x123}, {"IORegistryEntryID": 0x124}], False),
                ([{}], False), ([{"IORegistryEntryID": True}], False)):
            self.assertEqual(probe.single_accelerator_matches(plistlib.dumps(nodes), "0x123"), expected)
        old, new = sample(), sample()
        new["csb"][0]["engines"][0]["consumed"] += 1
        new["single_accelerator_matches"] = False
        self.assertIn("unverified-or-ambiguous-scheduler-device", probe.compare(old, new))
        del old["single_accelerator_matches"]
        self.assertTrue(probe.preflight(old))

    def test_duration_bounds(self):
        for value in ("180", "900", "1800", "3600"):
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

    def test_inactive_fatal_error_rejected_before_workload(self):
        old = sample()
        old["csb"][0]["engines"][4]["error"] = 4
        self.assertIn("inactive-engine-error", probe.preflight(old))

    def test_worker_stops_on_first_cycle_scheduler_error(self):
        old = sample()
        new = copy.deepcopy(old)
        new["csb"][0]["engines"][0]["error"] = 4
        new["csb"][0]["engines"][0]["consumed"] += 1
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            probe.checkpoint.checkpoint(root / "scheduler-before.json", old)
            with mock.patch.object(probe.time, "monotonic", return_value=0), \
                    mock.patch.object(probe, "command", side_effect=["verified", AssertionError("second cycle started")]) as command, \
                    mock.patch.object(probe, "verified", return_value=True), \
                    mock.patch.object(probe, "snapshot", return_value=new):
                self.assertEqual(probe.worker("probe", "0x123", 180, root), 1)
                command.assert_called_once()
            report = probe.json.loads((root / "scheduler-live.json").read_text())
            self.assertEqual(report["cycles"], 1)
            self.assertIn("engine-0-error", report["findings"])
            cycle = probe.json.loads((root / "cycle-live.json").read_text())
            self.assertEqual(cycle, {"cycle": 1, "state": "running", "elapsed_seconds": 0})

    def test_worker_rejects_zero_completed_cycles(self):
        with mock.patch.object(probe.time, "monotonic", side_effect=[0, 180]), \
                mock.patch.object(probe, "command") as command:
            self.assertEqual(probe.worker("probe", "0x123", 180), 1)
            command.assert_not_called()

    def test_worker_accepts_verified_nonempty_workload(self):
        with mock.patch.object(probe.time, "monotonic", side_effect=[0, 0, 0, 1, 180]), \
                mock.patch.object(probe, "command", return_value="verified") as command, \
                mock.patch.object(probe, "verified", return_value=True):
            self.assertEqual(probe.worker("probe", "0x123", 180), 0)
            command.assert_called_once()

    def test_worker_preserves_failed_probe_output(self):
        error = probe.subprocess.CalledProcessError(1, ["probe"], output="render failed\n")
        with mock.patch.object(probe, "command", side_effect=error), contextlib.redirect_stdout(io.StringIO()) as log:
            with self.assertRaises(probe.subprocess.CalledProcessError):
                probe.worker("probe", "0x123", 180)
        self.assertIn("render failed", log.getvalue())

    def test_cli_normalizes_registry(self):
        with mock.patch.object(sys, "argv", ["probe", "worker", "--probe", "probe", "--registry-id", "0x0123"]), \
                mock.patch.object(probe, "worker", return_value=0) as worker:
            self.assertEqual(probe.main(), 0)
            self.assertEqual(worker.call_args.args[1], "0x123")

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
