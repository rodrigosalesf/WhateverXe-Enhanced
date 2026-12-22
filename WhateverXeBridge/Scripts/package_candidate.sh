#!/bin/sh
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 WhateverXe-Enhanced contributors
#
# Build a local, lab-only bridge candidate directory from already-built DEBUG and RELEASE
# kexts. It never copies anything to an EFI partition, never signs kexts, never modifies
# NVRAM, SIP, AMFI or the live system. Physical installation is a manual maintainer step
# documented in INSTALL_USB_EFI.md.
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

for build in "$DEBUG" "$RELEASE"; do
    for kext in WhateverXe.kext AppleIntelTGLCompat.kext; do
        if [ ! -d "$build/$kext" ]; then
            echo "missing build artifact: $build/$kext (run tools/build.py first)" >&2
            exit 1
        fi
    done
    if [ ! -f "$build/build-manifest.json" ]; then
        echo "missing build manifest: $build/build-manifest.json" >&2
        exit 1
    fi
done

rm -rf "$OUT"
mkdir -p "$OUT/kexts/DEBUG" "$OUT/kexts/RELEASE" "$OUT/tools" "$OUT/evidence" "$OUT/docs"

cp -R "$DEBUG/WhateverXe.kext" "$DEBUG/AppleIntelTGLCompat.kext" "$OUT/kexts/DEBUG/"
cp -R "$RELEASE/WhateverXe.kext" "$RELEASE/AppleIntelTGLCompat.kext" "$OUT/kexts/RELEASE/"

# Build host tools from source into the candidate so no build-machine path is embedded.
sh "$ROOT/WhateverXeBridge/Tools/build_tools.sh" "$OUT/tools" >/dev/null
"$OUT/tools/wexbridge" selftest > "$OUT/evidence/selftest.json"
"$OUT/tools/wexbridge" simulate > "$OUT/evidence/simulate.json"
"$OUT/tools/wexbridge" capabilities > "$OUT/evidence/capabilities-adlp.json"

cp "$ROOT/WhateverXeBridge/Scripts/INSTALL_USB_EFI.md" "$OUT/INSTALL_USB_EFI.md"
cp "$ROOT/WhateverXeBridge/Scripts/ROLLBACK.md" "$OUT/ROLLBACK.md"
cp "$ROOT/WhateverXeBridge/Scripts/verify_candidate.sh" "$OUT/verify_candidate.sh"
chmod +x "$OUT/verify_candidate.sh"
cp "$ROOT"/docs/bridge/*.md "$OUT/docs/" 2>/dev/null || true
cp "$ROOT/WhateverXeBridge/README.md" "$OUT/docs/BRIDGE_README.md"
cp "$ROOT/WhateverXeBridge/Media/XEGFX_ORIGIN.md" "$OUT/docs/XEGFX_ORIGIN.md"
if [ -d "$ROOT/docs/bridge/evidence" ]; then
    cp "$ROOT"/docs/bridge/evidence/*.json "$OUT/evidence/" 2>/dev/null || true
fi

COMMIT=$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo unknown)
BRANCH=$(git -C "$ROOT" rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)

python3 - "$ROOT" "$DEBUG" "$RELEASE" "$OUT" "$COMMIT" "$BRANCH" <<'PY'
import hashlib, json, plistlib, sys
from pathlib import Path

root, debug, release, out, commit, branch = [Path(x) if i < 4 else x for i, x in enumerate(sys.argv[1:])]

def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

manifest = {
    "schema": 1,
    "profile": "whateverxe-bridge-candidate",
    "evidence_class": "local-candidate-build",
    "installation": "manual maintainer action only; not installed by this tool",
    "git_commit": commit,
    "git_branch": branch,
    "bridge_abi": "1.0.0",
    "hardware_dispatch": False,
    "configurations": {},
    "tools": {},
    "notes": [
        "Kexts are unsigned local development builds; follow the project's signing/release workflow before physical loading.",
        "Boot argument -wexbridge is required to activate the read-only kernel publication hook.",
        "No physical boot or hardware validation is performed or implied by this package.",
    ],
}
for label, build in (("DEBUG", debug), ("RELEASE", release)):
    entry = {}
    build_manifest = json.loads((build / "build-manifest.json").read_text())
    for kext in ("WhateverXe", "AppleIntelTGLCompat"):
        bundle = build / (kext + ".kext")
        exe = bundle / "Contents/MacOS" / kext
        info = plistlib.loads((bundle / "Contents/Info.plist").read_bytes())
        bm = build_manifest[kext]
        assert bm["configuration"] == label, f"manifest configuration mismatch for {kext}"
        assert info["CFBundleIdentifier"] == bm["identifier"]
        assert info["CFBundleVersion"] == bm["version"]
        entry[kext] = {
            "identifier": info["CFBundleIdentifier"],
            "version": info["CFBundleVersion"],
            "sha256": sha(exe),
            "manifest_sha256": bm["sha256"],
        }
        assert entry[kext]["sha256"] == bm["sha256"], f"manifest hash mismatch for {kext}"
    manifest["configurations"][label] = entry
for tool in ("wexbridge", "wexbridge-probe"):
    p = out / "tools" / tool
    manifest["tools"][tool] = {"sha256": sha(p), "size": p.stat().st_size}
selftest = json.loads((out / "evidence" / "selftest.json").read_text())
assert selftest["status"] == "passed" and selftest["failures"] == 0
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
