#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Build a local, lab-only bridge candidate directory from already-built DEBUG and RELEASE
# kexts using the project's established tools/package.py flow. It never copies anything to
# an EFI partition, never signs kexts, never modifies NVRAM, SIP, AMFI or the live system.
# AppleIntelTGLCompat 0.8.1 is a preinstalled WhateverXe Graphics dependency supplied
# outside this package; only WhateverXe.kext belongs in the experimental USB EFI's
# Kernel > Add. Physical installation is a manual maintainer step documented in
# INSTALL_USB_EFI.md.
#
# Usage: WhateverXeBridge/Scripts/package_candidate.sh \
#          [--debug build/DEBUG] [--release build/RELEASE] [--output build/bridge-candidate]
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
DEBUG="$ROOT/build/DEBUG"
RELEASE="$ROOT/build/RELEASE"
OUT="$ROOT/build/bridge-candidate"

while [ $# -gt 0 ]; do
    case "$1" in
        --debug) DEBUG=$2; shift 2 ;;
        --release) RELEASE=$2; shift 2 ;;
        --output) OUT=$2; shift 2 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

if [ -n "$(git -C "$ROOT" status --porcelain --untracked-files=normal)" ]; then
    echo "tracked worktree must be clean before packaging a candidate" >&2
    exit 1
fi
COMMIT=$(git -C "$ROOT" rev-parse HEAD)
BRANCH=$(git -C "$ROOT" rev-parse --abbrev-ref HEAD)

for build in "$DEBUG" "$RELEASE"; do
    if [ ! -f "$build/build-manifest.json" ]; then
        echo "missing build manifest: $build/build-manifest.json" >&2
        exit 1
    fi
done

rm -rf "$OUT"
mkdir -p "$OUT/packages" "$OUT/tools" "$OUT/evidence" "$OUT/docs" "$OUT/build-manifests/DEBUG" "$OUT/build-manifests/RELEASE"

