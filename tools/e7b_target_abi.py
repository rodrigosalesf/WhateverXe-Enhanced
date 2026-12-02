"""Read-only symbol audit of the pinned CI candidate against local Intel Tahoe KC."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zipfile

CANDIDATE = '9f237804f31630ad46905520af059bddc0fa4274'
ARTIFACT_SHA256 = 'e84ae80f548c91cba31f2ec66e1988b6b90ac4b10a30f3e84891a20569b31025'
KCABI_PINS = {'kcfile.py': '5d31e8a73e5cb175851e7407529456f223683589',
              'linkcheck.py': '5712ae422c42f73d37b2708a6c4b6cadab5412e8'}
DECLARED = {'com.apple.driver.AppleACPIPlatform', 'com.apple.iokit.IOPCIFamily',
            'com.apple.kpi.bsd', 'com.apple.kpi.iokit', 'com.apple.kpi.libkern',
            'com.apple.kpi.mach', 'com.apple.kpi.unsupported'}
GLUE = {'_kmod_info', '__realmain', '__antimain', '__kext_apple_cc',
        '_KextBuild', '__start', '__stop'}


def inspect_symbols(undefined_text, defined_text):
    return (set(re.findall(r'\(undefined\) external (\S+)', undefined_text)),
            set(re.findall(r'\) external (\S+)', defined_text)))


def evaluate_symbols(undefined, defined, exports):
    missing = sorted(undefined - exports.keys())
    undeclared = {s: exports[s] for s in sorted(undefined & exports.keys())
                  if exports[s] not in DECLARED and exports[s] != 'kernel'
                  and not exports[s].startswith('com.apple.kernel')}
    shadow = sorted((defined & exports.keys()) - GLUE)
    blocked = not undefined or not defined or not exports or bool(missing or undeclared or shadow)
    return {'status': 'BLOCKED' if blocked else 'SYMBOL_CANDIDATE_ONLY',
            'undefined_count': len(undefined), 'defined_count': len(defined),
            'missing': missing, 'undeclared': undeclared, 'shadow': shadow,
            'public_kpi_verified': False, 'load_authorized': False,
            'hardware_verified': False}


def artifact_symbols(path):
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError('unexpected artifact size')
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != ARTIFACT_SHA256:
        raise ValueError('CI artifact digest mismatch')
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        def read(name):
            entries = [e for e in z.infolist() if Path(e.filename).name == name]
            if len(entries) != 1 or entries[0].file_size > 4 * 1024 * 1024:
                raise ValueError('missing, ambiguous or oversized inventory')
            return z.read(entries[0]).decode('utf-8')
        undefined, defined = inspect_symbols(read('final-undefined.txt'), read('final-defined.txt'))
    if (len(undefined), len(defined)) != (441, 5274):
        raise ValueError('unexpected symbol inventory counts')
    return undefined, defined


def capture(*args):
    return subprocess.run(args, check=True, capture_output=True, timeout=30).stdout.decode().strip()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('artifact', type=Path)
    p.add_argument('kcabi_dir', type=Path)
    a = p.parse_args()
    try:
        arch = capture('/usr/bin/uname', '-m')
        version = capture('/usr/bin/sw_vers', '-productVersion')
        build = capture('/usr/bin/sw_vers', '-buildVersion')
        kernel = capture('/usr/bin/uname', '-r')
        if arch != 'x86_64' or not re.fullmatch(r'26(?:\.\d+){1,2}', version) or not kernel.startswith('25.'):
            raise ValueError('not an Intel Tahoe target')
        undefined, defined = artifact_symbols(a.artifact)
        kcpath = '/System/Library/KernelCollections/BootKernelExtensions.kc'
        with open(kcpath, 'rb') as f:
            magic, cpu, _, kind = struct.unpack('<IIII', f.read(16))
        if (magic, cpu, kind) != (0xfeedfacf, 0x01000007, 0xc):
            raise ValueError('not an x86_64 Mach-O fileset')
        # Import only the two exact reviewed ISC-licensed files, in a fresh directory.
        with tempfile.TemporaryDirectory(prefix='wex-kcabi-') as tmp:
            for name, digest in KCABI_PINS.items():
                data = (a.kcabi_dir / name).read_bytes()
                blob = hashlib.sha1(b'blob %d\0' % len(data) + data).hexdigest()
                if blob != digest:
                    raise ValueError('unreviewed KCABI source')
                (Path(tmp) / name).write_bytes(data)
            sys.dont_write_bytecode = True
            sys.path.insert(0, tmp)
            from kcfile import KC  # noqa: E402
            from linkcheck import exported  # noqa: E402
            kc = KC(kcpath)
            result = evaluate_symbols(undefined, defined, exported(kc))
            result['kc_sha256'] = kc.sha256()
            kc.d.close()
            kc._f.close()
        result.update(candidate=CANDIDATE, artifact_sha256=ARTIFACT_SHA256,
                      architecture=arch, os_version=version, os_build=build, kernel_release=kernel)
    except (OSError, ValueError, RuntimeError, IndexError, struct.error, zipfile.BadZipFile,
            subprocess.SubprocessError) as exc:
        result = {'status': 'BLOCKED', 'error_type': type(exc).__name__,
                  'public_kpi_verified': False, 'load_authorized': False, 'hardware_verified': False}
    print(json.dumps(result, indent=2, sort_keys=True))
    return 1 if result['status'] == 'BLOCKED' else 0


if __name__ == '__main__':
    sys.exit(main())
