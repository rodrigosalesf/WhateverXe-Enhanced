#!/usr/bin/env python3
"""Package the OpenCore plugin and symbols; the graphics stack is supplied by WhateverXe Graphics."""
import argparse
import hashlib
import json
import plistlib
import re
import shutil
import subprocess
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
XCRUN = "/usr/bin/xcrun"


def run(*args):
    return subprocess.check_output([str(x) for x in args], cwd=ROOT, text=True).strip()


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--configuration', choices=['DEBUG', 'RELEASE'], required=True)
    parser.add_argument('--output', type=Path, default=ROOT / 'build/dist')
    parser.add_argument('--tag', default='')
    args = parser.parse_args()
    build, output = args.build.resolve(), args.output.resolve()
    manifest = json.loads((build / 'build-manifest.json').read_text())['WhateverXe']
    source = build / 'WhateverXe.kext'
    source_symbols = build / 'WhateverXe.kext.dSYM'
    if source.is_symlink() or source_symbols.is_symlink():
        raise ValueError('unexpected packaging symlink')
    source_exe = source / 'Contents/MacOS/WhateverXe'
    source_info = (source / 'Contents/Info.plist').read_bytes()
    info = plistlib.loads(source_info)
    version = info['CFBundleVersion']
    if not isinstance(version, str) or not re.fullmatch(r'\d+\.\d+\.\d+', version):
        raise ValueError('invalid version')
    if info['CFBundleIdentifier'] != 'org.b00t0x.WhateverXe':
        raise ValueError('unexpected bundle identifier')
    if (manifest['version'] != version or manifest['configuration'] != args.configuration
            or sha(source_exe) != manifest['sha256']):
        raise ValueError('build manifest mismatch')
    allowed_tags = {version}
    if version == '0.8.6':
        allowed_tags.update({'0.8.6-enhanced-e5', '0.8.6-enhanced-e5.1'})
    if args.tag and args.tag.removeprefix('v') not in allowed_tags:
        raise ValueError('tag/version mismatch')
    output.mkdir(parents=True, exist_ok=True)
    archive = output / f'WhateverXe-{version}-{args.configuration}.zip'
    with tempfile.TemporaryDirectory(prefix='.wex-package-', dir=output) as temporary:
        stage = Path(temporary) / 'payload'
        stage.mkdir()
        bundle = stage / source.name
        shutil.copytree(source, bundle, symlinks=True)
        exe = bundle / 'Contents/MacOS/WhateverXe'
        symbols = stage / source_symbols.name
        shutil.copytree(source_symbols, symbols, symlinks=True)
        if any(path.is_symlink() for path in stage.rglob('*')):
            raise ValueError('unexpected packaging symlink')
        # The build directory may be updated while its files are being copied.
        # Check the private copies that will be stripped and packaged.
        if ((bundle / 'Contents/Info.plist').read_bytes() != source_info
                or sha(exe) != manifest['sha256']):
            raise ValueError('staged build manifest mismatch')
        if run(XCRUN, 'lipo', '-archs', exe) != 'x86_64':
            raise ValueError('unexpected kext architecture')
        dwarf = symbols / 'Contents/Resources/DWARF/WhateverXe'
        if 'DW_TAG_compile_unit' not in run(XCRUN, 'dwarfdump', '--debug-info', dwarf):
            raise ValueError('missing DWARF information')
        for relocation in symbols.rglob('*.yml'):
            text = relocation.read_text()
            text = re.sub(r'(?m)^binary-path:.*$',
                          "binary-path: 'WhateverXe.kext/Contents/MacOS/WhateverXe'", text)
            relocation.write_text(text)
        # Keep symbols in dSYM and remove linker object-path records from the kext.
        run(XCRUN, 'strip', '-S', exe)
        if args.configuration == 'RELEASE':
            run(XCRUN, 'strip', '-x', exe)
        uuid_pattern = r'UUID: ([A-F0-9-]+)'
        match = re.search(uuid_pattern, run(XCRUN, 'dwarfdump', '--uuid', exe))
        if match is None:
            raise ValueError('missing kext UUID')
        macho_uuid = match[1]
        if macho_uuid not in re.findall(uuid_pattern, run(XCRUN, 'dwarfdump', '--uuid', symbols)):
            raise ValueError('symbol UUID mismatch')
        # Neither local account paths nor Apple driver inputs belong in release assets.
        for path in stage.rglob('*'):
            if path.is_file():
                data = path.read_bytes()
                if b'/Users/' in data or b'/home/' in data:
                    raise ValueError('build-machine path in artifact')
        staged_archive = Path(temporary) / archive.name
        with zipfile.ZipFile(staged_archive, 'w', compression=zipfile.ZIP_DEFLATED) as package:
            for path in sorted(stage.rglob('*')):
                if path.is_file():
                    package.write(path, path.relative_to(stage))
        with zipfile.ZipFile(staged_archive) as package:
            if package.testzip() is not None:
                raise ValueError('invalid archive member checksum')
            if {name.split('/')[0] for name in package.namelist()} != {
                'WhateverXe.kext', 'WhateverXe.kext.dSYM'
            }:
                raise ValueError('unexpected archive contents')
        archive_digest = sha(staged_archive)
        staged_archive.replace(archive)
    print(json.dumps({'archive': archive.name, 'sha256': archive_digest, 'uuid': macho_uuid}))


if __name__ == '__main__':
    main()
