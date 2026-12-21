#!/bin/bash
set -euo pipefail
mkdir -p "$1"
for spec in 720-30 1080-30 1080-60 1440-30 1440-60 2160-24 2160-30 2160-60; do
    h=${spec%-*}
    fps=${spec#*-}
    n=$((fps * 3))
    if [[ $h == 720 ]]; then n=300; fi
    for codec in av1 vp9; do
        args=(-c:v libaom-av1 -usage realtime)
        if [[ $codec == vp9 ]]; then args=(-c:v libvpx-vp9 -deadline realtime); fi
        for bits in 8 10; do
            fmt=yuv420p
            raw=nv12
            if [[ $bits == 10 ]]; then fmt=yuv420p10le; raw=p010le; fi
            file="$1/$codec-$bits-$spec.webm"
            ffmpeg -nostdin -v error -f lavfi -i "testsrc2=size=$((h*16/9))x$h:rate=$fps,format=$fmt" \
              -frames:v "$n" "${args[@]}" -cpu-used 8 -threads 3 -lag-in-frames 0 -g 60 -crf 36 \
              -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
            ffmpeg -nostdin -v error -xerror -hwaccel none -i "$file" -fps_mode passthrough \
              -pix_fmt "$raw" -f rawvideo - | sha256sum | cut -d' ' -f1 > "$file.sha"
        done
    done
done
