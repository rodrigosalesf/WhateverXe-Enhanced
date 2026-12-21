#!/bin/bash
# Linux packaging step. Decode the final encoded file using FFmpeg native CPU
# decoders and sample its planar output independently of VideoToolbox.
set -euo pipefail
out=${1:?destination}
mkdir -p "$out"
for spec in h264-1080-60 h264-2160-30 h264-2160-60 hevc-1080-60 hevc-2160-60 main10-2160-30 main10-2160-60; do
    IFS=- read -r profile height rate <<< "$spec"
    width=$((height * 16 / 9))
    fmt=yuv420p
    decoder=hevc
    enc=(-c:v libx265 -tag:v hvc1 -x265-params pools=2:frame-threads=2:log-level=error)
    if [[ $profile == h264 ]]; then
        enc=(-c:v libx264 -threads 3)
        decoder=h264
    elif [[ $profile == main10 ]]; then
        fmt=yuv420p10le
    fi
    file="$out/$spec.mp4"
    ffmpeg -v error -nostdin -n -f lavfi -i "testsrc2=size=${width}x$height:rate=$rate,format=$fmt" \
        -frames:v "$((rate*3))" "${enc[@]}" -crf 27 -preset ultrafast -bf 0 -g "$rate" \
        -color_range tv -colorspace bt709 -color_trc bt709 -color_primaries bt709 "$file"
    python3 - "$file" "$width" "$height" "$rate" "$fmt" "$decoder" > "$file.pix" <<'PY'
import hashlib
import json
import subprocess
import sys
from fractions import Fraction

path, width, height, fps, fmt, codec = sys.argv[1:]
width, height, fps = map(int, (width, height, fps))
probe = json.loads(subprocess.check_output([
    "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
    "stream=pix_fmt,time_base,width,height,codec_name:packet=pts", "-of", "json", path,
]))
stream, = probe["streams"]
pts = [int(pkt["pts"]) * Fraction(stream["time_base"]) for pkt in probe["packets"]]
if (stream["codec_name"] != codec or stream["pix_fmt"] != fmt
        or (stream["width"], stream["height"]) != (width, height)
        or pts != [Fraction(i, fps) for i in range(fps * 3)]):
    raise SystemExit("Unexpected codec, geometry, format or PTS")
step = 1 if fmt == "yuv420p" else 2
size = width * height
offsets = []
for plane, w, h in [(0, width, height), (1, width // 2, height // 2)]:
    for y in range(8):
        for x in range(8):
            pos = (y * (h - 1) // 7) * w + x * (w - 1) // 7
            offsets.extend([size + pos, size + size // 4 + pos] if plane else [pos])
with open(path, "rb") as media:
    print("SHA256", hashlib.sha256(media.read()).hexdigest())
with subprocess.Popen([
    "ffmpeg", "-nostdin", "-v", "error", "-xerror", "-threads", "2", "-c:v", codec,
    "-i", path, "-f", "rawvideo", "-pix_fmt", fmt, "-threads", "1", "-",
], stdout=subprocess.PIPE) as proc:
    for stamp in pts:
        frame = proc.stdout.read(size * 3 * step // 2)
        if len(frame) != size * 3 * step // 2:
            raise SystemExit("Short decoded frame")
        print("PIX", f"0:{stamp.numerator}/{stamp.denominator}", *(
            int.from_bytes(frame[i*step:(i+1)*step], "little") for i in offsets
        ))
    if proc.stdout.read(1) or proc.wait():
        raise SystemExit("Unexpected decoded length or FFmpeg failure")
PY
done
