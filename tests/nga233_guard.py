#!/usr/bin/env python3
"""Verify the campaign preserves completed, signaled and timed-out probes."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.physical import nga233_guard as guard


class Stability(unittest.TestCase):
    def test_exit_code_is_separate_from_timeout(self):
        with tempfile.TemporaryDirectory() as name:
            location = Path(name)
            with (location / "journal").open("x+") as journal:
                result = guard.execute(journal, location / "result", [sys.executable, "-c", "raise SystemExit(124)"], 3)
                self.assertEqual(result, 124)
                journal.seek(0)
                rows = [json.loads(line) for line in journal]
            self.assertEqual([r["event"] for r in rows], ["started", "exited"])
            self.assertEqual(rows[-1]["status"], 124)

    def test_duplicate_campaign_for_same_gpu_is_refused(self):
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            with guard.device_lock(0x112233, folder):
                with self.assertRaisesRegex(RuntimeError, "another campaign"):
                    with guard.device_lock(0x112233, folder):
                        self.fail("duplicate campaign acquired the device")
                with guard.device_lock(0x112234, folder):
                    pass
            with guard.device_lock(0x112233, folder):
                pass

    def test_timeout_retains_output_and_stops_before_read(self):
        with tempfile.TemporaryDirectory() as name:
            location = Path(name)
            probe = location / "probe"
            probe.write_text("#!/bin/sh\nprintf 'active\\n'\nif [ \"$2\" = write ]; then sleep 12; fi\n")
            probe.chmod(0o700)
            with (location / "journal").open("x+") as journal:
                with self.assertRaisesRegex(RuntimeError, "campaign stopped"):
                    guard.run_campaign(journal, location, probe, "0x1234", 1)
                journal.seek(0)
                rows = [json.loads(line) for line in journal]
            self.assertEqual([r["event"] for r in rows], ["started", "timed-out"])
            self.assertEqual((location / "adapter-write.txt").read_text(), "active\n")
            self.assertFalse((location / "adapter-read.txt").exists())


if __name__ == "__main__":
    unittest.main()
