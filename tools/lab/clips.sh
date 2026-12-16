#!/bin/bash
set -euo pipefail
target=${1:?pasta nova}
duration=${2:-10}
[[ "$duration" =~ ^[1-9][0-9]*$ ]] || exit 2
mkdir "$target"
for entry in 1920x1080-30 1920x1080-60 2560x1440-60 3840x2160-30 3840x2160-60; do
    size=${entry%-*}; rate=${entry#*-}
    for enc in avc hevc main10; do
        pix=yuv420p
        case "$enc" in
            avc) codec=(-c:v libx264 -bf 3);;
            hevc) codec=(-c:v libx265 -tag:v hvc1 -x265-params pools=4:bframes=3);;
            main10) codec=(-c:v libx265 -tag:v hvc1 -x265-params pools=4:bframes=3); pix=yuv420p10le;;
        esac
        ffmpeg -v error -nostdin -n -f lavfi -i "testsrc2=size=$size:rate=$rate:duration=$duration,format=$pix" "${codec[@]}" -preset ultrafast -crf 22 -g 24 "$target/$entry-$enc.mp4"
    done
done
