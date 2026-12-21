#!/usr/bin/env bash
# From repository root. Exercise conversion with audio, assert decoded frame count,
# codec and bit depth, and reject an existing destination, unsupported and corrupt files.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for name in vp9 av1; do
  opts=(-c:v libvpx-vp9 -deadline realtime -cpu-used 8)
  if [[ "$name" = av1 ]]; then opts=(-c:v libaom-av1 -cpu-used 8); fi
  for fmt in yuv420p yuv420p10le; do
    src="$tmp/$name-$fmt.webm"
    dest="$src.mp4"
    ffmpeg -v error -filter_threads 1 -f lavfi -i "testsrc2=size=640x360:rate=30:duration=1" -f lavfi -i "sine=duration=1" "${opts[@]}" -threads 2 -pix_fmt "$fmt" -c:a libopus "$src"
    python3 tools/codecs/prepare.py "$src" "$dest"
    probe=$(ffprobe -v error -count_frames -show_entries stream=codec_name,nb_read_frames,pix_fmt -of csv=p=0 "$dest")
    echo "$probe"
    target=h264
    if [[ "$fmt" = yuv420p10le ]]; then target=hevc; fi
    grep -Fxq "$target,$fmt,30" <<<"$probe"
    grep -Eq '^aac,[1-9][0-9]*$' <<<"$probe"
    if python3 tools/codecs/prepare.py "$src" "$dest"; then exit 1; fi
  done
done
touch "$tmp/invalid.webm"
for bad in "$tmp/invalid.webm" "$dest"; do
  if python3 tools/codecs/prepare.py "$bad" "$tmp/failed.mp4"; then exit 1; fi
  test ! -e "$tmp/failed.mp4"
done
echo PASS
