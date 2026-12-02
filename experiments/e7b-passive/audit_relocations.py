#!/usr/bin/env python3
"""Fail-closed audit of sensitive inherited IOService vtable relocations."""
import re
import struct
import sys
from pathlib import Path

SENSITIVE = re.compile(r'configWrite|mapDeviceMemory|getDeviceMemory|setBusMasterEnable|setMemoryEnable|xg_start|xg_run_stage|xg_drm|i915_|thread_call_|publishResource|CTLFLAG_RW|IOUserClient')
INHERITED = frozenset({
    '__ZN9IOService13newUserClientEP4taskPvjP12OSDictionaryPP12IOUserClient',
    '__ZN9IOService13newUserClientEP4taskPvjPP12IOUserClient',
    '__ZN9IOService15getDeviceMemoryEv',
    '__ZN9IOService20getDeviceMemoryCountEv',
    '__ZN9IOService24getDeviceMemoryWithIndexEj',
    '__ZN9IOService24mapDeviceMemoryWithIndexEjj',
})


def audit(data):
    def read(fmt, off):
        return struct.unpack_from('<' + fmt, data, off)
    def require(ok, message):
        if not ok:
            raise ValueError(message)
    magic, cpu, _, kind, nc, size, _, _ = read('8I', 0)
    require((magic, cpu, kind) == (0xfeedfacf, 0x01000007, 0xb), 'wrong Mach-O kind')
    pos = 32
    tables = {}
    const = None
    base = None
    for _ in range(nc):
        cmd, length = read('II', pos)
        require(length >= 8 and pos + length <= 32 + size <= len(data), 'invalid load command')
        if cmd in (2, 11):
            require(cmd not in tables and length == (24 if cmd == 2 else 80), 'invalid symbol table')
            tables[cmd] = read('6I' if cmd == 2 else '20I', pos)
        elif cmd == 0x19:
            name, vm, _, _, _, _, _, ns, _ = read('16s4Q4I', pos + 8)
            if name.rstrip(b'\0') == b'__TEXT':
                base = vm
            require(length == 72 + 80 * ns, 'invalid sections')
            for i in range(ns):
                sec, seg, addr, span = read('16s16sQQ', pos + 72 + 80*i)
                if sec.rstrip(b'\0') == b'__const' and seg.rstrip(b'\0') == b'__DATA':
                    require(const is None, 'ambiguous const section')
                    const = (addr, addr + span)
        pos += length
    require(pos == 32 + size and base == 0 and const is not None and set(tables) == {2,11}, 'unexpected layout')
    _, _, symoff, nsyms, stroff, strsize = tables[2]
    require(symoff + 16*nsyms <= len(data) and stroff + strsize <= len(data), 'truncated symbol table')
    symbols = []
    for i in range(nsyms):
        ix, typ, _, _, val = read('IBBHQ', symoff + 16*i)
        require(ix < strsize, 'invalid symbol name')
        end = data.find(b'\0', stroff + ix, stroff + strsize)
        require(end >= 0, 'unterminated symbol')
        symbols.append((data[stroff + ix:end].decode('ascii'), typ, val))
    vt = [val for name, typ, val in symbols if name == '__ZTV13WEXE7BPassive' and typ & 0xe == 0xe]
    mt = [val for name, typ, val in symbols if name == '__ZTVN13WEXE7BPassive9MetaClassE' and typ & 0xe == 0xe]
    require(len(vt) == len(mt) == 1 and const[0] <= vt[0] < mt[0] <= const[1], 'unexpected vtable boundaries')
    extrel, count = tables[11][16:18]
    require(extrel + count*8 <= len(data), 'truncated relocation table')
    observed = set()
    offsets = []
    for name, typ, _ in symbols:
        if SENSITIVE.search(name):
            require(name in INHERITED and typ & 0xe == 0, 'forbidden symbol: ' + name)
    for i in range(count):
        address, flags = read('II', extrel + 8*i)
        ix = flags & 0xffffff
        require(ix < nsyms and flags & (1 << 27), 'unexpected external relocation')
        name = symbols[ix][0]
        if name not in INHERITED:
            continue
        require(flags >> 24 == 0x0e and vt[0] <= address <= mt[0]-8 and address % 8 == 0,
                'sensitive relocation outside inherited vtable: ' + name)
        require(name not in observed, 'duplicate sensitive relocation: ' + name)
        observed.add(name)
        offsets.append(extrel + 8*i)
    require(observed == INHERITED, 'incomplete inherited symbol evidence')
    return offsets


def verify_negative_controls(data, offsets):
    # Mutate only the in-memory copy; the real candidate is never changed.
    for offset in offsets:
        bad = bytearray(data)
        struct.pack_into('<I', bad, offset, 0)
        try:
            audit(bad)
        except ValueError as exc:
            if 'outside inherited vtable' not in str(exc):
                raise
        else:
            raise RuntimeError('out-of-vtable negative control accepted')
    try:
        audit(data[:32])
    except (ValueError, struct.error):
        pass
    else:
        raise RuntimeError('truncated Mach-O accepted')


if __name__ == '__main__':
    binary = Path(sys.argv[1]).read_bytes()
    inherited = audit(binary)
    verify_negative_controls(binary, inherited)
    print('E7B_PASSIVE_VTABLE_PASS', len(inherited), 'negative controls passed')
