"""Compile complete Compat with only kernel/IOKit includes supplied by mocks.

Export asm names and all production function bodies are retained. KMOD's loader
registration is a no-op on the host; actual bundle/link checks remain separate.
"""
from pathlib import Path
import os
import subprocess
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from host_replay_coverage import qualified_gxx


def fixture_directory(directory):
    """Keep instrumented sources and counters after the temporary fixture exits."""
    destination = os.environ.get('WEX_COVERAGE_DIR')
    path = Path(directory)
    if destination:
        path = Path(destination).resolve() / path.name
        path.mkdir(parents=True, exist_ok=False)
    return path


def compile_measured_fixture(cpp, exe, includes):
    """Instrument the real included Compat TU without attributing mock lines to it."""
    compiler = qualified_gxx()
    obj = cpp.with_suffix('.o')
    safe_env = {'PATH': '/usr/bin:/bin', 'LC_ALL': 'C'}
    subprocess.run([compiler, '-std=c++17', '-O0', '-g', '--coverage',
                    '-fprofile-abs-path', *includes, '-c', str(cpp), '-o', str(obj)],
                   cwd=ROOT, env=safe_env, check=True)
    subprocess.run([compiler, '--coverage', str(obj), '-o', str(exe)],
                   cwd=ROOT, env=safe_env, check=True)


def compile_fixture(directory, fixture):
    directory = fixture_directory(directory)
    for name in ['IOKit/IOBufferMemoryDescriptor.h', 'IOKit/IOLib.h',
                 'IOKit/pci/IOPCIDevice.h', 'libkern/c++/OSData.h',
                 'kern/clock.h', 'mach/kmod.h', 'IOKit/IORegistryEntry.h']:
        path = directory/name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('#include "compat_kernel_fixture.hpp"\n')
    cpp, exe = directory/'test.cpp', directory/'test'
    # Execute the accepted pluginStart body and the real Compat consumer.
    # Lilu's shouldLoad policy and OSKext linking remain external boundaries.
    start = (ROOT/'WhateverXe/kern_start.cpp').read_text()
    activation = re.search(r'\[\]\(\) \{.*?\n\t\}', start, re.S)[0]
    cpp.write_text('#include "compat_kernel_fixture.hpp"\n'
                   '#include "kern_graphics_activation.hpp"\n'
                   'static unsigned hostStarts=0;\n'
                   'struct {void init(){++hostStarts;}} host;\n'
                   'void activateFixturePlugin(){('+activation+')();}\n'+fixture)
    includes = ['-I'+str(directory), '-I'+str(ROOT/'tests'), '-I'+str(ROOT),
                '-I'+str(ROOT/'AppleIntelTGLCompat'), '-I'+str(ROOT/'WhateverXe')]
    if os.environ.get('WEX_COVERAGE_DIR'):
        compile_measured_fixture(cpp, exe, includes)
    else:
        subprocess.run(['clang++', '-std=c++17', '-O1', '-g',
                        '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                        *includes, str(cpp), '-o', str(exe)], check=True)
    return exe
