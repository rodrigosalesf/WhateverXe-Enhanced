"""Host-only synthetic Mach-O tests; no Apple binaries or execution."""
import struct
import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from e7_abi_audit import inspect_macho, compare


def image(symbols=(), uuid=b'\x11'*16, dependency=b'/usr/lib/libSystem.B.dylib'):
    strings = b'\0'
    entries = b''
    for name, kind in symbols:
        offset = len(strings)
        strings += name.encode() + b'\0'
        entries += struct.pack('<IBBHQ', offset, kind, 1 if kind & 0xe else 0, 0, 0)
    dep = dependency + b'\0'
    dep += b'\0' * (-(24 + len(dep)) % 8)
    cmd = struct.pack('<6I', 12, 24+len(dep), 24, 0, 0, 0) + dep
    base = 32 + 24 + 24 + len(cmd)
    commands = struct.pack('<II16s', 27, 24, uuid) + cmd + struct.pack('<6I', 2, 24, base, len(symbols), base+len(entries), len(strings))
    return struct.pack('<8I', 0xfeedfacf, 0x1000007, 3, 8, 3, len(commands), 0, 0) + commands + entries + strings


class AuditTests(unittest.TestCase):
    def test_symbols(self):
        a = inspect_macho(image([('_MTLCompilerBuildRequestWithOptions', 0xf), ('_LLVMParseIR', 1), ('_local', 0xe)]))
        self.assertEqual(a['external_defined'], ['_MTLCompilerBuildRequestWithOptions'])
        self.assertEqual(a['external_undefined'], ['_LLVMParseIR'])
        self.assertEqual(a['dependencies'], ['/usr/lib/libSystem.B.dylib'])
        self.assertTrue(a['symbol_table_present'])

    def test_diff(self):
        a = inspect_macho(image([('_old', 0xf), ('_common', 1)]))
        b = inspect_macho(image([('_new', 0xf), ('_common', 1)], b'\x22'*16))
        self.assertEqual(compare(a,b)['external_defined'], {'donor_only':['_old'],'reference_only':['_new']})
        self.assertFalse(compare(a,b)['same_sha256'])

    def test_no_symbol_table(self):
        raw = struct.pack('<8I',0xfeedfacf,0x1000007,3,8,0,0,0,0)
        a = inspect_macho(raw)
        self.assertFalse(a['symbol_table_present'])
        self.assertIsNone(compare(a,inspect_macho(image()))['external_defined'])

    def test_invalid(self):
        raw = image([('_x', 0xf)])
        for invalid in [raw[:31], b'\0'*32, raw[:-1], raw[:36]+struct.pack('<I',0)+raw[40:], raw[:4]+struct.pack('<I',0x100000c)+raw[8:]]:
            with self.subTest(invalid=len(invalid)):
                with self.assertRaises(ValueError):
                    inspect_macho(invalid)

    def test_private_external_is_not_public_export(self):
        a = inspect_macho(image([('_private',0x1f),('_debug',0xe1)]))
        self.assertEqual(a['external_defined'], [])
        self.assertEqual(a['external_undefined'], [])


if __name__ == '__main__':
    unittest.main()
