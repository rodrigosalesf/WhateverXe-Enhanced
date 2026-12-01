"""Host-only tests for static section fingerprints."""
import hashlib
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from e7_macho_sections import section_fingerprints, compare_sections


def image(code=b'abc', tail=b'signature', offset=None, flags=0, duplicate=False):
    count = 2 if duplicate else 1
    length = 72 + 80 * count
    start = 32 + length
    section = struct.pack('<16s16sQQ8I', b'__text', b'__TEXT', 0, len(code),
                          start if offset is None else offset, 0, 0, 0, flags, 0, 0, 0)
    segment = struct.pack('<II16sQQQQiiII', 0x19, length, b'__TEXT', 0, len(code),
                          start, len(code), 7, 5, count, 0)
    return struct.pack('<8I', 0xfeedfacf, 0x1000007, 3, 8, 1, length, 0, 0) + segment + section * count + code + tail


class SectionTests(unittest.TestCase):
    def test_code_fingerprint(self):
        self.assertEqual(section_fingerprints(image())['__TEXT,__text'],
                         {'bytes': 3, 'sha256': hashlib.sha256(b'abc').hexdigest()})

    def test_tail_change_is_not_code_change(self):
        self.assertTrue(compare_sections(section_fingerprints(image()),
                         section_fingerprints(image(tail=b'other')))['__TEXT,__text'])

    def test_changed_code(self):
        self.assertFalse(compare_sections(section_fingerprints(image()),
                          section_fingerprints(image(code=b'abd')))['__TEXT,__text'])

    def test_missing_is_unknown(self):
        self.assertIsNone(compare_sections(section_fingerprints(image()), {})['__TEXT,__text'])

    def test_reject_invalid_sections(self):
        for invalid in (image(offset=1), image(offset=100000), image(flags=1), image(duplicate=True)):
            with self.subTest(invalid=invalid[:32]):
                with self.assertRaises(ValueError):
                    section_fingerprints(invalid)

    def test_reject_truncated_or_wrong_architecture(self):
        for invalid in (image()[:100], image()[:4] + struct.pack('<I', 0x100000c) + image()[8:]):
            with self.assertRaises(ValueError):
                section_fingerprints(invalid)


if __name__ == '__main__':
    unittest.main()
