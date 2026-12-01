"""Synthetic tests for selected static adapter strings."""
import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from e7_adapter_inventory import inventory, compare_inventory


def image(strings, section=b'__cstring', offset=None):
    raw = b'\0'.join(strings) + b'\0'
    size = 152
    start = 32 + size
    seg = struct.pack('<II16sQQQQiiII', 0x19, size, b'__TEXT', 0, len(raw), start, len(raw), 7, 5, 1, 0)
    sec = struct.pack('<16s16sQQ8I', section, b'__TEXT', 0, len(raw), start if offset is None else offset, 0, 0, 0, 2, 0, 0, 0)
    return struct.pack('<8I', 0xfeedfacf, 0x1000007, 3, 6, 1, size, 0, 0) + seg + sec + raw


class InventoryTests(unittest.TestCase):
    def test_selected_literals_only(self):
        result = inventory(image([b'archive unsupported', b'GPUCompiler', b'unrelated']))
        self.assertEqual(result['__cstring'], ['GPUCompiler', 'archive unsupported'])

    def test_compare(self):
        old = inventory(image([b'archive unsupported']))
        new = inventory(image([b'archive unsupported', b'private descriptor']))
        self.assertEqual(compare_inventory(old, new)['__cstring'], {'sequoia_only': [], 'tahoe_only': ['private descriptor']})

    def test_missing_is_unknown(self):
        self.assertIsNone(compare_inventory({}, {'__cstring': []})['__cstring'])

    def test_bad_range(self):
        with self.assertRaises(ValueError):
            inventory(image([b'archive'], offset=1))

    def test_unrelated_section_ignored(self):
        self.assertEqual(inventory(image([b'archive'], section=b'__text')), {})

    def test_truncated_or_bad_arch(self):
        raw = image([b'archive'])
        for malformed in (raw[:-1], raw[:4] + struct.pack('<I', 0x100000c) + raw[8:]):
            with self.assertRaises(ValueError):
                inventory(malformed)


if __name__ == '__main__':
    unittest.main()
