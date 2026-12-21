#!/usr/bin/env bash
# Standalone source, no B frames. Keep the short EOF control intact.
set -euo pipefail
case "${1:?generate or measure}" in
generate)
  mkdir -p build/long
  file=build/long/source.mov
  ffmpeg -v error -nostdin -y -f lavfi -i testsrc2=size=3840x2160:rate=60 \
    -frames:v 3600 -c:v libx264 -threads 3 -preset ultrafast -crf 34 -bf 0 -g 60 \
    -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
  wc -c "$file"
  test "$(wc -c < "$file")" -le 536870912
  test "$(ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=nb_read_frames -of csv=p=0 "$file")" = 3600
  (cd build/long && sha256sum source.mov > SHA256SUMS)
  ;;
measure)
  cd build
  mkdir -p results
  (cd long && shasum -a 256 -c SHA256SUMS)
  id=$(./probe --select-device)
  # Exercise the same render pipeline in separate processes. This is a
  # disk-backed shader library, not a Binary Archive pipeline cache hit.
  failed=0
  ./XePlayer --gpu "$id" --smoke 8 long/source.mov | tee results/window-runtime.txt || failed=1
  for count in 300 1000 3600; do
    /usr/bin/time -l ./probe --video709-software-tuned-quad-split-pair "$id" "$count" 2 nv12 check long/source.mov \
      2>&1 | tee "results/offscreen-$count.txt" || { failed=1; break; }
  done
  /usr/bin/time -l ./XePlayer --gpu "$id" --library XePlayer.metallib --trace --smoke 60 long/source.mov 2>&1 | tee results/window-60.txt | grep -vE "^[0-9]+," || failed=1
  grep -E "^(frame,|[0-9]+,)" results/window-60.txt > results/frames.csv || failed=1
  exit "$failed"
  ;;
*) exit 2 ;;
esac
