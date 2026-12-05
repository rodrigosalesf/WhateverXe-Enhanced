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
    source_exe = source / 'Contents/MacOS/WhateverXe'
    info = plistlib.loads((source / 'Contents/Info.plist').read_bytes())
    version = info['CFBundleVersion']
    if not re.fullmatch(r'\d+\.\d+\.\d+', version):
        raise ValueError('invalid version')
    if info['CFBundleIdentifier'] != 'org.b00t0x.WhateverXe':
        raise ValueError('unexpected bundle identifier')
    if manifest['version'] != version or manifest['configuration'] != args.configuration:
        raise ValueError('build manifest version or configuration mismatch')
    if sha(source_exe) != manifest['sha256']:
        raise ValueError('build manifest mismatch')
    allowed_tags = {version}
    if version == '0.8.6':
        allowed_tags.update({'0.8.6-enhanced-e5', '0.8.6-enhanced-e5.1'})
    if args.tag and args.tag.removeprefix('v') not in allowed_tags:
        raise ValueError('tag/version mismatch')
    if run('/usr/bin/xcrun', 'lipo', '-archs', source_exe) != 'x86_64':
        raise ValueError('unexpected architecture')
    output.mkdir(parents=True, exist_ok=True)
    archive = output / f'WhateverXe-{version}-{args.configuration}.zip'
    with tempfile.TemporaryDirectory(prefix='wex-package-') as temporary:
        stage = Path(temporary)
        bundle = stage / source.name
        shutil.copytree(source, bundle)
        exe = bundle / 'Contents/MacOS/WhateverXe'
        symbols = stage / 'WhateverXe.kext.dSYM'
        shutil.copytree(build / 'WhateverXe.kext.dSYM', symbols)
        dwarf = symbols / 'Contents/Resources/DWARF/WhateverXe'
        if 'DW_TAG_compile_unit' not in run('/usr/bin/xcrun', 'dwarfdump', '--debug-info', dwarf):
            raise ValueError('missing DWARF information')
        for relocation in symbols.rglob('*.yml'):
            text = relocation.read_text()
            text = re.sub(r'(?m)^binary-path:.*$',
                          "binary-path: 'WhateverXe.kext/Contents/MacOS/WhateverXe'", text)
            relocation.write_text(text)
        # Keep symbols in dSYM and remove linker object-path records from the kext.
        run('/usr/bin/xcrun', 'strip', '-S', exe)
        if args.configuration == 'RELEASE':
            run('/usr/bin/xcrun', 'strip', '-x', exe)
        macho_uuid = re.search(r'UUID: ([A-F0-9-]+)', run('/usr/bin/xcrun', 'dwarfdump', '--uuid', exe)).group(1)
        if macho_uuid not in run('/usr/bin/xcrun', 'dwarfdump', '--uuid', symbols):
            raise ValueError('symbol UUID mismatch')
        # Neither local account paths nor Apple driver inputs belong in release assets.
        for path in stage.rglob('*'):
            if path.is_symlink():
                raise ValueError('unexpected packaging symlink')
            if path.is_file():
                data = path.read_bytes()
                if b'/Users/' in data or b'/home/' in data:
                    raise ValueError('build-machine path in artifact')
        with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as package:
            for path in sorted(stage.rglob('*')):
                if path.is_file():
                    package.write(path, path.relative_to(stage))
        with zipfile.ZipFile(archive) as package:
            if package.testzip() is not None:
                raise ValueError('invalid archive checksum')
            roots = {name.split('/')[0] for name in package.namelist()}
            if roots != {'WhateverXe.kext', 'WhateverXe.kext.dSYM'}:
                raise ValueError('unexpected archive contents')
    print(json.dumps({'archive': archive.name, 'sha256': sha(archive), 'uuid': macho_uuid}))


if __name__ == '__main__':
    main()
