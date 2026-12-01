#!/usr/bin/env python3
"""Read-only comparison of thin little-endian x86_64 Mach-O driver files.

Symbol table observations are not proof of exports, ABI compatibility or GPU support.
No executable loading, code patching, or inference from missing/stripped symbols.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import uuid

MAX_SIZE = 64 * 1024 * 1024
MAX_SYMBOLS = 500000


def span(data, offset, size):
    if offset < 0 or size < 0 or offset > len(data) or size > len(data) - offset:
        raise ValueError('truncated or invalid Mach-O range')
    return data[offset:offset + size]


def cstring(data, offset):
    if not 0 <= offset < len(data):
        raise ValueError('invalid string offset')
    end = data.find(b'\0', offset, min(len(data), offset + 16385))
    if end < 0 or end - offset > 16384:
        raise ValueError('unterminated or oversized string')
    return data[offset:end].decode('utf-8', errors='strict')


def inspect_macho(data):
    if len(data) > MAX_SIZE:
        raise ValueError('image exceeds size limit')
    magic, cpu, _, kind, count, size, _, _ = struct.unpack('<8I', span(data, 0, 32))
    if magic != 0xfeedfacf or cpu != 0x1000007 or kind not in (6, 8):
        raise ValueError('expected thin x86_64 Mach-O dylib or bundle')
    commands = span(data, 32, size)
    if count > size // 8:
        raise ValueError('invalid load command count')
    cursor = 0
    identity = None
    table = None
    dependencies = set()
    for _ in range(count):
        cmd, length = struct.unpack('<II', span(commands, cursor, 8))
        if length < 8 or length % 8:
            raise ValueError('invalid load command size')
        payload = span(commands, cursor, length)
        cursor += length
        if cmd == 27:  # LC_UUID
            if length != 24 or identity is not None:
                raise ValueError('invalid or duplicate UUID')
            identity = str(uuid.UUID(bytes=payload[8:24]))
        elif cmd == 2:  # LC_SYMTAB
            if length != 24 or table is not None:
                raise ValueError('invalid or duplicate symbol table')
            table = struct.unpack_from('<4I', payload, 8)
        elif cmd in (12, 0x80000018, 0x8000001f, 0x20, 0x80000023):
            if length < 24:
                raise ValueError('invalid dylib command')
            name_offset = struct.unpack_from('<I', payload, 8)[0]
            if name_offset < 24:
                raise ValueError('invalid dylib name')
            dependencies.add(cstring(payload, name_offset))
    if cursor != size:
        raise ValueError('load command size mismatch')
    defined, undefined = set(), set()
    if table is not None:
        symoff, nsyms, stroff, strsize = table
        if nsyms > MAX_SYMBOLS or symoff < 32 + size or stroff < 32 + size:
            raise ValueError('invalid symbol table bounds')
        entries = span(data, symoff, nsyms * 16)
        strings = span(data, stroff, strsize)
        if nsyms and (not strings or (symoff < stroff + strsize and stroff < symoff + len(entries))):
            raise ValueError('overlapping or absent string table')
        name_budget = 8 * 1024 * 1024
        for off in range(0, len(entries), 16):
            index, typ, _, _, _ = struct.unpack_from('<IBBHQ', entries, off)
            if typ & 0xe0 or typ & 0x10 or not typ & 1 or index == 0:
                continue
            name = cstring(strings, index)
            name_budget -= len(name.encode("utf-8"))
            if name_budget < 0:
                raise ValueError("symbol name budget exceeded")
            if typ & 0x0e == 0:
                undefined.add(name)
            elif typ & 0x0e in (2, 0x0a, 0x0e):
                defined.add(name)
    return {'sha256': hashlib.sha256(data).hexdigest(), 'bytes': len(data),
            'uuid': identity, 'symbol_table_present': table is not None,
            'external_defined': sorted(defined), 'external_undefined': sorted(undefined),
            'dependencies': sorted(dependencies)}


def compare(donor, reference):
    def differences(key):
        a, b = set(donor[key]), set(reference[key])
        return {'donor_only': sorted(a-b), 'reference_only': sorted(b-a)}
    comparable = donor['symbol_table_present'] and reference['symbol_table_present']
    return {'same_sha256': donor['sha256'] == reference['sha256'],
            'external_defined': differences('external_defined') if comparable else None,
            'external_undefined': differences('external_undefined') if comparable else None,
            'dependencies': differences('dependencies'),
            'scope': 'static-symbol-observation-only; stripped symbols may be absent; not an ABI or feature verdict'}


def read_image(path):
    if not path.is_file():
        raise ValueError('input must be a regular file')
    with path.open('rb') as handle:
        return inspect_macho(handle.read(MAX_SIZE + 1))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('donor', type=Path)
    parser.add_argument('reference', type=Path)
    args = parser.parse_args()
    try:
        donor, reference = read_image(args.donor), read_image(args.reference)
    except (OSError, ValueError, struct.error) as exc:
        parser.exit(2, f'audit rejected: {exc}\n')
    print(json.dumps({'schema': 1, 'donor': donor, 'reference': reference,
                      'comparison': compare(donor, reference)}, indent=2, sort_keys=True))


if __name__ == '__main__':
    main()
