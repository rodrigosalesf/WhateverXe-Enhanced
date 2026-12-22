#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Read-only verification of a local bridge candidate directory. It checks checksums, manifest
# consistency, kext plists/architectures, absence of build-machine paths and that the bundled
# host selftest passes. It does not load kexts, touch disks or modify the system.
set -eu

INPUT=${1:-"$(dirname -- "$0")"}
DIR=$(CDPATH= cd -- "$INPUT" && pwd)
cd "$DIR"

if [ ! -f SHA256SUMS ] || [ ! -f manifest.json ]; then
    echo "missing SHA256SUMS or manifest.json in $DIR" >&2
    exit 1
fi
shasum -a 256 -c SHA256SUMS >/dev/null

"$DIR/tools/wexbridge" selftest >/dev/null

python3 - "$DIR" <<'PY'
import hashlib, json, plistlib, subprocess, sys
from pathlib import Path

root = Path(sys.argv[1])
manifest = json.loads((root / "manifest.json").read_text())
assert manifest.get("profile") == "whateverxe-bridge-candidate"
assert manifest.get("hardware_dispatch") is False
assert manifest["selftest"]["status"] == "passed"
assert manifest["selftest"]["failures"] == 0
assert manifest["selftest"]["checks"] > 0

def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

for label in ("DEBUG", "RELEASE"):
    entry = manifest["configurations"][label]
    for kext in ("WhateverXe", "AppleIntelTGLCompat"):
        info_entry = entry[kext]
        bundle = root / "kexts" / label / (kext + ".kext")
        exe = bundle / "Contents/MacOS" / kext
        assert exe.is_file(), f"missing {exe}"
        info = plistlib.loads((bundle / "Contents/Info.plist").read_bytes())
        assert info["CFBundleIdentifier"] == info_entry["identifier"]
        assert info["CFBundleVersion"] == info_entry["version"]
        assert sha(exe) == info_entry["sha256"] == info_entry["manifest_sha256"]
        try:
            archs = subprocess.check_output(["xcrun", "lipo", "-archs", str(exe)], text=True).split()
        except (OSError, subprocess.CalledProcessError) as error:
            raise SystemExit(f"failed to inspect architecture of {exe}: {error}")
        assert "x86_64" in archs, f"kext {exe} is not x86_64: {archs}"

for tool in ("wexbridge", "wexbridge-probe"):
    p = root / "tools" / tool
    assert p.is_file()
    assert p.stat().st_mode & 0o111
    assert sha(p) == manifest["tools"][tool]["sha256"]
    assert p.stat().st_size == manifest["tools"][tool]["size"]

for required in ("INSTALL_USB_EFI.md", "ROLLBACK.md", "verify_candidate.sh",
                 "evidence/selftest.json", "evidence/simulate.json"):
    assert (root / required).is_file(), f"missing candidate file: {required}"

# No local account path may leak into a distributable artifact.
for path in sorted(root.rglob("*")):
    if not path.is_file():
        continue
    data = path.read_bytes()
    if (b"/" + b"Users/") in data or (b"/" + b"home/") in data:
        raise SystemExit(f"build-machine path leaked into {path.relative_to(root)}")
print("verify_candidate: ok")
PY
