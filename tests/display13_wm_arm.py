#!/usr/bin/env python3
"""Exercise the production arm/flush/retirement transaction with modeled I/O."""

from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'WhateverXe/kern_xe.cpp').read_text()
begin = source.index('void XE::display13WMArmUpdate(')
color = source.index('\n\t// Bounded, read-only color/scanout observation.', begin)
commit = source.index('\n\tif(!owner) {if(mutex)IORecursiveLockUnlock(mutex);return;}', color)
receipts = source.index('\n\trecord[0]=1;', commit)
unlock = source.index('\n\tIOLockUnlock(c.lock);IORecursiveLockUnlock(mutex);', receipts)
publication = source.index('\n    if(pixelsRecorded)', unlock)
# Exercise the transaction and its locks while leaving registry diagnostics out.
transaction = source[begin:color] + source[commit:receipts] + source[unlock:publication] + '\n}'
fixture = Path(__file__).with_name('display13_wm_arm_fixture.cpp').read_text()
with tempfile.TemporaryDirectory(prefix='wex-wm-arm-') as tmp:
    cpp = Path(tmp) / 'fixture.cpp'
    exe = Path(tmp) / 'fixture'
    cpp.write_text(fixture.replace('// PRODUCTION TRANSACTION', transaction))
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-DNDEBUG',
                    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    '-I' + str(root / 'WhateverXe'), '-I' + str(root / 'tests'),
                    str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
