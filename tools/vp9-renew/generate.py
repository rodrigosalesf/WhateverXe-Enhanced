"""Build a private, offline renewal package for the Acer 1 VP9 driver."""
import argparse
import hashlib
import os
from pathlib import Path
import plistlib
import re
import runpy
import shutil
import subprocess
import tempfile
from datetime import date

HERE = Path(__file__).resolve().parent
LIVE = Path('/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle')
SIGNER = '21588902f0698182c21b14d9623c424eb32595f675ace5b31dc1c3f3b0223ec1'
EXPECTED = {
    'MacOS/AppleIntelTGLGraphicsVADriver': 'ee60d111409c2ede573c603866721f36f08519d5c1d099333c323f26c5870ef7',
    'MacOS/P': '6b553e741a1af8c504f7313ca93bfa45e800f4c406788ebc0d305fcbd9fb434e',
    'MacOS/TGLVA': '65e50c4fd7c01663b98c03487552a7ec7cfa30a0466317a2df94feeb1a374f9e',
    'MacOS/V9': '7335e9dbcaa154dcee80de02b7256a88d530a2effad1c66801cd92da8cb12c34',
    'Info.plist': '3860edc1972450cd364b21c706f3e22bbc9314dc9f03eff51f4bcdccb3abd936',
    'version.plist': '87a7d54c5eaf1782619d3ea7f31887ddbfb3663edb11132c956f4431c8904a3a',
    '_CodeSignature/CodeResources': 'd123464ae9fb954effd0e78d9a34d3ceb592bada4dc0092aacab04bff4219096',
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def run(*cmd, data=None):
    return subprocess.check_output(cmd, input=data)


def fresh_source(folder, original, tmp):
    # Only execute the exact companion shipped in Acer 1, from a private copy.
    pins = {
        'V9': '2e42c027b381b700c9e2e49bc73a199169e7e0dd8ff26e146ef0c6b57d29446e',
        'XeVP9/tools/desvio.py': 'ad3f813ab436f6ebb1ade3ec2e9344ad9e4bd9d9a23cd3a1bd2759521adf8a60',
        'XeVP9/tools/tglva_dep.py': 'ea19a6cd933b4f6e86014aa89c0624ce80d2e671687e753842322b364b590dc6',
        'preparar-vp9.py': '9497eac54ae67f0f0a568fdcb17a23377e5a2e3cd9e900f12506cebef185bad1',
    }
    for filename, expected in pins.items():
        content = (folder/filename).read_bytes()
        if digest(content) != expected:
            raise ValueError('Unexpected Acer 1 companion: ' + filename)
        path = tmp/'helper'/filename
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)
    (tmp/'helper/V9').chmod(0o755)
    helper = runpy.run_path(str(tmp/'helper/preparar-vp9.py'))
    stock = tmp/'stock'/LIVE.name
    resources = {'Info.plist': EXPECTED['Info.plist'], 'version.plist': EXPECTED['version.plist'],
                 '_CodeSignature/CodeResources': 'cb4afc9cf088f9ae2b804ca9de7c1ddb59e6815423cc76d691c783be25b7d5d6'}
    for rel in list(resources) + ['MacOS/' + name for name in helper['STOCK']]:
        target = stock/'Contents'/rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(original/'Contents'/rel, target)
        if rel in resources and digest(target.read_bytes()) != resources[rel]:
            raise ValueError('Unexpected Graphics 0.4.6 metadata')
    helper['check_original'](stock)
    out = tmp/'prepared'
    out.mkdir()
    helper['prepare'](stock, out, '-')
    return out/LIVE.name


def export_fresh(dest, signed, source, package):
    info = plistlib.loads((HERE/'anchor-template.plist').read_bytes())
    anchors = info['IOKitPersonalities'][info['CFBundleIdentifier']]['AMFIAnchorConfig']['Anchors']
    anchors['acer-vp9-local'] = dict(SKID=package['SKID'], SPKI=package['SPKI'], Enabled=True)
    dest.mkdir()
    anchor = dest/'AcerVP9Anchor.kext/Contents'
    anchor.mkdir(parents=True)
    (anchor/'Info.plist').write_bytes(plistlib.dumps(info))
    shutil.copytree(signed, dest/signed.name)
    for name in ('G15VP9.conf', 'G15VP9.modo'):
        shutil.copy(source.parent/name, dest/name)
    for path in dest.rglob('*'):
        path.chmod(0o755 if path.is_dir() or path.parent.name == 'MacOS' else 0o644)
    run('codesign', '--verify', '--strict', '--deep', dest/signed.name)


