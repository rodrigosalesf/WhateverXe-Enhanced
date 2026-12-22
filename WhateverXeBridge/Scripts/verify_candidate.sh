#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Read-only verification of a local bridge candidate directory. It checks checksums, manifest
# consistency, the tools/package.py ZIPs (WhateverXe.kext + dSYM only, no AppleIntelTGLCompat),
# bundle plists/versions/UUIDs, absence of build-machine paths, ad-hoc signed host tools and
# the bundled selftest. It does not load kexts, touch disks or modify the system.
set -eu

INPUT=${1:-"$(dirname -- "$0")"}
DIR=$(CDPATH= cd -- "$INPUT" && pwd)
cd "$DIR"

if [ ! -f SHA256SUMS ] || [ ! -f manifest.json ]; then
    echo "missing SHA256SUMS or manifest.json in $DIR" >&2
    exit 1
fi
shasum -a 256 -c SHA256SUMS >/dev/null

python3 - "$DIR" <<'PY'
import hashlib, json, plistlib, re, subprocess, sys, tempfile, zipfile
from pathlib import Path

root = Path(sys.argv[1])
manifest = json.loads((root / "manifest.json").read_text())
assert manifest.get("profile") == "whateverxe-bridge-candidate"
assert manifest.get("schema") == 1
assert manifest.get("hardware_dispatch") is False
assert manifest.get("base_tag") == "v0.9.0-enhanced-acer.1"
assert manifest.get("base_commit") == "b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8"
assert re.fullmatch(r"[a-f0-9]{40}", manifest.get("git_commit", ""))
assert manifest.get("source_tree_clean") is True
assert manifest["selftest"]["status"] == "passed"
assert manifest["selftest"]["failures"] == 0
assert manifest["selftest"]["checks"] > 0

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def uuid_of(path):
    text = subprocess.check_output(["xcrun", "dwarfdump", "--uuid", str(path)], text=True)
    for token in text.replace("(", " ").split():
        if len(token) == 36 and token.count("-") == 4:
            return token
    raise AssertionError(f"missing Mach-O UUID in {path}")

def codesign_details(path):
    proc = subprocess.run(["codesign", "-dv", "--verbose=4", str(path)], text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert proc.returncode == 0, f"codesign inspection failed for {path}: {proc.stdout}"
    return proc.stdout

# The preinstalled AppleIntelTGLCompat dependency is external and must not be bundled.
external = manifest["external_dependency"]
assert external["name"] == "AppleIntelTGLCompat" and external["version"] == "0.8.1"
assert external["compatible_version"] == "0.5.0"
assert external["packaged"] is False and external["efi_kernel_add"] is False
assert external["location"] == "/Library/Extensions/AppleIntelTGLCompat.kext"

for label in ("DEBUG", "RELEASE"):
    entry = manifest["configurations"][label]["WhateverXe"]
    assert entry["identifier"] == "org.b00t0x.WhateverXe"
    assert entry["version"] == "0.9.0"
    assert entry["configuration"] == label
    assert entry["source_revision"] == manifest["git_commit"]
    assert entry["signature"] == "unsigned-project-flow"
    package = root / entry["package"]
    assert package.is_file(), f"missing package {package}"
    assert sha(package) == entry["package_sha256"]
    build_manifest_path = root / entry["build_manifest"]
    assert build_manifest_path.is_file()
    assert sha(build_manifest_path) == entry["build_manifest_sha256"]
    build_manifest = json.loads(build_manifest_path.read_text())["WhateverXe"]
    assert build_manifest["configuration"] == label
    assert build_manifest["version"] == "0.9.0"
    assert build_manifest["source_revision"] == manifest["git_commit"]
    assert build_manifest["sha256"] == entry["build_input_sha256"]
    with zipfile.ZipFile(package) as archive:
        assert archive.testzip() is None
        roots = {name.split("/")[0] for name in archive.namelist()}
        assert roots == {"WhateverXe.kext", "WhateverXe.kext.dSYM"}, f"unexpected package roots {roots}"
        assert not any("AppleIntelTGLCompat" in name for name in archive.namelist())
        info = plistlib.loads(archive.read("WhateverXe.kext/Contents/Info.plist"))
        assert info["CFBundleIdentifier"] == entry["identifier"]
        assert info["CFBundleVersion"] == entry["version"]
        exe_bytes = archive.read("WhateverXe.kext/Contents/MacOS/WhateverXe")
        assert hashlib.sha256(exe_bytes).hexdigest() == entry["packaged_sha256"]
        with tempfile.TemporaryDirectory() as temporary:
            temporary = Path(temporary)
            archive.extractall(temporary)
            exe = temporary / "WhateverXe.kext/Contents/MacOS/WhateverXe"
            archs = subprocess.check_output(["xcrun", "lipo", "-archs", str(exe)], text=True).split()
            assert "x86_64" in archs, f"kext {exe} is not x86_64: {archs}"
            exe_uuid = uuid_of(exe)
            dsym_uuid = uuid_of(temporary / "WhateverXe.kext.dSYM")
            assert entry["uuid"] == exe_uuid == dsym_uuid

for tool in ("wexbridge", "wexbridge-probe"):
    p = root / "tools" / tool
    assert p.is_file()
    assert p.stat().st_mode & 0o111
    assert sha(p) == manifest["tools"][tool]["sha256"]
    assert p.stat().st_size == manifest["tools"][tool]["size"]
    subprocess.run(["codesign", "--verify", "--strict", str(p)], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    details = codesign_details(p)
    assert "Signature=adhoc" in details, f"{tool} is not ad-hoc signed"
    assert manifest["tools"][tool]["signature"] == "adhoc"

selftest = subprocess.check_output([str(root / "tools/wexbridge"), "selftest"], text=True)
selftest_json = json.loads(selftest)
assert selftest_json["status"] == "passed" and selftest_json["failures"] == 0
assert selftest_json["checks"] == manifest["selftest"]["checks"]

for required in ("INSTALL_USB_EFI.md", "ROLLBACK.md", "verify_candidate.sh",
                 "evidence/selftest.json", "evidence/simulate.json",
                 "evidence/capabilities-adlp.json", "docs/BRIDGE_README.md",
                 "docs/XEGFX_ORIGIN.md", "build-manifests/DEBUG/build-manifest.json",
                 "build-manifests/RELEASE/build-manifest.json"):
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
