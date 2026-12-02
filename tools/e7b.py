"""Prepare an ADL-P-only external linker candidate, never execute it."""
import argparse
import hashlib
import json
from pathlib import Path

LINK_BLOB = 'f18f5542cfba284be88e07fe384c313f0b0dfdd0'
FIRMWARE = 'adlp_guc_70.bin'
FIRMWARE_SHA256 = 'b7a800cbdcdf687e7b1c81f3316d040ab75fa3e5c698ebc356f077af17462ef8'


def git_blob(data):
    return hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()


def css_version(data):
    if len(data) < 128:
        raise ValueError('truncated CSS header')
    return tuple(reversed(data[64:67]))


def verify_firmware(data, expected_sha256):
    digest = hashlib.sha256(data).hexdigest()
    if (len(data) != 347904 or css_version(data) != (70, 49, 4)
            or digest != FIRMWARE_SHA256 or digest != expected_sha256):
        raise ValueError("firmware identity mismatch")
    return digest


def adapt(data, firmware_digest):
    if len(firmware_digest) != 64 or any(c not in '0123456789abcdef' for c in firmware_digest):
        raise ValueError('invalid firmware SHA-256')
    if git_blob(data) != LINK_BLOB:
        raise ValueError('unreviewed upstream linker')
    text = data.decode('utf-8')
    if text.count('mtl_guc_70.bin') != 3:
        raise ValueError('unexpected firmware sites')
    text = text.replace('mtl_guc_70.bin', FIRMWARE)
    text = text.replace(
        'FWS="adlp_guc_70.bin"',
        'FWS="adlp_guc_70.bin"\n'
        'test -s "$FW/adlp_guc_70.bin" && test -s "$FW/LICENSE.i915" || exit 1\n'
        'actual=$(shasum -a 256 "$FW/adlp_guc_70.bin")\n'
        'test "${actual%% *}" = "' + firmware_digest + '" || exit 1',
    )
    return text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('linker', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--firmware', required=True, type=Path)
    parser.add_argument('--sha256', required=True)
    args = parser.parse_args()
    firmware_digest = verify_firmware(args.firmware.read_bytes(), args.sha256)
    candidate = adapt(args.linker.read_bytes(), firmware_digest)
    with args.output.open('x', encoding='utf-8') as out:
        out.write(candidate)
    print(json.dumps({'candidate_sha256': hashlib.sha256(candidate.encode()).hexdigest(),
                      'firmware': FIRMWARE, 'firmware_sha256': firmware_digest,
                      'build_authorized': False,
                      'hardware_verified': False}, sort_keys=True))


if __name__ == '__main__':
    main()
