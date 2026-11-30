#!/usr/bin/env python3
"""Host-only checks for the integrated E6 responsiveness receipt."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import e6_ui_probe as probe


def sample():
    return {"schema": 1, "workload": "windowed-clear-v1",
            "attempts": 4, "submitted": 4, "started_s": 100, "queue_ready_s": 100.01,
            "same_display": True, "command_errors": 0, "refresh_hz": 59.94,
            "refresh": {"numerator": 60000, "denominator": 1001},
            "rows": [{"index": i, "presented_s": 100.1 + i * 1001 / 60000, "gpu_ms": 1}
                     for i in range(4)]}


class ProbeTests(unittest.TestCase):
    def test_fractional_refresh_and_first_frame(self):
        result = probe.analyze(sample())
        self.assertEqual(result["nominal_period_ms"], 16.683333)
        self.assertEqual(result["first_present_ms"], 100)
        self.assertEqual(result["long_gaps"], 0)
        self.assertTrue(result["mode_refresh_consistent"])

    def test_missing_and_zero_not_silent_success(self):
        data = sample()
        data["rows"][1]["presented_s"] = 0
        del data["rows"][2]["presented_s"]
        result = probe.analyze(data)
        self.assertEqual(result["missing_or_zero_presentation"], 2)
        self.assertEqual(result["long_gaps"], 1)

    def test_invalid_capture(self):
        data = sample()
        for key, value in (("same_display", False), ("command_errors", 1), ("attempts", 91)):
            bad = {**data, key: value}
            with self.assertRaises(ValueError):
                probe.analyze(bad)
        bad = copy.deepcopy(data)
        bad["rows"][1]["presented_s"] = 99
        with self.assertRaises(ValueError):
            probe.analyze(bad)
        bad = copy.deepcopy(data)
        bad["rows"][1]["index"] = 0
        with self.assertRaises(ValueError):
            probe.analyze(bad)

    def test_queue_and_clock_contract(self):
        data = sample()
        data.update(max_in_flight=1, peak_in_flight=1, pending_commands=0, admission_skips=0)
        for row in data["rows"]:
            row.update(commit_s=row["presented_s"] - 0.01, prepare_ms=0.2,
                       completed_s=row["presented_s"] - 0.005)
        report = probe.analyze(data)
        self.assertEqual(report["commit_to_present_ms"]["median"], 10)
        self.assertEqual(report["commit_to_completion_callback_ms"]["median"], 5)
        self.assertEqual(report["interval_ms"]["p99"], 16.683334)
        data["peak_in_flight"] = 2
        with self.assertRaises(ValueError):
            probe.analyze(data)

    def test_matched_pair_and_mode_rejection(self):
        data = sample()
        data.update(attempts=90, submitted=90, max_in_flight=0, peak_in_flight=2,
                    pending_commands=0, admission_skips=0, registry_id="123",
                    vendor=123, product=456, width=1920, height=1080)
        data["rows"] = [{"index": i, "presented_s": 100.1 + i * 1001 / 60000}
                        for i in range(90)]
        old = probe.analyze(data)
        new = probe.analyze({**data, "max_in_flight": 2})
        self.assertEqual(probe.compare(old, new)["first_present_delta_ms"], 0)
        self.assertIsNone(probe.compare(old, new)["timing_delta_ms"]["gpu_ms"])
        self.assertEqual(probe.compare(old, new)["frame_pacing"]["candidate_minus_reference"]["p99_interval_ms"], 0)
        for row in data["rows"]:
            row["gpu_ms"] = 1.0
        complete_old = probe.analyze(data)
        for row in data["rows"]:
            row["gpu_ms"] = 0.75
        complete_new = probe.analyze(data)
        self.assertEqual(probe.compare(complete_old, complete_new)["timing_delta_ms"]["gpu_ms"],
                         {"median": -0.25, "p95": -0.25, "p99": -0.25})
        del data["rows"][0]["gpu_ms"]
        self.assertIsNone(probe.compare(complete_old, probe.analyze(data))["timing_delta_ms"]["gpu_ms"])
        with self.assertRaises(ValueError):
            probe.compare(old, probe.analyze({**data, "width": 1280}))

    def test_compare_rejects_incomplete(self):
        result = probe.analyze(sample())
        with self.assertRaises(ValueError):
            probe.compare(result, result)

    def test_unknown_refresh_is_not_60(self):
        data = sample()
        data["refresh"] = {"numerator": 0, "denominator": 0}
        with self.assertRaises(ValueError):
            probe.analyze(data)


if __name__ == "__main__":
    unittest.main()