def generate(signer, dest, tmp, fresh=None, original=LIVE):
    if digest(signer.read_bytes()) != SIGNER:
        raise ValueError('Expected rcodesign 0.29.0, Intel macOS')
    if fresh:
        source = fresh_source(fresh, original, tmp)
    else:
        source = tmp / 'original' / LIVE.name
        for entry in LIVE.rglob('*'):
            if entry.is_symlink():
                raise ValueError('Unexpected symbolic link')
            target = source / entry.relative_to(LIVE)
            if entry.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                shutil.copy(entry, target)
        files = list(source.rglob('*'))
        if any(p.is_symlink() for p in files) or {
            str(p.relative_to(source / 'Contents')): digest(p.read_bytes())
            for p in files if p.is_file()
        } != EXPECTED:
            raise ValueError('Unsupported driver. Expected Acer 1 test signature and Graphics 0.4.6.')
        run('codesign', '--verify', '--deep', '--strict', source)
    profile = HERE / 'profile.cnf'
    today = date.today()
    previous = None
    for name, years, bits, ext in [('root', 30, 4096, 'root_ca'),
                                   ('intermediate', 25, 4096, 'intermediate_ca'),
                                   ('leaf', 20, 2048, 'code_signing')]:
        end = date(today.year + years, today.month, min(today.day, 28) if today.month == 2 else today.day)
        validity = ['-days', str((end - today).days)]
        key, cert, csr = (tmp / (name + suffix) for suffix in ('.key', '.pem', '.csr'))
        run('openssl', 'genpkey', '-algorithm', 'RSA', '-pkeyopt', f'rsa_keygen_bits:{bits}', '-out', key)
        config = tmp / 'current.cnf'
        config.write_text(profile.read_text().replace('[subject]', '[subject]\nCN = WhateverXe Enhanced Local VP9 ' + name))
        request = ['openssl', 'req', '-new', '-sha256', '-key', key, '-config', config,
                   '-subj', '/CN=WhateverXe Enhanced Local VP9 ' + name]
        if previous is None:
            run(*request, '-x509', *validity, '-extensions', ext, '-out', cert)
        else:
            run(*request, '-out', csr)
            run('openssl', 'x509', '-req', '-sha256', *validity, '-in', csr, '-CA', previous[0],
                '-CAkey', previous[1], '-CAcreateserial', '-extfile', profile, '-extensions', ext, '-out', cert)
            previous[1].unlink()
        previous = cert, key
        print(run('openssl', 'x509', '-in', cert, '-noout', '-subject', '-enddate').decode())
    root = tmp / 'root.pem'
    run('openssl', 'verify', '-CAfile', root, '-untrusted', tmp/'intermediate.pem', tmp/'leaf.pem')
    signed = tmp / LIVE.name
    run(signer, 'sign', '-C', '/dev/null', '--timestamp-url', 'none',
        '--pem-file', tmp/'leaf.key', '--pem-file', tmp/'leaf.pem',
        '--pem-file', tmp/'intermediate.pem', '--pem-file', root, source, signed)
    (tmp/'leaf.key').unlink()
    run('codesign', '--verify', '--deep', '--strict', signed)
    pub = run('openssl', 'x509', '-in', root, '-pubkey', '-noout')
    spki = run('openssl', 'pkey', '-pubin', '-outform', 'DER', data=pub)
    text = run('openssl', 'x509', '-in', root, '-text', '-noout').decode()
    skid = bytes.fromhex(re.search(r'Subject Key Identifier:\s*([A-Fa-f0-9:]+)', text)[1].replace(':', ''))
    if len(skid) != 20 or len(spki) != 550:
        raise ValueError('Unexpected anchor')
    package = {'SKID': skid, 'SPKI': spki, 'files': {}}
    for rel, old in EXPECTED.items():
        path = signed/'Contents'/rel
        if rel.startswith('MacOS/'):
            run('codesign', '--verify', '--strict', path)
            run('codesign', '-d', '--extract-certificates=' + str(tmp/'chain'), path)
            for i, name in enumerate(('leaf', 'intermediate', 'root')):
                der = run('openssl', 'x509', '-in', tmp/(name+'.pem'), '-outform', 'DER')
                if (tmp/f'chain{i}').read_bytes() != der:
                    raise ValueError('Wrong signer')
                (tmp/f'chain{i}').unlink()
        a, b = (source/'Contents'/rel).read_bytes(), path.read_bytes()
        chunks = {str(i): b[i:i+256] for i in range(0, len(b), 256) if a[i:i+256] != b[i:i+256]}
        package['files'][rel] = dict(old=old, new=digest(b), size=len(b), chunks=chunks)
    if fresh:
        export_fresh(dest, signed, source, package)
        return
    disk = plistlib.loads(run('/usr/sbin/diskutil', 'info', '-plist', 'disk0s1'))
    if not disk.get('Internal') or disk.get('Content') != 'EFI':
        raise ValueError('Expected internal disk0s1 EFI')
    dest.mkdir()
    patch = plistlib.dumps(package, fmt=plistlib.FMT_BINARY)
    (dest/'renew.bin').write_bytes(patch)
    script = (HERE/'installer.py').read_text().replace('@PATCH_HASH@', digest(patch))
    (dest/'installer.py').write_text(script.replace('@DISK_UUID@', disk['DiskUUID']))
    for name in ('Instalar.command', 'Restaurar.command', 'README.md'):
        shutil.copy2(HERE/name, dest/name)
    print(dest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('rcodesign', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--fresh', type=Path, help='Extracted Acer 1 directory for a new local installation')
    parser.add_argument('--original', type=Path, default=LIVE, help='Stock Graphics 0.4.6 VA bundle for --fresh')
    args = parser.parse_args()
    if os.geteuid() == 0:
        raise SystemExit('Run as a regular user')
    os.umask(0o077)
    os.environ['PATH'] = '/usr/bin:/bin:/usr/sbin:/sbin'
    with tempfile.TemporaryDirectory() as folder:
        generate(args.rcodesign.resolve(), args.output.resolve(), Path(folder), args.fresh, args.original)
