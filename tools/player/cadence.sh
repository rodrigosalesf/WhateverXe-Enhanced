#!/usr/bin/env bash
set -euo pipefail
mkdir -p inputs
case "$1" in
generate)
  for spec in 2160-60-60 2160-60-15 2160-30-30 2160-24-24 1440-60-60 1440-30-30 1080-60-60 1080-30-30; do
    IFS=- read -r h fps g <<< "$spec"
    ffmpeg -v error -nostdin -f lavfi -i "testsrc2=size=$((h*16/9))x$h:rate=$fps" \
      -frames:v "$((fps*22))" -c:v libx264 -threads 3 -preset ultrafast -crf 34 -bf 0 -g "$g" -sc_threshold 0 \
      -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "inputs/$spec.mov"
    ffprobe -v error -select_streams v:0 -show_entries frame=key_frame,pts_time -of csv=p=0 "inputs/$spec.mov" > "inputs/$spec.csv"
  done
  for name in vp9 av1; do
    opts=(-c:v libvpx-vp9 -deadline realtime -cpu-used 8)
    if [[ "$name" == av1 ]]; then opts=(-c:v libaom-av1 -usage realtime -cpu-used 8); fi
    for bits in 8 10; do
      fmt=yuv420p
      if [[ "$bits" == 10 ]]; then fmt=yuv420p10le; fi
      ffmpeg -v error -nostdin -f lavfi -i testsrc2=size=1280x720:rate=30:duration=10 \
        -f lavfi -i sine=frequency=440:duration=10 -threads 3 "${opts[@]}" -pix_fmt "$fmt" -c:a libopus "$name-$bits.webm"
      python3 tools/codecs/prepare.py "$name-$bits.webm" "inputs/$name-$bits.mp4"
    done
  done
  (cd inputs && sha256sum ./*.mov ./*.mp4 > SHA256SUMS)
  ;;
play)
  (cd inputs && shasum -a 256 -c SHA256SUMS)
  mkdir -p results
  cp inputs/*.csv inputs/SHA256SUMS results/
  failed=0
  test_clip() {
    local tag=$1 file=$2 seconds=$3
    shift 3
    ./XePlayer --trace --smoke "$seconds" "$@" "inputs/$file" >"results/$tag.txt" || failed=1
    tail -1 "results/$tag.txt"
  }
  for mode in 2160-60-60 1080-30-30 2160-60-15 1440-60-60 2160-24-24 1080-60-60 2160-30-30 1440-30-30; do
    test_clip "$mode" "$mode.mov" 20
  done
  test_clip half 2160-60-60.mov 20 --half-speed
  test_clip repeat 2160-60-60.mov 20
  for name in vp9 av1; do
    test_clip "$name-8" "$name-8.mp4" 8
    test_clip "$name-10" "$name-10.mp4" 8 --ten
  done
  exit "$failed"
  ;;
*) exit 2 ;;
esac
