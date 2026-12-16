#!/usr/bin/env bash
set -euo pipefail
case "$1" in
generate)
  mkdir -p inputs
  ffmpeg -v error -nostdin -f lavfi -i testsrc2=size=3840x2160:rate=60 \
    -frames:v 3720 -c:v libx264 -threads 3 -preset ultrafast -crf 34 -bf 0 -g 60 \
    -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 source.mov
  sha256sum source.mov > inputs/source.sha
  for g in 60 15; do
    file="inputs/g$g.mp4"
    python3 tools/codecs/prepare.py --gop "$g" source.mov "$file"
    ffprobe -v error -select_streams v:0 -show_entries frame=key_frame,pts_time -of csv=p=0 "$file" > "inputs/g$g.csv"
    awk -F, -v g="$g" '$1~/^[01]$/ {if ($1!=(n%g==0) || ($2-n/60)^2>0.00000001) exit 1; n++} END{if (n!=3720)exit 1}' "inputs/g$g.csv"
    wc -c "$file"
  done
  (cd inputs && sha256sum ./*.mp4 > SHA256SUMS)
  ;;
play)
  (cd inputs && shasum -a 256 -c SHA256SUMS)
  mkdir -p results
  cp inputs/*.csv inputs/source.sha inputs/SHA256SUMS results/
  failed=0
  for trial in 1 2 3; do
    order=(60 15)
    if [[ $trial == 2 ]]; then order=(15 60); fi
    for g in "${order[@]}"; do
      log="results/g$g-$trial.txt"
      ./XePlayer --trace --smoke 60 "inputs/g$g.mp4" > "$log" || failed=1
      tail -1 "$log"
    done
  done
  exit "$failed"
  ;;
*) exit 2 ;;
esac
