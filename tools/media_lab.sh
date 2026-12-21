#!/usr/bin/env bash
set -euo pipefail
cd build
mkdir -p results
gpu=$(./probe --select-device)
[[ $gpu =~ ^0x[0-9a-f]+$ ]]
echo "$gpu" > results/registry-id.txt
WEX_METAL_REGISTRY_ID="$gpu" ./probe --select-device | grep -Fx "$gpu"
rc=0
WEX_METAL_REGISTRY_ID=invalid ./probe --select-device || rc=$?
test "$rc" -eq 2
./probe --registry-id "$gpu" --suite advanced --iterations 300 | tee results/device.txt
sdk=$(xcrun --show-sdk-path)
grep -E '12900|12906|12913' "$sdk/System/Library/Frameworks/VideoToolbox.framework/Headers/VTErrors.h" | tee results/vt-errors.txt
# Pin controls even if the caller exported an exploratory decoder policy.
export WEX_VT_POLICY=hardware
unset WEX_VT_EXPERIMENT_CODEC WEX_VT_REGISTRATION
export WEX_VT_CREATION_CONTROLS=1
failed=0
# Registration affects the process. Use fresh processes for both arms,
# keeping the compressed input, registry ID and VT policy fixed.
if [[ ${WEX_VT_SUPPLEMENTAL:-0} == 1 ]]; then
  grep -h -A4 VTRegisterSupplementalVideoDecoderIfAvailable \
    "$sdk"/System/Library/Frameworks/VideoToolbox.framework/Headers/*.h | tee results/supplemental-sdk.txt
  python3 - "$gpu" <<'PY' || failed=1
import csv
import hashlib
import os
import re
import subprocess
import sys
from pathlib import Path


def measure(source, codec, pixel, policy, mode):
    log = Path("results") / f"supplemental-{source.stem}-{policy}-{mode}.txt"
    env = dict(os.environ, WEX_VT_POLICY=policy, WEX_VT_EXPERIMENT_CODEC=codec,
               WEX_VT_REGISTRATION=mode, WEX_VT_CREATION_CONTROLS="0")
    args = ["./probe", "--video709-quad-split-pair", sys.argv[1], "12", "2", pixel, "check", str(source)]
    with log.open("w") as out:
        try:
            rc = subprocess.run(args, env=env, stdout=out, stderr=subprocess.STDOUT, timeout=100).returncode
        except subprocess.TimeoutExpired:
            rc = 124
    text = log.read_text(errors="replace")
    capability = re.search(rf"^VT supplemental codec={codec} mode={mode} reportedHW=(true|false)$", text, re.M)
    result = re.search(r"^PASS VT (hardware|software|unconfirmed) .* frames=12 depth=2 checked=true ", text, re.M)
    error = re.search(r"^FAIL video709 (\S+)$", text, re.M)
    reason = error[1] if error else "-"
    if capability and f"VT create policy={policy} " in text:
        if rc == 0 and result and not error:
            decoder = result[1]
            if (policy == "hardware" and decoder != "hardware") or (policy == "software" and decoder == "hardware"):
                return "failed", capability[1], "policy-conflict", rc
            return "checked", capability[1], decoder, rc
        if rc == 1 and reason in {"video-session--12906", "video-session--12913", "video-hardware-unconfirmed"}:
            return "unavailable", capability[1], reason, rc
    if capability and rc == 1 and reason in {"video-track", "video-start"}:
        return "demux-unavailable", capability[1], reason, rc
    return "failed", capability[1] if capability else "-", reason, rc


failed = False
with Path("results/supplemental.tsv").open("w", newline="") as stream:
    table = csv.writer(stream, delimiter="\t", lineterminator="\n")
    table.writerow(["source", "sha256", "metal", "policy", "registration", "status", "reportedHW", "decoderOrError", "exit"])
    for codec in ("vp9", "av1"):
        for suffix, pixel in (("", "nv12"), ("-10bit", "p010")):
            source = Path(f"clips/{codec}{suffix}-1920x1080-30.mp4")
            digest = hashlib.sha256(source.read_bytes()).hexdigest()
            for policy in ("hardware", "software", "auto"):
                baseline = None
                for mode in ("off", "request"):
                    row = measure(source, codec, pixel, policy, mode)
                    table.writerow([source.name, digest, sys.argv[1], policy, mode, *row])
                    stream.flush()
                    failed |= row[0] == "failed" or (baseline == "checked" and row[0] != "checked")
                    baseline = row[0]
sys.exit(int(failed))
PY
  cat results/supplemental.tsv
fi
for feature in argument simd threadgroup heap array fence event archive indirect; do
  log="results/$feature.txt"
  if ! ./features "$feature" "$gpu" 300 > "$log" 2>&1; then
    echo "Feature did not complete: $feature"
    if ! grep -q '^FAIL ' "$log" || grep -Eq '^submitted|pixel-|timeout|execution' "$log"; then failed=1; fi
  fi
  cat "$log"
done
for file in clips/*.mov clips/*.mp4; do
  format=nv12
  if [[ $file == clips/main10* || $file == clips/vp9*10bit* || $file == clips/av1*10bit* ]]; then format=p010; fi
  prefix=--video709
  if [[ $file == clips/main10-bt2020* ]]; then prefix=--video2020; fi
  for mode in "$prefix-quad-split-pair" "$prefix-software-quad-split-pair"; do
    log=results/$(basename "$file")$mode.txt
    echo "$log"
    if ! /usr/bin/time -l ./probe "$mode" "$gpu" 12 2 "$format" check "$file" > "$log" 2>&1; then
      if [[ $file == clips/vp9* || $file == clips/av1* ]] && grep -Eq '^FAIL video709 video-(track|start|incomplete|session-)' "$log"; then
        echo 'Optional codec input or session unavailable'
      elif [[ $mode != "$prefix-quad-split-pair" ]] || ! grep -Eq '^FAIL video709 video-session--(12906|12913)$' "$log"; then
        failed=1
      fi
    fi
    cat "$log"
  done
done
# Exercise natural fallback and strict affinity independently of the main controls.
for policy in software auto preferred required; do
  log="results/affinity-$policy.txt"
  rc=0
  WEX_VT_POLICY="$policy" ./probe --video709-quad-split-pair "$gpu" 12 2 nv12 check \
    clips/h264-1920x1080-60.mov > "$log" 2>&1 || rc=$?
  cat "$log"
  if [[ $policy == software ]]; then
    grep -Fxq 'VT spec enableHardware=false' "$log" || failed=1
    grep -Eq '^PASS VT (software|unconfirmed) ' "$log" || failed=1
    grep -q '^vt-ms stage=submit-to-callback samples=12 ' "$log" || failed=1
    grep -q '^vt-ms stage=submit-to-retire samples=12 ' "$log" || failed=1
    grep -q '^resources .* planeViews=24 rgbaBuffers=2 nominalInputBytesPerFrame=3110400 rgbaWriteBytesPerFrame=8294400$' "$log" || failed=1
  elif [[ $policy == auto ]]; then
    grep -Fxq 'VT spec enableHardware=true' "$log" || failed=1
  fi
  if [[ $rc -ne 0 ]]; then
    if [[ $rc -eq 1 && ( $policy == preferred || $policy == required ) ]] && grep -Eq '^FAIL video709 video-(session--(12906|12913|12900)|hardware-unconfirmed|decoder-gpu)$' "$log"; then
      echo "Decoder affinity unavailable or unconfirmed ($policy)"
    else
      failed=1
    fi
  fi
done
# Separate processes exercise shared device contention. The order of work
# within each queue remains unchanged. Check the exit status of every child.
./probe --registry-id "$gpu" --suite advanced --iterations 1000 > results/graphics.txt 2>&1 &
graphics=$!
./probe --video709-software-quad-split-pair "$gpu" 300 2 nv12 check clips/h264-1920x1080-60.mov > results/first.txt 2>&1 &
first=$!
./probe --video709-software-quad-split-pair "$gpu" 300 3 nv12 check clips/h264-1920x1080-60.mov > results/second.txt 2>&1 &
second=$!
for pid in "$graphics" "$first" "$second"; do
  wait "$pid" || failed=1
done
cat results/{graphics,first,second}.txt
# Deliberately end input with work outstanding, then reopen in the comparison.
rc=0
./probe --video709-software-quad-split-pair "$gpu" 13 2 nv12 check clips/h264-1920x1080-30.mov > results/short.txt 2>&1 || rc=$?
test "$rc" -eq 1
grep -q '^FAIL video709 video-incomplete' results/short.txt
rc=0
./probe --video709-software-quad-split-pair "$gpu" 1 2 p010 check clips/main10-bt2020-1920x1080-30.mp4 > results/matrix-rejection.txt 2>&1 || rc=$?
test "$rc" -eq 1
grep -q '^FAIL video709 video-color-tags-wide-false' results/matrix-rejection.txt
python3 ../tools/media_compare.py "$gpu" | tee results/comparison.txt
exit "$failed"
