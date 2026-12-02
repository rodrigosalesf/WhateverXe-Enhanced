import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from e7b import adapt, css_version, verify_firmware  # noqa: E402


class GateTests(unittest.TestCase):
    def test_version(self):
        data = bytearray(128)
        data[64:68] = bytes([4, 49, 70, 0])
        self.assertEqual(css_version(data), (70, 49, 4))

    def test_truncated(self):
        with self.assertRaises(ValueError):
            css_version(bytes(127))

    def test_fake_firmware(self):
        with self.assertRaises(ValueError):
            verify_firmware(bytes(347904), "0" * 64)

    def test_source_refusal(self):
        with self.assertRaises(ValueError):
            adapt(b'FWS="mtl_guc_70.bin"\n', "0" * 64)


if __name__ == '__main__':
    unittest.main()
