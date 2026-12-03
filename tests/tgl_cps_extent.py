#!/usr/bin/env python3
"""Exercise the extracted CPS preparation contract with bounded host buffers."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'WhateverXe/kern_xe.cpp').read_text()
start = source.index('static bool tglCPSPrepare(void *owner) {')
end = source.index('\n}', start) + 2
prepare = source[start:end] + '\n'
with tempfile.TemporaryDirectory(prefix='wex-cps-extent-') as directory:
    out = Path(directory)
    (out / 'prepare.inc').write_text(prepare)
    for flags in (['-O0'], ['-O2', '-DNDEBUG'],
                  ['-O1', '-DNDEBUG', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer']):
        exe = out / 'test'
        subprocess.run(['clang++', '-std=c++17', *flags, '-Wall', '-Wextra', '-Werror',
                        '-I' + str(out), '-I' + str(root / 'WhateverXe'),
                        '-I' + str(root / 'tests'), '-x', 'c++',
                        str(root / 'tests/tgl_cps_extent_fixture.inc'), '-o', str(exe)],
                       check=True, timeout=60)
        subprocess.run([str(exe)], check=True, timeout=15)
print('PASS CPS reported allocation extent, untouched rejected storage, release and publication (host-only)')
