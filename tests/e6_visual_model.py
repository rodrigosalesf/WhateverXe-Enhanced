#!/usr/bin/env python3
import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import e6_visual_model as v


class VisualModel(unittest.TestCase):
    def test_endpoints_and_bounds(self):
        for maximum in (255, 1023, 65535):
            for samples in (1, 4, 16):
                self.assertEqual(v.distribution(0, maximum, 63, samples), (0, 1, 0))
                self.assertEqual(v.distribution(maximum, maximum, 63, samples), (63, 63, 0))
                previous = -1
                for code in range(maximum+1):
                    lo, hi, high = v.distribution(code, maximum, 63, samples)
                    self.assertTrue(0 <= lo <= hi <= 63 and 0 <= high <= samples)
                    mean = lo*samples + (hi-lo)*high
                    self.assertGreaterEqual(mean, previous)
                    self.assertLessEqual(2*abs(mean*maximum-code*63*samples), maximum)
                    previous = mean

    def test_invalid_inputs(self):
        for args in ((-1,255,63,4), (256,255,63,4), (1,0,63,4), (1,255,0,4), (1,255,63,0), (True,255,63,4)):
            with self.assertRaises(ValueError):
                v.distribution(*args)

    def test_ramp_plateaus_and_highlights(self):
        report = v.model()
        for row in report["rows"]:
            maximum = (1 << row["source_bits"]) - 1
            samples = row["samples"]
            # Independent integer nearest-level oracle. Target means are
            # indexed in units of 1/samples of one six-bit code.
            levels = [(2 * n * 63 * samples + maximum) // (2 * maximum)
                      for n in range(maximum + 1)]
            runs = [1]
            for left, right in zip(levels, levels[1:]):
                if left == right:
                    runs[-1] += 1
                else:
                    runs.append(1)
            self.assertEqual(row["flat_transitions"], sum(n - 1 for n in runs))
            self.assertEqual(row["longest_flat_run"], max(runs))
            self.assertEqual(row["max_mean_code_step_units"],
                             max(b - a for a, b in zip(levels, levels[1:])))
            self.assertEqual(row["mean_code_step_denominator"], samples)
            self.assertEqual(row["descending_transitions"], 0)
            # Highlight-only reference: explicitly reconstruct ideal light.
            errors = []
            for n in range((7 * maximum + 7) // 8, maximum + 1):
                low, rem = divmod(levels[n], samples)
                high = min(low + 1, 63)
                average = ((samples - rem) * (low / 63) ** 2.2 +
                           rem * (high / 63) ** 2.2) / samples
                errors.append((average - (n / maximum) ** 2.2) ** 2)
            self.assertAlmostEqual(row["highlight_linear_light_rmse"],
                                   (sum(errors) / len(errors)) ** 0.5, places=12)

    def test_report(self):
        report = v.model()
        self.assertEqual(report["status"], "simulation-only")
        self.assertEqual(len(report["rows"]), 9)
        for bits in (8,10,16):
            a,b,c = [r for r in report["rows"] if r["source_bits"] == bits]
            self.assertLess(b["linear_light_rmse"], a["linear_light_rmse"])
            self.assertLess(c["linear_light_rmse"], b["linear_light_rmse"])
            self.assertEqual(a["max_sample_luminance_span"], 0)
            self.assertGreater(c["max_sample_luminance_span"], 0)


if __name__ == "__main__":
    unittest.main()
