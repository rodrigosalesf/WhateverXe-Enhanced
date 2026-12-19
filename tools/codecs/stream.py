"""Local AV1 / VP8 / VP9 SDR video to blocking WXF1 stdout. CPU decode and packing.

Each little-endian header is followed by tightly packed Y and interleaved UV
planes. The depth indicates NV12 (8) or P010 (10). Only END1 signals success.
"""

from fractions import Fraction
from pathlib import Path
import signal
import struct
import sys

import av
from av.sidedata.sidedata import SideDataContainer
from av.video.reformatter import VideoReformatter


HEADER = struct.Struct("<4sIIIIIq")
MATRICES = {1: 709, 5: 601, 6: 601, 9: 2020}
DEPTH = {"yuv420p": 8, "yuv420p10le": 10}
CODECS = {"libdav1d": 1, "vp8": 8, "libvpx": 8, "vp9": 9, "libvpx-vp9": 9}


def dimensions(w, h):
    if not (0 < w <= 3840 and 0 < h <= 2160) or w % 2 or h % 2:
        raise ValueError(f"unsupported dimensions {w}x{h}")


def check_color(ctx):
    # AVColorTransferCharacteristic 16 and 18 are PQ and HLG.
    if ctx.color_range == 2 or ctx.color_trc in (16, 18):
        raise ValueError("full range or HDR metadata")


def packed_plane(plane, stride, rows):
    data = memoryview(plane)
    step = plane.line_size
    if step < stride or len(data) < rows * step:
        raise ValueError("short plane")
    if step == stride:
        return data[: rows * stride]
    return b"".join(data[i : i + stride] for i in range(0, rows * step, step))


def emit(path, out):
    if not path.is_file():
        raise ValueError("expected a regular video file")
    count = 0
    previous = -1
    with av.open(str(path.resolve()), options={"protocol_whitelist": "file"}) as container:
        if not {"mp4", "webm"}.intersection(container.format.name.split(",")):
            raise ValueError("expected MP4 or WebM")
        video = next(iter(container.streams.video), None)
        if video is None or video.codec_context.name not in CODECS:
            raise ValueError("expected AV1, VP8 or VP9")
        ctx = video.codec_context
        dimensions(ctx.width, ctx.height)
        check_color(ctx)
        ctx.thread_count = 2
        ctx.options = {"err_detect": "explode", "max_pixels": str(3840 * 2160)}
        codec = CODECS[ctx.name]
        print(f"software decoder={ctx.name} av={av.__version__}", file=sys.stderr)
        repack = VideoReformatter()
        for frame in container.decode(video):
            w, h = frame.width, frame.height
            dimensions(w, h)
            check_color(ctx)
            if frame.is_corrupt or frame.interlaced_frame or frame.rotation:
                raise ValueError("corrupt, interlaced or rotated video")
            # PyAV 16 caches frame.side_data on the frame, and its container
            # retains the frame. Inspect a temporary view to avoid retaining
            # whole UHD pictures until cyclic collection.
            if any(
                s.type.name
                in (
                    "MASTERING_DISPLAY_METADATA",
                    "CONTENT_LIGHT_LEVEL",
                    "DYNAMIC_HDR_PLUS",
                    "DYNAMIC_HDR_VIVID",
                    "DOVI_RPU_BUFFER",
                    "DOVI_METADATA",
                )
                for s in SideDataContainer(frame)
            ):
                raise ValueError("HDR side data")
            bits = DEPTH.get(frame.format.name)
            if bits is None or (codec == 8 and bits != 8) or frame.color_range != 1:
                raise ValueError(
                    f"expected limited SDR 420, got {frame.format.name} range={frame.color_range}"
                )
            matrix = MATRICES.get(frame.colorspace)
            if matrix is None:
                if frame.colorspace != 2:
                    raise ValueError(f"unsupported matrix {frame.colorspace}")
                matrix = 601 if h <= 576 else 709
                if not count:
                    print(f"unspecified matrix, assuming {matrix}", file=sys.stderr)
            if frame.pts is None or not frame.time_base:
                raise ValueError("missing PTS")
            absolute = Fraction(frame.pts) * frame.time_base
            if count == 0:
                origin = absolute
            pts = round((absolute - origin) * 1_000_000)
            if pts <= previous:
                raise ValueError("non-increasing PTS")
            previous = pts
            converted = repack.reformat(frame, format="nv12" if bits == 8 else "p010le")
            stride = w if bits == 8 else 2 * w
            out.write(HEADER.pack(b"WXF1", w, h, bits, matrix, codec, pts))
            for plane, rows in zip(converted.planes, (h, h // 2), strict=True):
                out.write(packed_plane(plane, stride, rows))
            count += 1
        if not count or (video.frames and video.frames != count):
            raise ValueError(f"decoded {count} frames, expected {video.frames or 'nonempty'}")
    return count


def main():
    if len(sys.argv) != 2:
        raise ValueError("usage: stream.py FILE")
    # Matroska demux can report premature EOF as a log and finish normally.
    av.logging.set_level(av.logging.ERROR)
    with av.logging.Capture(local=False) as errors:
        count = emit(Path(sys.argv[1]), sys.stdout.buffer)
    if errors:
        raise ValueError(errors[0][-1])
    sys.stdout.buffer.write(HEADER.pack(b"END1", 0, 0, 0, 0, 0, 0))
    sys.stdout.buffer.flush()
    print(f"frames={count} cpu_repack=1", file=sys.stderr)


if __name__ == "__main__":
    # The launcher distinguishes reader cancellation from decoder failure.
    signal.signal(signal.SIGPIPE, signal.SIG_DFL)
    try:
        main()
    except (ValueError, OSError, av.error.FFmpegError, struct.error) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
