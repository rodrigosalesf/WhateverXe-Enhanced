"""Offscreen CPU demux + decode. Loop a 30-frame synthetic clip, no presentation."""

import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
import time

from executables import FFMPEG, FFPROBE


FORMATS = {
    "avc": "libx264 -preset ultrafast",
    "hevc": "libx265 -preset ultrafast -x265-params pools=none:frame-threads=1",
    "vp9": "libvpx-vp9 -deadline realtime -cpu-used 8",
    "av1": "libaom-av1 -usage realtime -cpu-used 8",
}
MATRIX = [
    (1920, 1080, 30),
    (1920, 1080, 60),
    (2560, 1440, 30),
    (2560, 1440, 60),
    (3840, 2160, 24),
    (3840, 2160, 30),
    (3840, 2160, 60),
]
FF = [FFMPEG, "-hide_banner", "-nostdin", "-xerror", "-filter_threads", "1"]


def measure(source, frames, paced):
    started = time.monotonic()
    proc = subprocess.run(
        [
            *FF,
            "-benchmark",
            "-nostats",
            "-progress",
            "pipe:1",
            *(["-readrate", "1"] if paced else []),
            "-stream_loop",
            "-1",
            "-hwaccel",
            "none",
            "-threads",
            "2",
            "-i",
            source,
            "-frames:v",
            str(frames),
            "-fps_mode",
            "passthrough",
            "-an",
            "-f",
            "null",
            "-",
        ],
        text=True,
        capture_output=True,
        check=False,
    )
    elapsed = time.monotonic() - started
    if proc.returncode:
        raise RuntimeError(proc.stderr)
    progress = dict(line.split("=", 1) for line in proc.stdout.splitlines())
    if int(progress["frame"]) != frames or progress["progress"] != "end":
        raise RuntimeError(proc.stdout)
    peak = re.search(r"maxrss=(\d+)KiB", proc.stderr)
    return dict(
        frames=frames,
        wall_s=round(elapsed, 4),
        fps=round(frames / elapsed, 3),
        peak_kib=int(peak[1]) if peak else None,
    )


def run():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    p.add_argument("--codec", choices=FORMATS, default="avc")
    p.add_argument("--ten", action="store_true")
    p.add_argument("--full", action="store_true", help="include lower resolutions and rates")
    p.add_argument("--frames", type=int, nargs="+", default=[300, 1000, 3600])
    p.add_argument("--paced", action="store_true", help="throttle demux to native input rate")
    args = p.parse_args()
    if min(args.frames) < 1 or (args.ten and args.codec == "avc"):
        p.error("Use positive frame counts and 8-bit AVC")
    version = subprocess.check_output([FFMPEG, "-version"], text=True).splitlines()[0]
    fmt = "yuv420p10le" if args.ten else "yuv420p"
    with tempfile.TemporaryDirectory() as tmp, args.output.open("x") as out:
        writer = None
        for w, h, hz in MATRIX if args.full else MATRIX[-1:]:
            src = Path(tmp) / f"{w}-{hz}.mp4"
            subprocess.run(
                [
                    *FF,
                    "-v",
                    "error",
                    "-f",
                    "lavfi",
                    "-i",
                    f"testsrc2=size={w}x{h}:rate={hz}",
                    "-frames:v",
                    "30",
                    "-pix_fmt",
                    fmt,
                    "-threads",
                    "2",
                    "-c:v",
                    *FORMATS[args.codec].split(),
                    src,
                ],
                check=True,
            )
            stream = json.loads(
                subprocess.check_output(
                    [
                        FFPROBE,
                        "-v",
                        "error",
                        "-show_entries",
                        "stream=codec_name,profile,pix_fmt,width,height,r_frame_rate",
                        "-of",
                        "json",
                        src,
                    ]
                )
            )["streams"][0]
            if stream["pix_fmt"] != fmt or stream["r_frame_rate"] != f"{hz}/1":
                raise RuntimeError(stream)
            digest = hashlib.sha256(src.read_bytes()).hexdigest()
            for frames in args.frames:
                row = {
                    **stream,
                    **measure(src, frames, args.paced),
                    "paced_input": args.paced,
                    "source_sha256": digest,
                    "ffmpeg": version,
                }
                if writer is None:
                    writer = csv.DictWriter(out, fieldnames=row)
                    writer.writeheader()
                writer.writerow(row)
                out.flush()


if __name__ == "__main__":
    run()