# Package DEBUG and RELEASE exactly as the project release flow does: only
# WhateverXe.kext and WhateverXe.kext.dSYM, validated against build-manifest.json.
python3 "$ROOT/tools/package.py" --build "$DEBUG" --configuration DEBUG --output "$OUT/packages" >/dev/null
python3 "$ROOT/tools/package.py" --build "$RELEASE" --configuration RELEASE --output "$OUT/packages" >/dev/null
cp "$DEBUG/build-manifest.json" "$OUT/build-manifests/DEBUG/build-manifest.json"
cp "$RELEASE/build-manifest.json" "$OUT/build-manifests/RELEASE/build-manifest.json"
(
    cd "$OUT/packages"
    shasum -a 256 ./*.zip > SHA256SUMS
)

# Build host tools from source into the candidate so no build-machine path is embedded.
sh "$ROOT/WhateverXeBridge/Tools/build_tools.sh" "$OUT/tools" >/dev/null
"$OUT/tools/wexbridge" selftest > "$OUT/evidence/selftest.json"
"$OUT/tools/wexbridge" simulate > "$OUT/evidence/simulate.json"
"$OUT/tools/wexbridge" capabilities > "$OUT/evidence/capabilities-adlp.json"
cp "$ROOT/WhateverXeBridge/Scripts/INSTALL_USB_EFI.md" "$OUT/INSTALL_USB_EFI.md"
cp "$ROOT/WhateverXeBridge/Scripts/ROLLBACK.md" "$OUT/ROLLBACK.md"
cp "$ROOT/WhateverXeBridge/Scripts/verify_candidate.sh" "$OUT/verify_candidate.sh"
chmod +x "$OUT/verify_candidate.sh"
cp "$ROOT"/docs/bridge/*.md "$OUT/docs/"
cp "$ROOT/WhateverXeBridge/README.md" "$OUT/docs/BRIDGE_README.md"
cp "$ROOT/WhateverXeBridge/Media/XEGFX_ORIGIN.md" "$OUT/docs/XEGFX_ORIGIN.md"
for evidence in "$ROOT"/docs/bridge/evidence/*.json "$ROOT"/docs/bridge/evidence/*.txt; do
    [ -f "$evidence" ] && cp "$evidence" "$OUT/evidence/"
done

python3 - "$ROOT" "$DEBUG" "$RELEASE" "$OUT" "$COMMIT" "$BRANCH" <<'PY'
import hashlib, json, plistlib, subprocess, sys, tempfile, zipfile
from pathlib import Path

root, debug, release, out, commit, branch = [Path(x) if i < 4 else x for i, x in enumerate(sys.argv[1:])]

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def uuid_of(path):
    text = subprocess.check_output(["xcrun", "dwarfdump", "--uuid", str(path)], text=True)
    for token in text.replace("(", " ").split():
        if len(token) == 36 and token.count("-") == 4:
            return token
    raise SystemExit(f"missing Mach-O UUID in {path}")

def signature_info(path):
    proc = subprocess.run(["codesign", "-dv", "--verbose=4", str(path)], text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if proc.returncode != 0:
        return {"status": "unsigned-or-unreadable", "detail": proc.stdout.strip().splitlines()[0] if proc.stdout.strip() else "codesign failed"}
    fields = {}
    for line in proc.stdout.splitlines():
        if "=" in line:
            key, value = line.split("=", 1)
            fields[key.strip()] = value.strip()
    kind = "adhoc" if fields.get("Signature") == "adhoc" else fields.get("Authority", "unknown")
    return {"status": kind, "cdhash": fields.get("CDHash", ""), "authority": fields.get("Authority", "")}

manifest = {
    "schema": 1,
    "profile": "whateverxe-bridge-candidate",
    "evidence_class": "local-candidate-build",
    "installation": "manual maintainer action only; not installed by this tool",
    "base_tag": "v0.9.0-enhanced-acer.1",
    "base_commit": "b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8",
    "git_commit": commit,
    "git_branch": branch,
    "source_tree_clean": True,
    "bridge_abi": "1.0.0",
    "hardware_dispatch": False,
    "packaging_flow": "tools/build.py then tools/package.py; host tools ad-hoc signed as in the project physical/player flow",
    "configurations": {},
    "external_dependency": {
        "name": "AppleIntelTGLCompat",
        "version": "0.8.1",
        "compatible_version": "0.5.0",
        "location": "/Library/Extensions/AppleIntelTGLCompat.kext",
        "packaged": False,
        "efi_kernel_add": False,
        "supplier": "WhateverXe Graphics 0.4.6",
        "observed_signature": "OCLP Hackintosh Mod Software Signing (valid on disk)",
        "observed_cdhash": "cabb83e49aa475eacfd64f52dac7b4e1a06832d549b94dc5204c283b7f84e128",
        "observed_binary_sha256": "796e041f7a923706bf5ea47933297d8a72ea22aeb6535809cba099727dc6232c",
        "note": "Preinstalled external dependency for the WhateverXe stack; not distributed here, not an EFI Kernel > Add entry. Preserve it and existing security policy."
    },
    "tools": {},
    "notes": [
        "WhateverXe.kext is produced by the repository's established build.py/package.py flow, which leaves kexts unsigned; do not add ad-hoc or invented certificates. OpenCore/AMFIAnchor configuration is preserved unchanged.",
        "Host tools wexbridge and wexbridge-probe are ad-hoc signed with codesign --sign - and verified with codesign --verify --strict, matching project user-space packaging.",
        "Boot argument -wexbridge is required to activate the read-only kernel publication hook.",
        "No physical boot or hardware validation is performed or implied by this package."
    ],
}
for label, build in (("DEBUG", debug), ("RELEASE", release)):
    build_manifest = json.loads((build / "build-manifest.json").read_text())
    bm = build_manifest["WhateverXe"]
    if bm["configuration"] != label or bm["version"] != "0.9.0":
        raise SystemExit(f"unexpected {label} build manifest")
    if bm.get("source_revision") != commit:
        raise SystemExit(f"{label} build source revision {bm.get('source_revision')} does not match candidate commit {commit}")
    archive = out / "packages" / f"WhateverXe-{bm['version']}-{label}.zip"
    if not archive.is_file():
        raise SystemExit(f"missing package {archive}")
    with zipfile.ZipFile(archive) as package:
        roots = {name.split("/")[0] for name in package.namelist()}
        if roots != {"WhateverXe.kext", "WhateverXe.kext.dSYM"}:
            raise SystemExit(f"unexpected package contents for {label}: {sorted(roots)}")
        exe_bytes = package.read("WhateverXe.kext/Contents/MacOS/WhateverXe")
        info = plistlib.loads(package.read("WhateverXe.kext/Contents/Info.plist"))
        if info["CFBundleIdentifier"] != "org.b00t0x.WhateverXe" or info["CFBundleVersion"] != "0.9.0":
            raise SystemExit(f"unexpected bundle identity for {label}")
        if hashlib.sha256(exe_bytes).hexdigest() != bm["sha256"]:
            if label == "DEBUG":
                raise SystemExit("DEBUG packaged executable differs from build manifest")
        with tempfile.TemporaryDirectory(prefix="wexbridge-uuid-") as temporary:
            temporary = Path(temporary)
            exe = temporary / "WhateverXe"
            exe.write_bytes(exe_bytes)
            macho_uuid = uuid_of(exe)
        dsym_uuid = uuid_of(build / "WhateverXe.kext.dSYM")
        if macho_uuid != dsym_uuid:
            raise SystemExit(f"UUID mismatch between packaged executable and dSYM for {label}")
        manifest["configurations"][label] = {
            "WhateverXe": {
                "identifier": info["CFBundleIdentifier"],
                "version": info["CFBundleVersion"],
                "configuration": label,
                "source_revision": bm["source_revision"],
                "build_input_sha256": bm["sha256"],
                "packaged_sha256": hashlib.sha256(exe_bytes).hexdigest(),
                "uuid": macho_uuid,
                "build_manifest": f"build-manifests/{label}/build-manifest.json",
                "build_manifest_sha256": sha(out / "build-manifests" / label / "build-manifest.json"),
                "package": f"packages/{archive.name}",
                "package_sha256": sha(archive),
                "signature": "unsigned-project-flow",
                "packaged_kext_signature": signature_info(exe)
            }
        }
tool_manifest = {}
for tool in ("wexbridge", "wexbridge-probe"):
    path = out / "tools" / tool
    if not path.is_file():
        raise SystemExit(f"missing host tool {tool}")
    sig = signature_info(path)
    if sig.get("status") != "adhoc":
        raise SystemExit(f"host tool {tool} is not ad-hoc signed: {sig}")
    tool_manifest[tool] = {"sha256": sha(path), "size": path.stat().st_size,
                           "signature": sig["status"], "cdhash": sig.get("cdhash", "")}
manifest["tools"] = tool_manifest
selftest = json.loads((out / "evidence" / "selftest.json").read_text())
if selftest.get("status") != "passed" or selftest.get("failures") != 0:
    raise SystemExit("host selftest failed")
manifest["selftest"] = {"status": selftest["status"], "checks": selftest["checks"], "failures": selftest["failures"]}
(out / "manifest.json").write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
PY

# SHA256SUMS covers every file except itself, sorted, relative paths.
(
    cd "$OUT"
    find . -type f ! -name SHA256SUMS | LC_ALL=C sort | while IFS= read -r file; do
        shasum -a 256 "$file"
    done > SHA256SUMS
)

sh "$OUT/verify_candidate.sh" "$OUT"
echo "candidate written to $OUT"
