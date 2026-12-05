#!/usr/bin/env python3
"""Registry parsing regression tests for XML and binary documents."""
import plistlib
import struct
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
import plist_safe


class PlistSafe(unittest.TestCase):
    def test_round_trip_formats(self):
        expected = [{"value": b"<!ENTITY x> <!DOCTYPE plist [", "literal": "<!ENTITY"}]
        for fmt in (plistlib.FMT_XML, plistlib.FMT_BINARY):
            self.assertEqual(plist_safe.loads(plistlib.dumps(expected, fmt=fmt)), expected)
        self.assertEqual(plist_safe.loads('<?xml version="1.0" encoding="UTF-16"?><plist><array/></plist>'.encode('utf-16')), [])
        self.assertEqual(plist_safe.loads(b'<?xml version="1.0"?><plist><!-- <!ENTITY x> --><array/></plist>'), [])

    def test_dtd_policy_and_defused_reader(self):
        # Preserve all earlier accepted declaration forms, including HTTPS and no DTD.
        for decl in (b'<!DOCTYPE plist>',
                     b'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "https://www.apple.com/DTDs/PropertyList-1.0.dtd">'):
            self.assertEqual(plist_safe.loads(b'<?xml version="1.0"?>' + decl + b'<plist><array/></plist>'), [])
        for decl in (b'<!DOCTYPE plist []>', b'<!DOCTYPE plist PUBLIC "other" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">'):
            with self.assertRaises(ValueError):
                plist_safe.loads(b'<?xml version="1.0"?>' + decl + b'<plist><array/></plist>')
        from defusedxml.expatreader import DefusedExpatParser
        self.assertTrue(issubclass(plist_safe._PlistReader, DefusedExpatParser))

    def test_dtd_rejection(self):
        for raw in (b'<!DOCTYPE plist [<!ENTITY a "x">]><plist><array/></plist>',
                    b'<?xml version="1.0"?>' + b' '*600 + b'<!DOCTYPE plist [<!ENTITY a SYSTEM "file:///nonexistent">]><plist><array/></plist>',
                    '<!DOCTYPE plist [<!ENTITY a "x">]><plist><array/></plist>'.encode('utf-16'),
                    b'<!DOCTYPE plist SYSTEM "file:///nonexistent"><plist><array/></plist>'):
            with self.assertRaises(ValueError):
                plist_safe.loads(raw)

    def test_malformed_and_limits(self):
        for raw in (b'', b'<plist><array>', b'bplist00', None, 'text',
                    b'<plist>' + b'<array>'*129 + b'</array>'*129 + b'</plist>',
                    b' '* (plist_safe.MAX_BYTES+1)):
            with self.assertRaises(ValueError):
                plist_safe.loads(raw)

    def test_malformed_date_is_normalized_without_private_value(self):
        invalid = b'<plist><date>private-invalid-date</date></plist>'
        with self.assertRaises(plistlib.InvalidFileException) as caught:
            plist_safe.loads(invalid)
        self.assertNotIn('private-invalid-date', str(caught.exception))
        self.assertIsNone(caught.exception.__cause__)
        valid = b'<plist><date>2026-01-01T00:00:00Z</date></plist>'
        self.assertEqual(plist_safe.loads(valid), plistlib.loads(valid))

    def test_binary_offsets_must_point_inside_object_region(self):
        raw = bytearray(plistlib.dumps(["value"], fmt=plistlib.FMT_BINARY))
        offsets, _, _, _, table = struct.unpack('>6xBBQQQ', raw[-32:])
        for bad_offset in (0, table):
            malformed = raw[:]
            malformed[table:table+offsets] = bad_offset.to_bytes(offsets, 'big')
            with self.assertRaises(ValueError):
                plist_safe._binary_preflight(bytes(malformed))

    def test_binary_payload_spans_and_allocation_budget(self):
        raw = bytearray(plistlib.dumps(["abcd", "efgh"], fmt=plistlib.FMT_BINARY))
        offsets, _, _, _, table = struct.unpack('>6xBBQQQ', raw[-32:])
        first = int.from_bytes(raw[table+offsets:table+2*offsets], 'big')
        for target in (first, first+1):
            malformed = raw[:]
            malformed[table+2*offsets:table+3*offsets] = target.to_bytes(offsets, 'big')
            with patch.object(plist_safe.plistlib, 'loads') as decode:
                with self.assertRaises(ValueError):
                    plist_safe.loads(bytes(malformed))
                decode.assert_not_called()
        # A normal shared reference uses one object ID, not overlapping objects.
        shared = ["same", "same"]
        self.assertEqual(plist_safe.loads(plistlib.dumps(shared, fmt=plistlib.FMT_BINARY)), shared)
        oversized = plistlib.dumps("x"*300, fmt=plistlib.FMT_BINARY)
        with patch.object(plist_safe, 'MAX_DECODED_BYTES', 512), patch.object(plist_safe.plistlib, 'loads') as decode:
            with self.assertRaises(ValueError):
                plist_safe.loads(oversized)
            decode.assert_not_called()

    def test_duplicate_dictionary_keys(self):
        xml = (b'<plist><dict><key>enabled</key><false/>'
               b'<key>enabled</key><true/></dict></plist>')
        nested = (b'<plist><array><dict><key>enabled</key><false/>'
                  b'<key>enabled</key><true/></dict></array></plist>')
        # Small binary plist: dictionary marker followed by two key references.
        binary = bytearray(plistlib.dumps({"a": False, "b": True}, fmt=plistlib.FMT_BINARY))
        self.assertEqual(binary[8:11], b'\xd2\x01\x02')
        binary[10] = binary[9]
        for raw in (xml, nested, bytes(binary)):
            with self.subTest(raw=raw), self.assertRaises(plistlib.InvalidFileException):
                plist_safe.loads(raw)
        # The same key in different dictionaries is not a duplicate.
        expected = [{"enabled": False}, {"enabled": True}]
        for fmt in (plistlib.FMT_XML, plistlib.FMT_BINARY):
            self.assertEqual(plist_safe.loads(plistlib.dumps(expected, fmt=fmt)), expected)

    def test_binary_cycle(self):
        cyclic = []
        cyclic.append(cyclic)
        with self.assertRaises(ValueError):
            plist_safe.loads(plistlib.dumps(cyclic, fmt=plistlib.FMT_BINARY))


if __name__ == '__main__':
    unittest.main()
