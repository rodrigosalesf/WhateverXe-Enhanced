#!/usr/bin/env python3
"""Validate the lab's classification and pipeline controls without a GPU."""
import json
import sys
import tempfile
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
        self.assertEqual(lab.classify("timed-out", None, "", "intelgpu_kbl_gt2r4"), "timeout")
        self.assertEqual(lab.classify(-11, None, "", "intelgpu_kbl_gt2r4"), "crashed")
        for status in (1, 124, 200):
            self.assertEqual(lab.classify(status, None, "", "intelgpu_kbl_gt2r4"), "rejected")

    def test_materialized_receipt_distinguishes_missing_and_invalid_data(self):
        with tempfile.TemporaryDirectory() as temp:
            artifact = Path(temp) / "compute.airp"
            self.assertEqual(lab.airp_receipt(0, []), {"result": "missing-output", "files": []})
            artifact.write_bytes(b"broken")
            invalid = lab.airp_receipt(0, [artifact])
            self.assertEqual(invalid["result"], "unrecognized-output")
            self.assertEqual(invalid["files"][0]["bytes"], 6)
            artifact.write_bytes(b"\x14\0\0\0AIRP" + bytes(80))
            recognized = lab.airp_receipt(0, [artifact])
            self.assertEqual(recognized["result"], "airp-identified")
            self.assertEqual(recognized["files"][0]["bytes"], 88)
            self.assertEqual(recognized["files"][0]["sha256"], lab.sha256(artifact))
            self.assertEqual(lab.airp_receipt("timed-out", [artifact])["result"], "timeout")


if __name__ == "__main__":
    unittest.main()
