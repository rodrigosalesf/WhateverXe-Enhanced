#!/usr/bin/env bash
# Closed GOPs without reordered frames for decode-order verification.
set -euo pipefail
out=${1:?output directory}
mkdir -p "$out"
ffmpeg -version > "$out/ffmpeg.txt"
tags709=setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv
verify_tags() {
  local tags
  tags=$(ffprobe -v error -select_streams v:0 -show_entries stream=color_space,color_transfer,color_primaries -of csv=p=0 "$1")
  echo "$1 $tags"
  test "$tags" = "$2"
}
for spec in 1920x1080:30 1920x1080:60 2560x1440:30 2560x1440:60 3840x2160:24 3840x2160:30 3840x2160:60; do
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
    ffmpeg -v error -nostdin -y -f lavfi -i "testsrc2=size=${spec%:*}:rate=${spec#*:},format=$fmt,$tags709" \
      -frames:v "$frames" "${enc[@]}" -preset ultrafast -bf 0 -g 30 -color_range tv \
      -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
    verify_tags "$file" bt709,bt709,bt709
    ffprobe -v error -select_streams v:0 -show_entries stream=codec_name,profile,width,height,pix_fmt,color_space,r_frame_rate,nb_frames -of csv "$file"
    ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
    test "$(grep -c '^0,' "$file.md5")" = "$frames"
  done
done

# AVAssetReader demux support is a separate boundary from decoder support.
file="$out/vp9-1920x1080-30.mp4"
ffmpeg -v error -nostdin -y -f lavfi -i "testsrc2=size=1920x1080:rate=30,$tags709" \
  -frames:v 12 -c:v libvpx-vp9 -threads 2 -deadline realtime -cpu-used 8 -lag-in-frames 0 \
  -auto-alt-ref 0 -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
verify_tags "$file" bt709,bt709,bt709
ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
test "$(grep -c '^0,' "$file.md5")" = 12

# SDR BT.2020 non-constant luminance. Keep the transfer distinct from PQ and HLG.
file="$out/main10-bt2020-1920x1080-30.mp4"
ffmpeg -v error -nostdin -y -f lavfi -i testsrc2=size=1920x1080:rate=30,format=yuv420p10le,setparams=color_primaries=bt2020:color_trc=bt2020-10:colorspace=bt2020nc:range=tv \
  -frames:v 12 -c:v libx265 -tag:v hvc1 -x265-params pools=none:frame-threads=1:log-level=error \
  -preset ultrafast -bf 0 -color_range tv -colorspace bt2020nc -color_trc bt2020-10 -color_primaries bt2020 "$file"
verify_tags "$file" bt2020nc,bt2020-10,bt2020
ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
test "$(grep -c '^0,' "$file.md5")" = 12

# AV1 Main profile in ISO BMFF, no hidden lookahead frames.
file="$out/av1-1920x1080-30.mp4"
ffmpeg -v error -nostdin -y -f lavfi -i "testsrc2=size=1920x1080:rate=30,$tags709" \
  -frames:v 12 -c:v libaom-av1 -threads 2 -cpu-used 8 -lag-in-frames 0 -crf 35 \
  -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
verify_tags "$file" bt709,bt709,bt709
ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
test "$(grep -c '^0,' "$file.md5")" = 12

for codec in vp9 av1; do
  file="$out/$codec-10bit-1920x1080-30.mp4"
  enc=(-c:v libvpx-vp9 -profile:v 2 -deadline realtime -auto-alt-ref 0)
  if [[ $codec == av1 ]]; then enc=(-c:v libaom-av1 -crf 35); fi
  ffmpeg -v error -nostdin -y -f lavfi -i "testsrc2=size=1920x1080:rate=30,format=yuv420p10le,$tags709" \
    -frames:v 12 "${enc[@]}" -threads 2 -cpu-used 8 -lag-in-frames 0 \
    -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
  verify_tags "$file" bt709,bt709,bt709
  test "$(ffprobe -v error -select_streams v:0 -show_entries stream=pix_fmt -of csv=p=0 "$file")" = yuv420p10le
  ffmpeg -v error -xerror -threads 2 -i "$file" -f framemd5 -y "$file.md5"
  test "$(grep -c '^0,' "$file.md5")" = 12
done
