import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from e7b import adapt, css_version, verify_firmware  # noqa: E402
from e7b_preflight import evaluate  # noqa: E402
from e7b_target_abi import inspect_symbols, evaluate_symbols  # noqa: E402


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



def pci(children=None, device=b'\xa3\x46\x00\x00'):
    return {'IOObjectClass': 'IOPCIDevice', 'vendor-id': b'\x86\x80\0\0',
            'device-id': device, 'class-code': b'\0\0\x03\0',
            'IORegistryEntryChildren': [] if children is None else children}


class PreflightTests(unittest.TestCase):
    def check(self, nodes=None, loaded='header\n', arch='x86_64', os_version='26.7.3'):
        return evaluate([pci()] if nodes is None else nodes, loaded, arch, os_version)

    def test_clear_is_not_authorization(self):
        r = self.check()
        self.assertEqual(r['status'], 'CANDIDATE_ONLY')
        self.assertFalse(r['load_authorized'])

    def test_driver(self):
        self.assertEqual(self.check(loaded='  1 0 org.example.WhateverXe (1)')['status'], 'BLOCKED')
        self.assertEqual(self.check(nodes=[pci([{'IOObjectClass': 'AppleIntelFramebuffer'}])])['status'], 'BLOCKED')

    def test_unknown_or_duplicate(self):
        for nodes in ([], [pci(), pci()], [pci(device=b'\xa6\x46\0\0')], [pci([{}])]):
            self.assertEqual(self.check(nodes=nodes)['status'], 'BLOCKED')

    def test_wrong_host(self):
        self.assertEqual(self.check(arch='arm64')['status'], 'BLOCKED')
        self.assertEqual(self.check(os_version='15.8')['status'], 'BLOCKED')

    def test_malformed(self):
        self.assertEqual(self.check(nodes=[pci(children='bad')])['status'], 'BLOCKED')
        self.assertEqual(self.check(loaded='')['status'], 'BLOCKED')


class TargetABITests(unittest.TestCase):
    def test_nm(self):
        self.assertEqual(
            inspect_symbols(' (undefined) external _foo\n',
                            '00000001 (__TEXT,__text) external _bar\n'),
            ({'_foo'}, {'_bar'}))

    def test_missing_and_shadow(self):
        r = evaluate_symbols({'_foo', '_lost'}, {'_bar', '_kmod_info'},
                             {'_foo': 'com.apple.kernel', '_bar': 'com.apple.kernel',
                              '_kmod_info': 'com.apple.kernel'})
        self.assertEqual(r['missing'], ['_lost'])
        self.assertEqual(r['shadow'], ['_bar'])
        self.assertEqual(r['status'], 'BLOCKED')

    def test_owner(self):
        r = evaluate_symbols({'_foo'}, {'_bar'}, {'_foo': 'com.example.other'})
        self.assertEqual(r['undeclared'], {'_foo': 'com.example.other'})
        self.assertEqual(r['status'], 'BLOCKED')

    def test_pass_never_authorizes(self):
        r = evaluate_symbols({'_foo'}, {'_bar'}, {'_foo': 'com.apple.kernel'})
        self.assertEqual(r['status'], 'SYMBOL_CANDIDATE_ONLY')
        self.assertFalse(r['load_authorized'])
        self.assertFalse(r['public_kpi_verified'])

    def test_empty(self):
        for a, b in [(set(), {'_bar'}), ({'_foo'}, set())]:
            self.assertEqual(evaluate_symbols(a, b, {'_foo': 'com.apple.kernel'})['status'],
                             'BLOCKED')


if __name__ == '__main__':
    unittest.main()
