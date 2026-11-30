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

    def test_unknown_refresh_is_not_60(self):
        data = sample()
        data["refresh"] = {"numerator": 0, "denominator": 0}
        with self.assertRaises(ValueError):
            probe.analyze(data)


if __name__ == "__main__":
    unittest.main()
