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
