#!/usr/bin/env python3
"""Validate the lab's classification and pipeline controls without a GPU."""
import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.physical import nga231_translator as lab


class TranslatorContract(unittest.TestCase):
    def test_descriptor_pairs_vary_only_icb(self):
        for stage in ("compute", "color", "depth"):
            with self.subTest(stage=stage):
                control = json.loads((lab.PIPELINES / f"{stage}.mtlp-json").read_text())
                icb = json.loads((lab.PIPELINES / f"{stage}-icb.mtlp-json").read_text())
                pipeline, = control["pipelines"].values()
                self.assertIs(pipeline[0]["support_indirect_command_buffers"], False)
                pipeline[0]["support_indirect_command_buffers"] = True
                self.assertEqual(control, icb)

    def test_matching_native_slice_is_required(self):
        self.assertEqual(lab.classify(0, 0, "intelgpu_kbl_gt2r4", "intelgpu_kbl_gt2r4"), "native-slice")
        self.assertEqual(lab.classify(0, 0, "air64_v28", "intelgpu_kbl_gt2r4"), "wrong-slice")
        self.assertEqual(lab.classify(0, 1, "", "intelgpu_kbl_gt2r4"), "inspection-failed")
        self.assertEqual(lab.classify(124, None, "", "intelgpu_kbl_gt2r4"), "timeout")
        self.assertEqual(lab.classify(-11, None, "", "intelgpu_kbl_gt2r4"), "crashed")
        self.assertEqual(lab.classify(1, None, "", "intelgpu_kbl_gt2r4"), "rejected")


if __name__ == "__main__":
    unittest.main()
