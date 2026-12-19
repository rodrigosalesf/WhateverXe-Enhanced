"""Run with Python 3.12 + requirements-stream.txt and FFmpeg 6+ on PATH."""

import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).with_name("stream.py")
END = b"END1" + bytes(28)


def command(*args):
    return subprocess.check_output(args)


class Streaming(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def clip(self, codec, suffix, bits=8, matrix="bt709", transfer="bt709", level="limited"):
        clip = self.root / ("test." + suffix)
        fmt = "yuv420p10le" if bits == 10 else "yuv420p"
        # Unaligned rows, nonzero origin and a gap in the presentation timeline.
        src = (
            f"testsrc2=size=318x182:duration=1:rate=7,format={fmt},"
            f"setparams=range={level}:colorspace={matrix}:color_trc={transfer}:color_primaries=bt709,"
            "setpts=PTS+3+gte(N\\,3)"
        )
        command(
            "ffmpeg",
            "-v",
            "error",
            "-y",
            "-copyts",
            "-f",
            "lavfi",
            "-i",
            src,
            "-fps_mode",
            "passthrough",
            "-threads",
            "2",
            "-c:v",
            codec,
            *(["-cpu-used", "8"] if codec != "libx264" else []),
            clip,
        )
        return clip

    def test_pixels_and_timestamps(self):
        for codec, number in [("libaom-av1", 1), ("libvpx", 8), ("libvpx-vp9", 9)]:
            formats = [(8, "nv12")] if number == 8 else [(8, "nv12"), (10, "p010le")]
            containers = ("webm",) if number == 8 else ("mp4", "webm")
            for bits, fmt in formats:
                for suffix in containers:
                    with self.subTest(codec=codec, bits=bits, suffix=suffix):
                        path = self.clip(codec, suffix, bits, "smpte170m" if number == 8 else "bt709")
                        data = command(sys.executable, SCRIPT, path)
                        reference = command(
                            "ffmpeg",
                            "-v",
                            "error",
                            "-i",
                            path,
                            "-threads",
                            "1",
                            "-fps_mode",
                            "passthrough",
                            "-pix_fmt",
                            fmt,
                            "-f",
                            "rawvideo",
                            "-",
                        )
                        frames = json.loads(
                            command(
                                "ffprobe",
                                "-v",
                                "error",
                                "-show_entries",
                                "frame=pts_time",
                                "-of",
                                "json",
                                path,
                            )
                        )["frames"]
                        times = [float(f["pts_time"]) for f in frames]
                        self.assertEqual(len(times), 7)
                        self.assertGreater(times[0], 0)
                        self.assertGreater(times[3] - times[2], 0.25)
                        size = 318 * 182 * 3 // (2 if bits == 8 else 1)
                        self.assertEqual(len(reference), size * 7)
                        for i, t in enumerate(times):
                            start = i * (32 + size)
                            fields = struct.unpack_from("<4sIIIIIq", data, start)
                            matrix = 601 if number == 8 else 709
                            self.assertEqual(fields[:-1], (b"WXF1", 318, 182, bits, matrix, number))
                            self.assertAlmostEqual(fields[-1], (t - times[0]) * 1e6, delta=1.1)
                            self.assertTrue(
                                data[start + 32 : start + 32 + size]
                                == reference[i * size : (i + 1) * size]
                            )
                        self.assertEqual(data[(32 + size) * 7 :], END)

    def test_early_window_close(self):
        clip = self.clip("libvpx-vp9", "webm")
        player = self.root / "player"
        launcher = SCRIPT.parents[1] / "player" / "direct.sh"
        for code in (0, 2):
            player.write_text(f"#!/bin/sh\nhead -c 32 >/dev/null\nexit {code}\n")
            player.chmod(0o700)
            result = subprocess.run(
                ["bash", launcher, clip],
                env=dict(os.environ, PYTHON=sys.executable, XEPLAYER=str(player)),
                capture_output=True,
                timeout=15,
            )
            self.assertEqual(result.returncode, code, result.stderr)
            self.assertNotIn(b"Broken pipe", result.stderr)

    def test_matrix(self):
        for name, tag in [("smpte170m", 601), ("bt2020nc", 2020)]:
            path = self.clip("libvpx-vp9", "webm", 10, name)
            data = command(sys.executable, SCRIPT, path)
            self.assertEqual(struct.unpack_from("<I", data, 16)[0], tag)
            self.assertTrue(data.endswith(END))

    def reject(self, path):
        p = subprocess.run([sys.executable, SCRIPT, path], capture_output=True, timeout=15)
        self.assertNotEqual(p.returncode, 0, p.stderr)
        self.assertFalse(p.stdout.endswith(END))
        self.assertNotIn(b"Traceback", p.stderr)

    def test_rejection(self):
        self.reject(self.root / "missing")
        self.reject(self.clip("libx264", "mp4"))
        self.reject(self.clip("libvpx-vp9", "webm", level="full"))
        self.reject(self.clip("libvpx", "webm", level="full"))
        for transfer in ("smpte2084", "arib-std-b67"):
            self.reject(self.clip("libvpx-vp9", "webm", 10, "bt2020nc", transfer))
        for suffix in ("webm", "mp4"):
            path = self.clip("libvpx-vp9", suffix)
            data = path.read_bytes()
            path.write_bytes(data[: len(data) // 2])
            self.reject(path)


if __name__ == "__main__":
    unittest.main()
