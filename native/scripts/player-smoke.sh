#!/bin/bash
# Run in the wex application build directory. Opens a playback window.
set -euo pipefail
out=$(mktemp -d "${TMPDIR:-/tmp}/wex-player.XXXXXXXX")
echo "Video fixtures and JSON results in $out"
status=0
for codec in h264 hevc main10; do
  encoder=( -c:v libx264 )
  precision=()
  pix=yuv420p
  if [[ $codec != h264 ]]; then
    encoder=( -c:v libx265 -x265-params pools=2:frame-threads=2:log-level=error -tag:v hvc1 )
    if [[ $codec == main10 ]]; then
      pix=yuv420p10le
      precision=( --p010-fg )
    fi
  fi
  ffmpeg -hide_banner -loglevel error -f lavfi -i testsrc2=size=640x360:rate=24 -t 8 \
    "${encoder[@]}" -colorspace bt709 -color_trc bt709 -color_primaries bt709 \
    -pix_fmt "$pix" -an "$out/$codec.mp4"
  for mode in direct pooled; do
    engine=()
    if [[ $mode == pooled ]]; then engine=( --wex-graphics ); fi
    result="$out/$codec-$mode.json"
    ./XePlayer --smoke 3 --frame-gen Motion.metallib ${precision[@]+"${precision[@]}"} \
      ${engine[@]+"${engine[@]}"} "$out/$codec.mp4" >"$result" || status=1
    python3 - "$result" <<'PY' || status=1
import json, sys
r = json.load(open(sys.argv[1]))
g = r["frameGeneration"]
print(sys.argv[1], r["formats"], r["smokePassed"], g["presentedGenerated"], g["failures"])
if not r["smokePassed"] or g["failures"] or not g["presentedGenerated"]:
    sys.exit(1)
PY
  done
done
exit "$status"
