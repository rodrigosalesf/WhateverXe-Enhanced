#!/bin/bash
# Hosted reference only; never install a driver or submit on the Acer.
set -euo pipefail
if [[ $# != 1 || ! "$1" = /* ]]; then exit 2; fi
out="$1"
if [[ -e "$out" ]]; then echo "Evidence directory already exists" >&2; exit 2; fi
if [[ "${GITHUB_ACTIONS:-}" == true && "${GITLAB_CI:-}" != true ]]; then
  provider=github
elif [[ "${GITLAB_CI:-}" == true && "${GITHUB_ACTIONS:-}" != true ]]; then
  provider=gitlab
else
  exit 2
fi
[[ "$(uname -s)" == Darwin ]]
arch="$(uname -m)"
case "$arch" in arm64|x86_64) ;; *) exit 2 ;; esac
mkdir -p "$out"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
{
  printf 'provider=%s\narch=%s\n' "$provider" "$arch"
  sw_vers
  xcrun clang --version
} > "$out/environment.log"
shasum -a 256 tools/e7_reference_command.m tools/e7_command_contract.h tools/e7_run_reference_command.sh > "$out/input-sha256.txt"
xcrun clang -fobjc-arc -fblocks -Wall -Wextra -Werror -target "$arch-apple-macos11.0" \
  -DWEX_HOSTED_REFERENCE_SUBMISSION=1 -framework Foundation -framework Metal \
  tools/e7_reference_command.m -o "$tmp/reference-command"
# Accidental-use guard must refuse before device enumeration.
rc=0
WEX_REFERENCE_LAB=0 "$tmp/reference-command" > "$out/refusal.log" 2>&1 || rc=$?
[[ "$rc" == 2 ]]
grep -Fx 'hosted reference mode only' "$out/refusal.log"
rc=0
WEX_REFERENCE_LAB=1 "$tmp/reference-command" > "$out/command.log" 2>&1 || rc=$?
cat "$out/command.log"
case "$rc" in
  0)
    grep -Fx 'REFERENCE_TWO_QUEUE_BLIT_PASS; 128/128 copied bytes; guards PASS; event=2' "$out/command.log"
    grep -Fx 'HOSTED_REFERENCE_ONLY; ACER_NATIVE_SCHEDULER_NOT_QUALIFIED; METAL3_NOT_QUALIFIED' "$out/command.log"
    printf 'REFERENCE_EXECUTED_PASS\n' > "$out/status.txt"
    ;;
  77)
    grep -Ex 'REFERENCE_COMMAND_NOT_RUN; (DEVICE_COUNT|REGISTRY_ID_MISSING|FAMILY_POLICY|SHARED_EVENT_UNAVAILABLE)' "$out/command.log"
    printf 'REFERENCE_NOT_RUN\n' > "$out/status.txt"
    ;;
  *) exit "$rc" ;;
esac
(cd "$out" && shasum -a 256 environment.log input-sha256.txt refusal.log command.log status.txt > SHA256SUMS)
