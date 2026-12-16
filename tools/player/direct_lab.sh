#!/usr/bin/env bash
set -euo pipefail
case "${1:?generate or play}" in
generate)
  mkdir -p direct-input
  for codec in av1 vp9; do
    args=(-c:v libaom-av1 -usage realtime -cpu-used 8 -lag-in-frames 0)
    if [[ $codec == vp9 ]]; then args=(-c:v libvpx-vp9 -deadline realtime -cpu-used 8 -lag-in-frames 0); fi
    for bits in 8 10; do
      fmt=yuv420p; raw=nv12; ext=mp4
      if [[ $bits == 10 ]]; then fmt=yuv420p10le; raw=p010le; ext=webm; fi
      for profile in hd uhd; do
        size=1280x720; rate=30
        if [[ $profile == uhd ]]; then size=3840x2160; rate=60; fi
        file="direct-input/$codec-$bits-$profile.$ext"
        ffmpeg -nostdin -v error -f lavfi \
          -i "testsrc2=size=$size:rate=$rate,format=$fmt,setparams=range=limited:colorspace=bt709:color_trc=bt709:color_primaries=bt709" \
          -threads 3 -frames:v 300 "${args[@]}" -g 60 -crf 36 -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
        ffmpeg -nostdin -v error -xerror -hwaccel none -i "$file" -fps_mode passthrough -pix_fmt "$raw" -f rawvideo - | sha256sum | cut -d' ' -f1 > "$file.raw.sha"
      done
    done
  done
  (cd direct-input && sha256sum ./*.mp4 ./*.webm ./*.sha > SHA256SUMS)
  ;;
play)
  mkdir -p direct-results
  (cd direct-input && shasum -a 256 -c SHA256SUMS)
  cp direct-input/SHA256SUMS direct-input/*.sha direct-results/
  failed=0
  for f in direct-input/*.mp4 direct-input/*.webm; do
    log=direct-results/$(basename "$f")
    if ! bash tools/player/direct.sh "$f" --trace --smoke 120 > "$log.txt" 2> "$log.err"; then failed=1; fi
    cat "$log.err"
    tail -1 "$log.txt"
    python3 - "$f" "$log.txt" <<'PY' || failed=1
import json, sys
from pathlib import Path
p = Path(sys.argv[1])
data = json.loads(Path(sys.argv[2]).read_text().splitlines()[-1])
s = data["stream"]
assert data["smokePassed"] and s["cleanEnd"] and not s["invalid"]
assert s["codecID"] == (1 if p.stem.startswith("av1") else 9)
assert s["framesRead"] == 300 and 1 <= s["queuePeak"] <= 3
pixels = 3840 * 2160 if p.stem.endswith("-uhd") else 1280 * 720
assert s["pending"] == 0
assert s["payloadBytes"] == 300 * pixels * 3 // 2 * (2 if "-10" in p.stem else 1)
assert s["planeSHA256"] == Path(str(p)+".raw.sha").read_text().strip()
assert data["peakInFlight"] <= 2 and data["distinctFreshPTS"] >= 30
assert s["skippedLate"] + data["freshTicks"] == 300
PY
  done
  rc=0
  printf WXF1 | build/XePlayer --stream --smoke 5 > direct-results/truncated.txt || rc=$?
  test "$rc" -eq 1
  grep -q '"invalid":true' direct-results/truncated.txt
  # A valid terminator can arrive well before the final presentation deadline.
  rc=0
  python3 - <<'PYTHON' | build/XePlayer --stream --smoke 3 > direct-results/pending.txt || rc=$?
import struct, sys
for pts in (0, 200000, 500000, 15000000):
    sys.stdout.buffer.write(struct.pack("<4sIIIIIq", b"WXF1", 128, 128, 8, 709, 1, pts))
    sys.stdout.buffer.write(bytes(128*128*3//2))
sys.stdout.buffer.write(b"END1" + bytes(28))
PYTHON
  test "$rc" -eq 1
  grep -q '"pending":1' direct-results/pending.txt
  grep -q '"cleanEnd":true' direct-results/pending.txt
  grep -q '"smokePassed":false' direct-results/pending.txt
  exit "$failed"
  ;;
*) exit 2 ;;
esac
