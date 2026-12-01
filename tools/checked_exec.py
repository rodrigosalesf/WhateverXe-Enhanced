"""Narrow launch policy for E6 qualification and two host URB replays.

The checkout, OS toolchain and inherited CI environment remain trusted inputs.
This is not a sandbox against code running as the same user.
"""
import math
import os
import shutil
import stat
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SubprocessError = subprocess.SubprocessError
PROBES = frozenset(("e6_color_profile", "e6_color_benchmark"))
IOREG_KEYS = frozenset(("TGLPanelDepthLast", "TGLRetainedDepthLast",
                       "WEXE6SpatialPlan", "WEXE6Display13Observed", "WEXE6RoundingPlan",
                       "WEXE6RoundingObserved", "WEXE6ExperimentPlan", "WEXE6ExperimentObserved",
                       "IODisplayEDID", "TGLWEGPort0DDCBase", "TGLWEGPort1DDCBase")) | frozenset(
    f"N97FB{kind}Pipe{pipe}{suffix}" for pipe in range(3)
    for kind, suffix in (("PreGamma", "UploadLast"), ("GammaUpload", "DataLast")))
SYSTEM_COMMANDS = frozenset((('/usr/bin/kmutil', 'showloaded'),
                             ('/usr/sbin/sysctl', '-n', 'kern.bootargs'),
                             ('/usr/bin/sw_vers', '-buildVersion')))


def _timeout(value):
    if (type(value) not in (int, float) or not math.isfinite(value) or
            not 0 < value <= 600):
        raise ValueError("invalid subprocess timeout")
    return value


def system(args, timeout=30):
    if not isinstance(args, (list, tuple)) or not args or not all(isinstance(a, str) for a in args):
        raise ValueError("expected command argument list")
    cmd = tuple(args)
    if cmd not in SYSTEM_COMMANDS and not (
            len(cmd) == 7 and cmd[:-1] == ('/usr/sbin/ioreg', '-a', '-r', '-d', '1', '-k')
            and cmd[-1] in IOREG_KEYS):
        raise ValueError("unqualified system operation")
    return subprocess.run(list(cmd), capture_output=True, timeout=_timeout(timeout), check=False, shell=False)


def _private(directory):
    path = Path(directory)
    if path.is_symlink() or not path.is_absolute():
        raise ValueError("expected private absolute directory")
    path = path.resolve(strict=True)
    info = path.stat()
    if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise ValueError("directory must be owned by caller and private")
    return path


def _regular(path, *, executable=False):
    info = path.lstat()
    if (not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or
            info.st_nlink != 1 or info.st_mode & 0o022 or
            (executable and not info.st_mode & stat.S_IXUSR)):
        raise ValueError("unexpected private file type, ownership or mode")
    return path


def find_compiler():
    # Do not use arbitrary PATH entries. Keep argv[0] clang++ even when the
    # qualified installation is a symlink to the versioned clang driver.
    dirs = ('/usr/bin',) if sys.platform == 'darwin' else (
        '/usr/bin', '/usr/local/bin', '/usr/local/swift/usr/bin')
    found = shutil.which('clang++', path=os.pathsep.join(dirs))
    if found is None:
        raise RuntimeError("clang++ unavailable in qualified directories")
    path = Path(found)
    if path.parent not in tuple(map(Path, dirs)) or path.name != 'clang++':
        raise ValueError("unqualified compiler path")
    target = path.resolve(strict=True)
    for item in (path.parent, target, *target.parents):
        info = item.stat()
        if info.st_uid not in (0, os.getuid()) or info.st_mode & 0o022:
            raise ValueError("compiler installation is writable by another principal")
    if not target.is_file() or not os.access(path, os.X_OK):
        raise ValueError("compiler not executable")
    return str(path)


def _build_and_run(command, output, *, timeout, capture_output, check):
    # Each operation owns a fresh private output. Never execute a stale or
    # partially produced binary even if compilation fails after creating it.
    if output.exists() or output.is_symlink():
        raise ValueError("build output already exists")
    try:
        subprocess.run(command, check=True, timeout=120, shell=False, capture_output=capture_output)
        _regular(output, executable=True)
    except BaseException:
        output.unlink(missing_ok=True)
        raise
    return subprocess.run([str(output)], check=check, timeout=_timeout(timeout),
                          shell=False, capture_output=capture_output)


def urb_replay(directory, *, gt2=False):
    path = _private(directory)
    source = _regular(path/'test.cpp')
    output = path/'test'
    includes = [ROOT/'WhateverXe'] + ([ROOT/'tests'] if gt2 else [])
    args = [find_compiler(), *(['-arch', 'x86_64'] if sys.platform == 'darwin' else ['-m64']),
            '-std=c++17', '-O1', '-fsanitize=address,undefined',
            *[f'-I{item}' for item in includes], str(source), '-o', str(output)]
    return _build_and_run(args, output, timeout=120, capture_output=False, check=True)


def swift_probe(name, directory):
    if name not in PROBES:
        raise ValueError("unknown Swift probe")
    path = _private(directory)
    target = path/name
    args = ['/usr/bin/xcrun', 'swiftc', '-swift-version', '5',
            str(ROOT/'tools'/(name+'.swift')), '-o', str(target)]
    return _build_and_run(args, target, timeout=90, capture_output=True, check=False)
