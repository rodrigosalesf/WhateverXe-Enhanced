#!/usr/bin/env python3
"""Verify the campaign preserves completed, signaled and timed-out probes."""
import json
import os
import subprocess
import time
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

    def test_sigterm_reaps_child_and_records_cancellation(self):
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            probe = folder / "probe"
            probe.write_text("#!/bin/sh\nexec sleep 20\n")
            probe.chmod(0o700)
            log = folder / "journal"
            command = [sys.executable, str(Path(guard.__file__)), str(log), str(folder),
                       str(probe), "0x123456789"]
            with subprocess.Popen(command, stderr=subprocess.DEVNULL) as process:
                end = time.monotonic() + 4
                child = None
                while time.monotonic() < end and process.poll() is None:
                    if log.exists():
                        for line in log.read_text().splitlines():
                            try:
                                row = json.loads(line)
                            except json.JSONDecodeError:
                                continue
                            if row.get("event") == "started":
                                child = row["pid"]
                    if child:
                        break
                    time.sleep(0.02)
                try:
                    self.assertIsNotNone(child)
                    process.terminate()
                    self.assertEqual(process.wait(timeout=3), 1)
                    rows = [json.loads(line) for line in log.read_text().splitlines()]
                    self.assertEqual([r["event"] for r in rows][-2:], ["interrupted", "stopped"])
                    with self.assertRaises(ProcessLookupError):
                        os.kill(child, 0)
                    self.assertFalse((folder / "adapter-read.txt").exists())
                finally:
                    if child:
                        try:
                            os.killpg(child, 9)
                        except ProcessLookupError:
                            pass
                    if process.poll() is None:
                        process.kill()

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
