"""Apply only the local Acer 1 signature delta. Run through the supplied launchers."""
import ctypes
import hashlib
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
NAME = 'AppleIntelTGLGraphicsVADriver.bundle'
PATCH = '@PATCH_HASH@'
DISK = '@DISK_UUID@'
OLD_ANCHOR = '918e2c396d4d635b8257a3fe78a58444ecdc029c111b713038e8db9d3b5d3c9e'
IDENTITY = 'org.rodrigosalesf.AcerVP9Anchor'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def check(bundle, files, version):
    require(bundle.is_dir() and not bundle.is_symlink(), 'Driver ausente ou inválido')
    paths = list(bundle.rglob('*'))
    require(not any(p.is_symlink() for p in paths), 'Link inesperado')
    actual = {str(p.relative_to(bundle/'Contents')): sha(p.read_bytes()) for p in paths if p.is_file()}
    require(actual == {r: item[version] for r, item in files.items()}, 'Driver incompatível ou já atualizado')
    subprocess.run(['/usr/bin/codesign', '--verify', '--deep', '--strict', bundle], check=True)


def exchange(a, b):
    # macOS RENAME_SWAP keeps both directory entries present on APFS.
    libc = ctypes.CDLL(None, use_errno=True)
    if libc.renamex_np(os.fsencode(a), os.fsencode(b), 2):
        raise OSError(ctypes.get_errno(), 'Falha na troca atômica do driver')


def write_anchor(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(f.name, path)


def apply(oc, gpu, restore):
    raw = (HERE/'renew.bin').read_bytes()
    require(sha(raw) == PATCH, 'Patch corrompido')
    data = plistlib.loads(raw)
    files = data['files']
    config = (oc/'config.plist').read_bytes()
    cfg = plistlib.loads(config)
    enabled = [k['BundlePath'] for k in cfg['Kernel']['Add'] if k['Enabled']]
    require(enabled.count('AcerVP9Anchor.kext') == 1 and
            enabled.index('AMFIAnchor.kext') < enabled.index('AcerVP9Anchor.kext')
            and 'WhateverXe.kext' in enabled, 'EFI incompatível')
    anchor = oc/'Kexts/AcerVP9Anchor.kext/Contents/Info.plist'
    before = anchor.read_bytes()
    live = gpu/NAME
    backup = gpu/('.vp9-backup-' + PATCH[:16])
    saved = backup/'anchor.plist'
    other = backup/NAME
    start, finish = ('new', 'old') if restore else ('old', 'new')
    check(live, files, start)
    if restore:
        require(backup.is_dir() and not backup.is_symlink() and backup.stat().st_uid == os.geteuid(),
                'Backup inválido')
        original = saved.read_bytes()
        check(other, files, finish)
    else:
        original = before
    require(sha(original) == OLD_ANCHOR, 'A âncora de teste não corresponde à versão esperada')
    info = plistlib.loads(original)
    anchors = info['IOKitPersonalities'][IDENTITY]['AMFIAnchorConfig']['Anchors']
    anchors.clear()
    anchors['acer-vp9-local'] = dict(SKID=data['SKID'], SPKI=data['SPKI'], Enabled=True)
    updated = plistlib.dumps(info)
    require(before == (updated if restore else original), 'A âncora foi alterada')
    after = original if restore else updated
    if not restore:
        backup.mkdir(mode=0o700)
        try:
            saved.write_bytes(original)
            (backup/'config.plist').write_bytes(config)
            for rel, item in files.items():
                content = bytearray((live/'Contents'/rel).read_bytes())
                for pos, block in item['chunks'].items():
                    offset = int(pos)
                    content[offset:offset+len(block)] = block
                target = other/'Contents'/rel
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(content[:item['size']])
                target.chmod(0o755 if rel.startswith('MacOS/') else 0o644)
            check(other, files, finish)
        except BaseException:
            shutil.rmtree(backup)
            raise
    require((oc/'config.plist').read_bytes() == config and anchor.read_bytes() == before,
            'A EFI mudou durante a operação')
    swapped = False
    try:
        write_anchor(anchor, after)
        exchange(live, other)
        swapped = True
        check(live, files, finish)
        require(anchor.read_bytes() == after and (oc/'config.plist').read_bytes() == config,
                'Verificação final da EFI falhou')
        os.sync()
    except BaseException:
        if swapped:
            exchange(live, other)
        write_anchor(anchor, before)
        raise
    print('Backup:', backup)
    print('Versão anterior restaurada.' if restore else 'Assinaturas e âncora atualizadas.')
    print('Reinicie pelo SSD para validar o VP9.')


def disk():
    result = subprocess.check_output(['/usr/sbin/diskutil', 'info', '-plist', 'disk0s1'])
    d = plistlib.loads(result)
    require(d.get('Internal') and d.get('DiskUUID') == DISK and d.get('Content') == 'EFI',
            'A EFI interna não corresponde ao patch')
    return d.get('MountPoint')


if __name__ == '__main__':
    require(os.geteuid() == 0 and sys.argv[1:] in (['install'], ['restore']), 'Use o arquivo .command')
    os.umask(0o022)
    previous = disk()
    if not previous:
        subprocess.run(['/usr/sbin/diskutil', 'mount', 'nobrowse', 'disk0s1'], check=True)
    try:
        mount = disk()
        require(mount and Path(mount).is_mount(), 'EFI não montada')
        apply(Path(mount)/'EFI/OC', Path('/Library/GPUBundles'), sys.argv[1] == 'restore')
    finally:
        if not previous:
            subprocess.run(['/usr/sbin/diskutil', 'unmount', 'disk0s1'], check=True)
