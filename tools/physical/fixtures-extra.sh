#!/bin/bash
set -euo pipefail
out=${1:?clips}
# Match the plane order used by the three independent linear textures.
for file in "$out"/*.webm; do
    fmt=yuv420p
    if [[ $file == *-10-* ]]; then fmt=yuv420p10le; fi
    ffmpeg -nostdin -v error -xerror -hwaccel none -i "$file" -fps_mode passthrough \
      -pix_fmt "$fmt" -f rawvideo - | sha256sum | cut -d' ' -f1 > "$file.planar"
done
ffmpeg -nostdin -v error -f lavfi -i 'sine=frequency=440:duration=10' -c:a aac -b:a 128k "$out/tone.m4a"
for codec in av1 vp8 vp9; do
    args=(-c:v libvpx -deadline realtime -auto-alt-ref 0)
    if [[ $codec == vp9 ]]; then args=(-c:v libvpx-vp9 -deadline realtime -auto-alt-ref 0); fi
    if [[ $codec == av1 ]]; then args=(-c:v libaom-av1 -usage realtime); fi
    ffmpeg -nostdin -v error -f lavfi -i testsrc2=size=640x360:rate=30 -frames:v 30 \
      "${args[@]}" -threads 2 -lag-in-frames 0 -cpu-used 8 -pix_fmt yuv420p -f ivf "$out/$codec.ivf"
    if [[ $codec != vp8 ]]; then
        ffmpeg -nostdin -v error -i "$out/$codec.ivf" -c copy -movflags +faststart "$out/$codec.fixture.mp4"
        python3 - "$out/$codec" <<'PY'
import pathlib,sys
name = sys.argv[1]
data = pathlib.Path(name+".fixture.mp4").read_bytes()
tag = b"av1C" if name.endswith("av1") else b"vpcC"
i = data.index(tag)
length = int.from_bytes(data[i-4:i],"big")
assert 8 < length <= 4096 and i-4+length <= len(data)
pathlib.Path(name+".ivf.config").write_bytes(data[i+4:i-4+length])
PY
    fi
done
