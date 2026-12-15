#!/usr/bin/env python3
"""Replay production WM preparation while CURCNTR still holds the old size."""
from pathlib import Path
import re, subprocess, tempfile
r=Path(__file__).resolve().parents[1]
s=(r/'WhateverXe/kern_xe.cpp').read_text()
body=re.search(r'static uint64_t display13BasePipePixelHz\(.*?\n\}',s,re.S).group()
binding=re.search(r'static bool display13FBAssociations\(.*?\n\}',s,re.S).group()
binding+='\n'+re.search(r'static TGLFBBinding::Readout adlnInspectPathBinding\(.*?\n\}',s,re.S).group()
body+='\n'+re.search(r'void XE::adlnWMSetup\(.*?\n\}',s,re.S).group()
body+='\n'+re.search(r'void XE::adlnWMEnable\(.*?\n\}',s,re.S).group()
for method in ('adlnVerifyWMLatch','display13WMArmUpdate'):
    body+='\n'+re.search(r'(?:void|Display13WM::Latch) XE::'+method+r'\(.*?\n\}',s,re.S).group()
code=(r/'tests/display13_cursor_resize_fixture.cpp').read_text().replace('// PRODUCTION_SETUP',body).replace('// PRODUCTION_BINDING',binding)
with tempfile.TemporaryDirectory(prefix='cursor-resize-') as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 for mode in ('normal','ndebug'):
  binary=p/mode
  subprocess.run(['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined',*(['-DNDEBUG'] if mode=='ndebug' else []),'-I'+str(r/'WhateverXe'),'-I'+str(r/'tests'),str(p/'test.cpp'),'-o',str(binary)],check=True)
  subprocess.run([str(binary)],check=True)
