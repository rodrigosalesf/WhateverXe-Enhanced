import importlib.util
from pathlib import Path
import tempfile
import unittest

MODULE = Path(__file__).resolve().parents[1] / "tools/physical/nga234_state.py"
spec = importlib.util.spec_from_file_location("nga234_state", MODULE)
state = importlib.util.module_from_spec(spec)
spec.loader.exec_module(state)


class StateTest(unittest.TestCase):
    def test_exact_compute_model_and_suffix(self):
        control = b"\x03" + bytes(214) + b"\x01"
        self.assertEqual(state.guard_result(control), "matched-state-template")
        for offset in (4, 127, 214):
            changed = bytearray(control)
            changed[offset] = 0x80
            self.assertEqual(state.guard_result(changed), "unsupported-compute-state")
        self.assertEqual(state.guard_result(control[:-1] + b"\x00"), "unsupported-compute-suffix")

    def test_distinct_render_templates(self):
        vertex = bytes(212) + b"\x01\x00\x00\x01"
        self.assertEqual(state.guard_result(vertex), "matched-state-template")
        fragment = bytearray(vertex)
        fragment[0] = 2
        self.assertEqual(state.guard_result(fragment), "unsupported-fragment-sample-count")
        for samples in (1, 2, 4, 8):
            fragment[104] = samples
            self.assertEqual(state.guard_result(fragment), "matched-state-template")
        fragment[105] = 1
        self.assertEqual(state.guard_result(fragment), "unsupported-fragment-sample-count")
        fragment[0] = 5
        self.assertEqual(state.guard_result(fragment), "unsupported-stage")

    def test_diff_counts_bits_at_different_offsets(self):
        left = b"\x03" + bytes(214) + b"\x01"
        right = bytearray(left)
        right[5] = right[197] = 3
        result = state.compare(left, right)
        self.assertEqual(result["changed_bits"], 4)
        self.assertEqual([entry["offset"] for entry in result["changes"]], [5, 197])

    def test_strict_capture_formats(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "captura"
            control = bytes(216)
            path.write_text(control.hex())
            self.assertEqual(state.load_state(path, "hex"), control)
            for data, encoding in ((bytes(217), "raw"), (b"0x123456: " + control.hex().encode(), "hex")):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    state.load_state(path, encoding)


if __name__ == "__main__":
    unittest.main()
