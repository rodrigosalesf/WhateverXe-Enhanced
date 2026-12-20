#!/usr/bin/env python3
"""Measure iHD on the specified Linux render node using the lab's same oracle."""

import argparse
import json
import os
import subprocess
import tempfile
from pathlib import Path

from fixtures import reference


def execute(args, log, env):
    with log.open("wb") as output:
        return subprocess.run(args, env=env, stdout=output, stderr=subprocess.STDOUT,
                              timeout=30, check=False).returncode


def test_all(args, env):
    manifest = json.loads((args.fixtures / "manifest.json").read_text())
    results = {}
    for name, info in manifest.items():
        if args.codec and info["codec"] != args.codec:
            continue
        path = args.fixtures / info["inputs"][0]
        output_format, planar = ("p010le", "yuv420p10le") if info["depth"] == 10 else ("nv12", "yuv420p")
        with tempfile.TemporaryDirectory(dir=args.output) as scratch:
            raw = Path(scratch) / "decode.yuv"
            log = args.output / f"{name}.log"
            try:
                status = execute([
                    "ffmpeg", "-v", "verbose", "-xerror", "-nostdin", "-hwaccel", "vaapi",
                    "-hwaccel_device", str(args.render_node), "-hwaccel_output_format", "vaapi",
                    "-i", path, "-vf", f"hwdownload,format={output_format},format={planar}",
                    "-threads", "1", "-f", "rawvideo", raw,
                ], log, env)
                row = {"status": status, "result": "failed", "log": log.name}
                if status == 0:
                    actual = reference(raw.read_bytes(), info["depth"])
                    lines = (args.fixtures / f"{name}.planes").read_text().splitlines()
                    expected = [line.split()[2:] for line in lines]
                    mismatch = [sum(frame[plane + 1] != item[plane]
                                    for frame, item in zip(actual, expected, strict=True))
                                for plane in range(3)]
                    row.update(result="different" if any(mismatch) else "exact",
                               frames=len(actual), plane_mismatches=dict(zip("YUV", mismatch)))
            except (ValueError, OSError, subprocess.TimeoutExpired) as error:
                row = {"result": "failed", "error": str(error), "log": log.name}
            results[name] = row
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("render_node", type=Path)
    parser.add_argument("fixtures", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--codec", choices=["vp9", "av1", "vp8", "h264", "hevc"])
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    path = args.render_node.resolve()
    info = {"render_node": str(path), "driver": "iHD", "trials": {}}
    result = 1
    try:
        if not path.is_char_device() or path.parent != Path("/dev/dri") or not path.name.startswith("renderD"):
            raise ValueError("Render node unavailable")
        sysfs = (Path("/sys/class/drm") / path.name / "device").resolve(strict=True)
        vendor, device = [(sysfs / name).read_text().strip() for name in ("vendor", "device")]
        info["pci"] = f"{vendor[2:]}:{device[2:]}"
        info["bdf"] = sysfs.name
        info["kernel_driver"] = (sysfs / "driver").resolve(strict=True).name
        if info["pci"] != "8086:46a3" or info["kernel_driver"] not in {"i915", "xe"}:
            raise ValueError("No authorized Intel kernel driver for PCI 8086:46a3 on this render node")
        env = os.environ | {"LIBVA_DRIVER_NAME": "iHD"}
        info["vainfo_exit"] = execute(["vainfo", "--display", "drm", "--device", str(path)],
                                      args.output / "vainfo.log", env)
        info["trials"] = test_all(args, env)
        result = int(not info["trials"] or any(row["result"] != "exact" for row in info["trials"].values()))
    except (ValueError, OSError, subprocess.TimeoutExpired) as error:
        info["error"] = str(error)
    (args.output / "intel-vaapi.json").write_text(json.dumps(info, indent=2, sort_keys=True) + "\n")
    return result


if __name__ == "__main__":
    raise SystemExit(main())
