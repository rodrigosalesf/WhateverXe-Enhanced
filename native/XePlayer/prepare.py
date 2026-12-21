"""Offline CPU conversion of local VP9/AV1 SDR 4:2:0 video for AVPlayer.

Select the first video and optional first audio. Output is a new lossy MP4
(H.264 or HEVC Main10 + AAC). Requires FFmpeg 6+ with libx264 / libx265.
With --gop, make a fast-decode AVC proxy from 8-bit AVC instead.
No HDR tone mapping, subtitles, real-time guarantee or hardware decode.
"""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from executables import FFMPEG, FFPROBE


def probe(path):
    return json.loads(
        subprocess.check_output(
            [
                FFPROBE,
                "-v",
                "error",
                "-protocol_whitelist",
                "file",
                "-select_streams",
                "V:0",
                "-show_entries",
                "stream=codec_name,profile,width,height,pix_fmt,color_transfer",
                "-of",
                "json",
                path,
            ]
        )
    )["streams"]


def prepare(source, output, gop=None):
    streams = probe(source)
    if gop is not None:
        if gop not in (15, 60):
            raise ValueError("expected GOP 15 or 60")
        if not streams or streams[0]["codec_name"] != "h264" or streams[0]["pix_fmt"] != "yuv420p":
            raise ValueError("expected 8-bit 4:2:0 H.264")
    elif not streams or streams[0]["codec_name"] not in ("vp9", "av1"):
        raise ValueError("expected VP9 or AV1")
    stream = streams[0]
    fmt = stream["pix_fmt"]
    if fmt not in ("yuv420p", "yuv420p10le") or stream.get("color_transfer") in (
        "smpte2084",
        "arib-std-b67",
    ):
        raise ValueError("expected 8/10-bit SDR 4:2:0")
    ten = fmt == "yuv420p10le"
    encoder = (
        ["libx265", "-tag:v", "hvc1", "-x265-params", "pools=none:frame-threads=1:log-level=error"]
        if ten
        else ["libx264"]
    )
    tuning = ["-crf", "18", "-preset", "veryfast"]
    if gop is not None:
        # Same encoder settings for both controls. No forced frame rate.
        tuning = [
            "-crf",
            "28",
            "-preset",
            "ultrafast",
            "-bf",
            "0",
            "-g",
            str(gop),
            "-sc_threshold",
            "0",
        ]
    with tempfile.TemporaryDirectory(dir=output.parent) as folder:
        tmp = Path(folder) / "converted.mp4"
        subprocess.run(
            [
                FFMPEG,
                "-v",
                "error",
                "-nostdin",
                "-xerror",
                "-n",
                "-protocol_whitelist",
                "file",
                "-hwaccel",
                "none",
                "-threads",
                "2",
                "-i",
                source,
                "-map",
                "0:V:0",
                "-map",
                "0:a:0?",
                "-fps_mode",
                "passthrough",
                "-c:v",
                *encoder,
                "-pix_fmt",
                fmt,
                *tuning,
                "-threads:v",
                "2",
                "-c:a",
                "aac",
                "-b:a",
                "192k",
                "-movflags",
                "+faststart",
                tmp,
            ],
            check=True,
        )
        decoded = probe(tmp)
        if (
            not decoded
            or decoded[0]["pix_fmt"] != fmt
            or decoded[0]["codec_name"] != ("hevc" if ten else "h264")
        ):
            raise ValueError("missing video or unexpected output format")
        # Publish the completed file atomically without replacing a concurrent output.
        os.link(tmp, output)
        print(json.dumps({"source": stream, "converted": decoded[0], "mode": "software-transcode"}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--gop", type=int, choices=(15, 60), help="AVC proxy keyframe interval")
    args = parser.parse_args()
    if not args.source.is_file() or args.output.suffix.lower() != ".mp4" or args.output.exists():
        parser.error("provide an existing local video and a new .mp4 path")
    try:
        prepare(args.source.absolute(), args.output.absolute(), args.gop)
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")
