"""Fingerprint selected file-backed Mach-O sections, without executing code."""
import hashlib
import struct

MAX_SIZE = 64 * 1024 * 1024
TARGETS = ('__text', '__cstring', '__const', '__objc_methname', '__objc_methtype', '__objc_classname')


def section_bytes(data, targets=TARGETS):
    if not 32 <= len(data) <= MAX_SIZE:
        raise ValueError('invalid image size')
    magic, cpu, _, kind, count, size, _, _ = struct.unpack_from('<8I', data)
    end = 32 + size
    if magic != 0xfeedfacf or cpu != 0x1000007 or kind not in (6, 8) or end > len(data) or count > size // 8:
        raise ValueError('invalid Mach-O header')
    cursor = 32
    result = {}
    for _ in range(count):
        if cursor + 8 > end:
            raise ValueError('truncated load command')
        cmd, length = struct.unpack_from('<II', data, cursor)
        if length < 8 or length % 8 or cursor + length > end:
            raise ValueError('invalid load command length')
        if cmd == 0x19:
            if length < 72:
                raise ValueError('truncated segment')
            _, _, name, _, _, fileoff, filesize, _, _, nsects, _ = struct.unpack_from('<II16sQQQQiiII', data, cursor)
            if length != 72 + nsects * 80 or fileoff + filesize > len(data):
                raise ValueError('invalid segment range')
            if name.rstrip(b'\0') == b'__TEXT':
                for i in range(nsects):
                    sect, seg, _, nbytes, off, _, _, _, flags, _, _, _ = struct.unpack_from('<16s16sQQ8I', data, cursor + 72 + i * 80)
                    sect = sect.rstrip(b'\0')
                    if sect not in tuple(t.encode('ascii') for t in targets):
                        continue
                    key = '__TEXT,' + sect.decode('ascii')
                    if (seg.rstrip(b'\0') != b'__TEXT' or key in result or flags & 0xff in (1, 0xc, 0x12)
                            or off < max(end, fileoff) or off + nbytes > fileoff + filesize):
                        raise ValueError('invalid or duplicate selected section')
                    result[key] = data[off:off + nbytes]
        cursor += length
    if cursor != end:
        raise ValueError('load command size mismatch')
    return result


def section_fingerprints(data):
    return {key: {'bytes': len(raw), 'sha256': hashlib.sha256(raw).hexdigest()}
            for key, raw in section_bytes(data).items()}


def compare_sections(left, right):
    return {key: left[key] == right[key] if key in left and key in right else None
            for key in sorted(left.keys() | right.keys())}
