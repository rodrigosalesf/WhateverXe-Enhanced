#!/usr/bin/env python3
"""Extract the actual GGTT observation storage and both publishers for host replay."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'WhateverXe/kern_xe.cpp').read_text()
start = source.index('struct TGLHostRecord {')
end = source.index('} tglHost;', start) + len('} tglHost;')
records = source[start:end]
fb_start = source.index("volatile uint32_t tglFBIRQCount[7] {};")
fb_end = source.index(" tglFBIRQ[7][16];", fb_start) + len(" tglFBIRQ[7][16];")
records += "\n" + source[fb_start:fb_end]

def function(signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]

start = source.index('bool tglIRQLiveRecord(')
end = source.index('\n}', source.index('bool tglIRQLiveSerialize(', start)) + 2
publishers = source[start:end] + '\n' + function('void tglFBIRQPublish() {') + '\n' + function('void tglHostPublish() {')
with tempfile.TemporaryDirectory(prefix='wex-ggtt-storage-') as directory:
    out = Path(directory)
    (out / 'records.inc').write_text(records + '\n')
    (out / 'publishers.inc').write_text(publishers + '\n')
    for flags in (['-O0'], ['-O2', '-DNDEBUG'],
                  ['-O1', '-DNDEBUG', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']):
        exe = out / 'test'
        subprocess.run(['clang++', '-std=c++17', *flags, '-I' + str(out),
                        '-I' + str(root / 'tests'), '-x', 'c++',
                        str(root / 'tests/tgl_host_map_storage_fixture.inc'), '-o', str(exe)],
                       check=True, timeout=60)
        subprocess.run([str(exe)], check=True, timeout=15)
print('PASS compact GGTT history, unchanged live and startup publication (host-only)')
