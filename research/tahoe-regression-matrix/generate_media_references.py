#!/usr/bin/env python3
"""Generate unprotected software-coded references and decoded frame hashes."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path, help="new directory for the generated reference set")
root = parser.parse_args().output.resolve()
root.mkdir(parents=True)
codecs = [
    ("h264", "yuv420p", "mp4", ["-c:v", "libx264", "-preset", "ultrafast", "-profile:v", "high", "-8x8dct", "1"]),
    ("hevc-main", "yuv420p", "mp4", ["-c:v", "libx265", "-preset", "ultrafast", "-profile:v", "main",
                                       "-x265-params", "pools=2:frame-threads=1:log-level=error", "-tag:v", "hvc1"]),
    ("hevc-main10", "yuv420p10le", "mp4", ["-c:v", "libx265", "-preset", "ultrafast", "-profile:v", "main10",
                                           "-x265-params", "pools=2:frame-threads=1:log-level=error", "-tag:v", "hvc1"]),
    ("vp8", "yuv420p", "webm", ["-c:v", "libvpx", "-deadline", "realtime", "-cpu-used", "8"]),
    ("vp9-p0", "yuv420p", "webm", ["-c:v", "libvpx-vp9", "-profile:v", "0", "-deadline", "realtime", "-cpu-used", "8", "-row-mt", "1"]),
    ("vp9-p2", "yuv420p10le", "webm", ["-c:v", "libvpx-vp9", "-profile:v", "2", "-deadline", "realtime", "-cpu-used", "8", "-row-mt", "1"]),
    ("av1", "yuv420p", "mp4", ["-c:v", "libaom-av1", "-cpu-used", "8", "-usage", "realtime", "-row-mt", "1"]),
]
sizes = [(1920, 1080), (3840, 2160)]
rates = [30, 60]

def prepare(job):
    (name, pixel_format, container, encoder), (width, height), rate = job
    output = root / f"{name}-{height}p{rate}.{container}"
    video = f"testsrc2=size={width}x{height}:rate={rate},format={pixel_format}"
    command = ["ffmpeg", "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-filter_threads", "1",
               "-f", "lavfi", "-i", video, "-frames:v", str(rate), "-an", "-color_range", "tv",
               "-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
               "-threads", "2", *encoder, str(output)]
    subprocess.run(command, check=True, capture_output=True, timeout=150)
    inspect = ["ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0", "-show_entries",
               "stream=codec_name,profile,width,height,pix_fmt,avg_frame_rate,nb_read_frames,color_range",
               "-of", "json", str(output)]
    stream, = json.loads(subprocess.check_output(inspect, timeout=90))["streams"]
    if (stream["width"], stream["height"], stream["pix_fmt"], int(stream["nb_read_frames"])) != (
        width, height, pixel_format, rate
    ):
        raise ValueError(stream)
    return {"file": output.name, "sha256": hashlib.sha256(output.read_bytes()).hexdigest(), **stream}

def decode_reference(stream):
    source = root / stream["file"]
    target = root / "decoded" / (source.stem + ".framehash")
    args = ["ffmpeg", "-hide_banner", "-nostdin", "-v", "info", "-benchmark", "-hwaccel", "none",
            "-threads", "2", "-i", str(source), "-map", "0:v:0", "-f", "framehash",
            "-hash", "sha256", str(target)]
    result = subprocess.run(args, capture_output=True, text=True, check=True, timeout=90)
    frames = [row for row in target.read_text().splitlines() if row and not row.startswith("#")]
    if len(frames) != int(stream["nb_read_frames"]):
        raise ValueError(source.name)
    times = re.search(r"utime=([0-9.]+)s stime=([0-9.]+)s rtime=([0-9.]+)s", result.stderr)
    rss = re.search(r"maxrss=(\d+)\s*(?:KiB|kB)", result.stderr)
    stream["software_reference"] = {
        "frames": len(frames),
        "framehash": target.name,
        "user_seconds": float(times[1]) if times else None,
        "system_seconds": float(times[2]) if times else None,
        "wall_seconds": float(times[3]) if times else None,
        "max_rss_kib": int(rss[1]) if rss else None,
    }


jobs = [(codec, size, rate) for codec in codecs for size in sizes for rate in rates]
with ThreadPoolExecutor(max_workers=2) as pool:
    results = list(pool.map(prepare, jobs))

# Measure serially so simultaneous reference encodes do not distort timing.
(root / "decoded").mkdir()
for stream in results:
    decode_reference(stream)
version = subprocess.check_output(["ffmpeg", "-version"], text=True).splitlines()[0]
(root / "matrix.json").write_text(json.dumps({"generator": version, "samples": results}, indent=2) + "\n")
print(f"Generated and decoded {len(results)} software reference streams")
