"""Read-only E7.1-B physical-host preflight; never authorizes driver load."""
import argparse
import json
import plistlib
import re
import subprocess
import sys


BLOCKED_NAMES = re.compile(r'whateverxe|whatevergreen|appleintel.*(?:graphics|framebuffer|tgl)|xegfx|nmintelfb|nmxaccel|nvgfx', re.I)


def le32(value):
    if isinstance(value, bytes) and len(value) == 4:
        return int.from_bytes(value, 'little')
    return None


def evaluate(roots, loaded, arch, os_version):
    reasons = []
    targets = []
    if arch != 'x86_64' or not re.fullmatch(r'26(?:\.\d+){1,2}', os_version):
        reasons.append('expected Intel Tahoe host')
    if not isinstance(loaded, str) or not loaded.strip():
        reasons.append('loaded kext inventory unavailable')
    elif BLOCKED_NAMES.search(loaded):
        reasons.append('potential competing graphics kext loaded')
    malformed = not isinstance(roots, list) or not roots
    stack = list(roots) if isinstance(roots, list) else []
    while stack:
        node = stack.pop()
        if not isinstance(node, dict):
            malformed = True
            continue
        children = node.get('IORegistryEntryChildren', [])
        if not isinstance(children, list):
            malformed = True
            continue
        stack.extend(children)
        if node.get('IOObjectClass') != 'IOPCIDevice':
            continue
        vendor = le32(node.get('vendor-id'))
        device = le32(node.get('device-id'))
        cls = le32(node.get('class-code'))
        if None in (vendor, device, cls):
            malformed = True
            continue
        if vendor == 0x8086 and (cls >> 16) == 3:
            targets.append({'device_id': f'{device:04x}', 'class_code': f'{cls:06x}',
                            'service_children': len(children)})
    if malformed:
        reasons.append('malformed or missing registry evidence')
    if len(targets) != 1 or targets[0]['device_id'] != '46a3' or targets[0]['class_code'] not in ('030000', '038000'):
        reasons.append('expected exactly one Intel 46a3 display function')
    if any(t['service_children'] for t in targets):
        reasons.append('PCI function has service children; ownership not isolated')
    return {'status': 'BLOCKED' if reasons else 'CANDIDATE_ONLY',
            'reasons': reasons, 'architecture': arch, 'os_version': os_version,
            'intel_display_functions': targets, 'load_authorized': False,
            'hardware_verified': False}


def capture(args):
    return subprocess.run(args, check=True, capture_output=True, timeout=45).stdout


def main():
    argparse.ArgumentParser(description=__doc__).parse_args()
    try:
        arch = capture(['/usr/bin/uname', '-m']).decode().strip()
        version = capture(['/usr/bin/sw_vers', '-productVersion']).decode().strip()
        build = capture(['/usr/bin/sw_vers', '-buildVersion']).decode().strip()
        kernel = capture(['/usr/bin/uname', '-r']).decode().strip()
        roots = plistlib.loads(capture(['/usr/sbin/ioreg', '-a', '-l', '-w0',
                                       '-r', '-c', 'IOPCIDevice', '-d', '2', '-p', 'IOService']))
        loaded = capture(['/usr/bin/kmutil', 'showloaded']).decode()
        result = evaluate(roots, loaded, arch, version)
        result.update(os_build=build, kernel_release=kernel)
    except (OSError, ValueError, subprocess.SubprocessError, plistlib.InvalidFileException) as exc:
        result = {'status': 'BLOCKED', 'reasons': [type(exc).__name__],
                  'load_authorized': False, 'hardware_verified': False}
    print(json.dumps(result, indent=2, sort_keys=True))
    return 1 if result['status'] == 'BLOCKED' else 0


if __name__ == '__main__':
    sys.exit(main())
