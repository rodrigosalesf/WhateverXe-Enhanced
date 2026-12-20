import json
import math
from pathlib import Path
import random
import sys
import unittest

from flow_reference import Plane, estimate, interpolate, scene_cut


def translated_triplet(dx, dy):
    rng = random.Random(46)
    width, height, pad = 48, 40, 16
    canvas = Plane(width + pad * 2, height + pad * 2,
                   bytes(rng.randrange(256) for _ in range((width + pad * 2) * (height + pad * 2))))
    return [Plane(width, height, bytes(
        canvas.at(x + pad - step * dx, y + pad - step * dy)
        for y in range(height) for x in range(width)
    )) for step in (0, 1, 2)]


def error(expected, actual, border=10):
    values = [(expected.at(x, y) - actual.at(x, y)) ** 2
              for y in range(border, expected.height - border)
              for x in range(border, expected.width - border)]
    return sum(values) / len(values)


class FlowTests(unittest.TestCase):
    evidence = []

    def test_translation_midpoint(self):
        for dx, dy in ((2, 0), (2, 2), (-2, 2)):
            with self.subTest(dx=dx, dy=dy):
                a, truth, b = translated_triplet(dx, dy)
                fwd, rev = estimate(a, b), estimate(b, a)
                center = (a.width // 2, a.height // 2)
                self.assertEqual((fwd.at(*center).dx, fwd.at(*center).dy), (2 * dx, 2 * dy))
                self.assertEqual((rev.at(*center).dx, rev.at(*center).dy), (-2 * dx, -2 * dy))
                self.assertFalse(scene_cut(fwd, rev))
                generated = interpolate(a, b, fwd, rev, 0.5)
                blended = Plane(a.width, a.height, bytes((x + y + 1) // 2 for x, y in zip(a.pixels, b.pixels)))
                flow_mse, blend_mse = error(truth, generated), error(truth, blended)
                self.assertEqual(flow_mse, 0)
                self.assertGreater(blend_mse, 100)
                self.evidence.append({
                    "case": "integer_translation", "dx": dx, "dy": dy, "border_excluded": 10,
                    "flow_mse": flow_mse, "blend_mse": blend_mse,
                    "flow_psnr_db": None, "blend_psnr_db": 10 * math.log10(255 ** 2 / blend_mse),
                })

    def test_cut_and_endpoints(self):
        a = Plane(19, 11, bytes([16]) * 209)
        b = Plane(19, 11, bytes([235]) * 209)
        fwd, rev = estimate(a, b), estimate(b, a)
        self.assertTrue(scene_cut(fwd, rev))
        for time, expected in ((0, a), (0.49, a), (0.5, b), (1, b)):
            self.assertEqual(interpolate(a, b, fwd, rev, time), expected)
        self.assertEqual(fwd.at(18, 10).confidence, 0)

    def test_small_odd_static_and_invalid(self):
        a = Plane(1, 3, bytes([32, 48, 128]))
        field = estimate(a, a)
        self.assertEqual(interpolate(a, a, field, field, 0.25), a)
        with self.assertRaises(ValueError):
            estimate(a, Plane(3, 1, bytes(3)))
        with self.assertRaises(ValueError):
            interpolate(a, a, field, field, float("nan"))


if __name__ == "__main__":
    report = sys.argv.pop() if len(sys.argv) == 2 else None
    result = unittest.main(exit=False).result
    if result.wasSuccessful() and report:
        Path(report).write_text(json.dumps(FlowTests.evidence, indent=2) + "\n")
    sys.exit(not result.wasSuccessful())
