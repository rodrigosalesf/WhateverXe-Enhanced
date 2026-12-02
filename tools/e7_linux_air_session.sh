#!/bin/bash
# Source-only Linux reference. No sudo, firmware changes, kexts or GPU driver installation.
set -euo pipefail
cd "$(dirname "$0")"
root="$PWD"
test "$(uname -s)" = Linux
test "$(uname -m)" = x86_64
for cmd in git rustup cargo sha256sum timeout; do
  command -v "$cmd" >/dev/null || { echo "Missing dependency: $cmd" >&2; exit 1; }
done
sha256sum -c SHA256SUMS
(cd inputs && sha256sum -c SHA256SUMS)
test "$(sha256sum translator.Cargo.lock | cut -d ' ' -f1)" = 772e2e16ea775fbe425bbfc0308c1fdae84bad210f132e0fd1ea1f0646252c77
state="$HOME/.cache/wex-e7-physical"
mkdir -p "$state"
if [ -e "$state/active" ]; then
  echo "Previous physical run incomplete or active. Inspect $state/active before any retry." >&2
  exit 1
fi
work="$(mktemp -d "$state/session.XXXXXXXX")"
printf 'Source-only build and receipts: %s\n' "$work"
# This downloads the pinned public upstream and uses the recorded dependency resolution.
git clone --no-checkout https://github.com/steelbrain/metal2vulkan.git "$work/upstream"
git -C "$work/upstream" checkout --detach 89fb4207967f7a354d3ae96b9d5f09d3ba852ad4
test "$(git -C "$work/upstream" rev-parse HEAD)" = 89fb4207967f7a354d3ae96b9d5f09d3ba852ad4
cp translator.Cargo.lock "$work/upstream/Cargo.lock"
crate="$work/upstream/crates/metal2vulkan-runtime"
test ! -e "$crate/examples/wex_runtime_probe.rs"
mkdir -p "$crate/examples"
cp e7_runtime_probe.rs "$crate/examples/wex_runtime_probe.rs"
printf '\n[[example]]\nname = "wex_runtime_probe"\npath = "examples/wex_runtime_probe.rs"\n' >> "$crate/Cargo.toml"
(
  cd "$work/upstream"
  rustup run nightly-2026-11-03 rustc --version
  CARGO_BUILD_JOBS=2 cargo +nightly-2026-11-03 fetch --locked
  CARGO_BUILD_JOBS=2 cargo +nightly-2026-11-03 test --offline --locked -p metal2vulkan-runtime --example wex_runtime_probe
  CARGO_BUILD_JOBS=2 cargo +nightly-2026-11-03 build --offline --locked --release -p metal2vulkan-runtime --example wex_runtime_probe
) 2>&1 | tee "$work/build.log"
exe="$work/upstream/target/release/examples/wex_runtime_probe"
# Query only. Exact 46A3/ANV and runtime requirements are checked inside the probe.
timeout --kill-after=5 30 "$exe" --intel-46a3-preflight "$root/inputs" 2>&1 | tee "$work/preflight.log"
grep -F 'PHYSICAL_PREFLIGHT_PASS; NO_SUBMISSION' "$work/preflight.log"
# An atomic directory is an exclusion marker and a persistent failure tripwire.
mkdir "$state/active"
printf '%s\n' "$work" > "$state/active/session"
mkdir "$work/cache"
timeout --kill-after=5 120 "$exe" --intel-46a3 "$root/inputs" "$work/cache" cold 2>&1 | tee "$work/physical.log"
test "$(grep -c '16/16 words PASS' "$work/physical.log")" -eq 8
grep -F 'PHYSICAL_LINUX_AIR_EXECUTION_PASS; NATIVE_METAL3_NOT_QUALIFIED' "$work/physical.log"
rm "$state/active/session"
rmdir "$state/active"
printf 'PASS. Send %s/preflight.log and %s/physical.log\n' "$work" "$work"
