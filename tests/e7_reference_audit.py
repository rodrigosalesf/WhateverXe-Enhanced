"""Synthetic reference receipt tests; no network or donor execution."""
import hashlib
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from e7_reference_audit import FILES, PIN, git_blob, receipt


class ReferenceTests(unittest.TestCase):
    def test_blob_identity(self):
        self.assertEqual(git_blob(b'hello\n'), 'ce013625030ba8dba906f756967f9e9ca394464a')

    def test_literal_only(self):
        image = struct.pack('<8I', 0xfeedfacf, 0x1000007, 3, 8, 0, 0, 0, 0)
        image += b'newBinaryArchiveWithDescriptor:error:\0supportsDynamicLibrariesX\0'
        observed = receipt(image, git_blob(image))
        self.assertEqual(observed['literal_tokens_present'], ['newBinaryArchiveWithDescriptor:error:'])
        self.assertFalse(observed['symbol_table_present'])
        self.assertEqual(observed['targeted_external_defined'], [])
        self.assertEqual(observed['sha256'], hashlib.sha256(image).hexdigest())

    def test_pin_mismatch(self):
        with self.assertRaisesRegex(ValueError, 'pinned binary mismatch'):
            receipt(b'wrong', '0'*40)

    def test_matched_invalid_binary(self):
        with self.assertRaises(ValueError):
            receipt(b'not-macho', git_blob(b'not-macho'))

    def test_unique_complete_pins(self):
        self.assertRegex(PIN, r'^[0-9a-f]{40}$')
        self.assertEqual(len(FILES), 7)
        self.assertEqual(len({v[0] for v in FILES.values()}), 7)
        for path, identity in FILES.values():
            self.assertTrue(path.startswith('payloads/'))
            self.assertRegex(identity, r'^[0-9a-f]{40}$')


if __name__ == '__main__':
    unittest.main()
