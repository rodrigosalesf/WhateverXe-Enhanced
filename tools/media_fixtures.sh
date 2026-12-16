#!/usr/bin/env bash
# Closed GOPs without reordered frames for decode-order verification.
set -euo pipefail
out=${1:?output directory}
mkdir -p "$out"
ffmpeg -version > "$out/ffmpeg.txt"
for spec in 1920x1080:30 1920x1080:60 2560x1440:60 3840x2160:30 3840x2160:60; do
  for codec in h264 main main10; do
    fmt=yuv420p
    enc=(-c:v libx264 -threads 2)
    if [[ $codec != h264 ]]; then
      enc=(-c:v libx265 -tag:v hvc1 -x265-params pools=none:frame-threads=1:log-level=error)
      if [[ $codec == main10 ]]; then fmt=yuv420p10le; fi
    fi
    file="$out/$codec-${spec%:*}-${spec#*:}.mov"
    frames=12
    if [[ $spec == 1920x1080:60 && $codec == h264 ]]; then frames=1000; fi
    ffmpeg -v error -nostdin -y -f lavfi -i "testsrc2=size=${spec%:*}:rate=${spec#*:},format=$fmt" \
      -frames:v "$frames" "${enc[@]}" -preset ultrafast -bf 0 -g 30 -color_range tv \
      -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
    ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,profile,width,height,pix_fmt,color_space,r_frame_rate,nb_frames -of csv "$file"
    ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
    test "$(grep -c '^0,' "$file.md5")" = "$frames"
  done
done

# AVAssetReader demux support is a separate boundary from decoder support.
file="$out/vp9-1920x1080-30.mp4"
ffmpeg -v error -nostdin -y -f lavfi -i testsrc2=size=1920x1080:rate=30 \
  -frames:v 12 -c:v libvpx-vp9 -threads 2 -deadline realtime -cpu-used 8 -lag-in-frames 0 \
  -auto-alt-ref 0 -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
test "$(grep -c '^0,' "$file.md5")" = 12
