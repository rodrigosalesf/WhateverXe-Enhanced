"""Run the initial eDP decision with an original framebuffer or a bounded comparator."""
from pathlib import Path
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'tools'))
import checked_exec

s = (root / 'WhateverXe/kern_xe.cpp').read_text()
state = s[s.index('enum TGLBootPhase'):s.index('\n}\n',s.index('void endTGLBootMode'))+2]
decision = s[s.index('bool XE::keepTGLBootLink'):s.index('// hwSetMode copies CRTCParams')]
retained = s[s.index('bool XE::wrapTGLRetainedMode'):s.index('// Successful base reads')]
fixture = (root/'tests/tgl_boot_depth_fixture.cpp').read_text()
with tempfile.TemporaryDirectory() as d:
    path = Path(d)
    cpp = path/'fixture.cpp'
    cpp.write_text(fixture.replace('// PRODUCTION_STATE',state).replace('// PRODUCTION_DECISION',decision)
                   .replace('// PRODUCTION_RETAINED',retained))
    args = sys.argv[1:]
    if len(args) > 1:
        raise ValueError("expected at most one framebuffer donor")
    checked_exec.boot_depth_replay(path, args[0] if args else None)
