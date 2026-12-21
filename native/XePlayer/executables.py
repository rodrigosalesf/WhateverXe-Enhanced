"""Resolve FFmpeg tools once, excluding relative search directories."""

import os
from pathlib import Path
import shutil


def executable(name):
    search = os.pathsep.join(entry for entry in os.get_exec_path() if os.path.isabs(entry))
    path = shutil.which(name, path=search)
    if not path:
        raise SystemExit(f"{name} required in an absolute PATH directory")
    return str(Path(path).resolve(strict=True))


FFMPEG = executable("ffmpeg")
FFPROBE = executable("ffprobe")
