"""Offscreen CPU demux + decode. Synthetic video, no presentation."""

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


def measure(source, frames, paced, continuous):
    started = time.monotonic()
    proc = subprocess.run(
        [
            *FF,
            "-benchmark",
            "-nostats",
            "-progress",
            "pipe:1",
            *(["-readrate", "1"] if paced else []),
            *([] if continuous else ["-stream_loop", "-1"]),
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
    if int(progress["dup_frames"]) or int(progress["drop_frames"]):
        raise RuntimeError(progress)
    cpu = re.search(r"utime=([0-9.]+)s stime=([0-9.]+)s", proc.stderr)
    peak = re.search(r"maxrss=(\d+)KiB", proc.stderr)
    return dict(
        frames=frames,
        user_s=float(cpu[1]) if cpu else None,
        system_s=float(cpu[2]) if cpu else None,
        output_us=int(progress["out_time_us"]),
        mux_duplicates=int(progress["dup_frames"]),
        mux_drops=int(progress["drop_frames"]),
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
    p.add_argument(
        "--continuous",
        action="store_true",
        help="encode the longest requested sequence once per mode and never loop the input",
    )
    args = p.parse_args()
    if min(args.frames) < 1 or (args.ten and args.codec == "avc"):
        p.error("Use positive frame counts and 8-bit AVC")
    source_frames = max(args.frames) if args.continuous else 30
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
                    str(source_frames),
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
                        "stream=codec_name,profile,pix_fmt,width,height,r_frame_rate,nb_frames",
                        "-of",
                        "json",
                        src,
                    ]
                )
            )["streams"][0]
            if (
                stream["pix_fmt"] != fmt
                or stream["r_frame_rate"] != f"{hz}/1"
                or int(stream["nb_frames"]) != source_frames
                or (stream["width"], stream["height"]) != (w, h)
                or stream["codec_name"] != ("h264" if args.codec == "avc" else args.codec)
            ):
                raise RuntimeError(stream)
            # Long UHD clips can exceed RAM. Keep hashing outside the decode measurement.
            digest = hashlib.sha256()
            with src.open("rb") as video:
                for block in iter(lambda: video.read(1024 * 1024), b""):
                    digest.update(block)
            for frames in args.frames:
                row = {
                    **stream,
                    **measure(src, frames, args.paced, args.continuous),
                    "continuous": args.continuous,
                    "paced_input": args.paced,
                    "source_sha256": digest.hexdigest(),
                    "ffmpeg": version,
                }
                if writer is None:
                    writer = csv.DictWriter(out, fieldnames=row)
                    writer.writeheader()
                writer.writerow(row)
                out.flush()


if __name__ == "__main__":
    run()
