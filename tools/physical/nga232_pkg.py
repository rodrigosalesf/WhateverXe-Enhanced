#!/usr/bin/env python3
"""Inventory locally expanded graphics PKGs without running installer scripts."""
import argparse
import concurrent.futures
import hashlib
import json
import os
import plistlib
import re
import subprocess
from pathlib import Path

MAGIC = {b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf", b"\xce\xfa\xed\xfe",
         b"\xfe\xed\xfa\xce", b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"}
PRIORITY = re.compile(r"adapter|impostor|compiler|libigc|GraphicsMTLDriver|GraphicsFramebuffer|TGLCompat|descriptor", re.I)


def hash_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def run(*args):
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    return {"exit": result.returncode, "text": result.stdout}


def short_plist(path):
    try:
        with path.open("rb") as stream:
            value = plistlib.load(stream)
    except (ValueError, OSError, plistlib.InvalidFileException):
        return {}
    if not isinstance(value, dict):
        return {}
    return {k: value[k] for k in ("CFBundleIdentifier", "CFBundleVersion", "CFBundleShortVersionString",
                                  "CFBundleExecutable") if isinstance(value.get(k), str)}


def enumerate_payload(root, images):
    rows = []
    for directory, directories, files in os.walk(root, followlinks=False):
        folder = Path(directory)
        paths = [folder / name for name in sorted(files)]
        paths.extend(folder / name for name in sorted(directories) if (folder / name).is_symlink())
        for path in paths:
            relative = path.relative_to(root)
            row = {"path": str(relative)}
            if path.is_symlink():
                row["link"] = os.readlink(path)
            elif path.is_file():
                row.update(bytes=path.stat().st_size, sha256=hash_file(path))
                with path.open("rb") as stream:
                    magic = stream.read(4)
                if magic in MAGIC:
                    row["mach_o"] = True
                    images.setdefault(row["sha256"], path)
                if path.name == "Info.plist":
                    row.update(short_plist(path))
                if path.name in ("Distribution", "PackageInfo") or "Scripts" in relative.parts:
                    content = path.read_bytes() if row["bytes"] < 64 * 1024 else b""
                    row["installer_markers"] = sorted(
                        word for word in ("kmutil", "kextcache", "install", "remove", "launchctl",
                                          "sw_vers", "xattr", "codesign", "reboot", "ProductVersion")
                        if word.encode() in content
                    )
            rows.append(row)
    return sorted(rows, key=lambda item: item["path"])


def image_metadata(path):
    filename = str(path)
    info = {
        "identity": run("file", filename),
        "uuid": run("xcrun", "dwarfdump", "--uuid", filename),
        "links": run("otool", "-L", filename),
        "codesign": run("codesign", "-dvv", filename),
    }
    if PRIORITY.search(path.name):
        info["load_commands"] = run("otool", "-l", filename)
        for key, mode in (("imports", "-u"), ("exports", "-gU")):
            info[key] = run("nm", mode, filename)
    return info


def installed_comparison(rows):
    matched = {}
    for row in rows:
        if not row.get("mach_o") or not PRIORITY.search(Path(row["path"]).name):
            continue
        marker = "/Payload/Library/"
        _, found, relative = row["path"].partition(marker)
        if found:
            path = Path("/Library") / relative
            if path.is_file():
                sha = hash_file(path)
                matched[row["path"]] = {"installed": str(path), "sha256": sha, "same_bytes": sha == row["sha256"]}
    return matched


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("expanded_root", type=Path, help="directory containing release-tag subdirectories")
    parser.add_argument("report", type=Path, help="new directory for manifests and metadata")
    args = parser.parse_args()
    args.report.mkdir()
    images = {}
    for package in sorted(args.expanded_root.glob("*/*.expanded")):
        rows = enumerate_payload(package, images)
        output = args.report / f"{package.parent.name}-{package.stem}.json"
        output.write_text(json.dumps({"files": rows, "installed": installed_comparison(rows)}, indent=2) + "\n")
        print(package.parent.name, package.stem, len(rows), flush=True)
    index = args.report / "images"
    index.mkdir()
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for digest, metadata in zip(images, pool.map(image_metadata, images.values())):
            (index / f"{digest}.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"unique Mach-O images: {len(images)}")


if __name__ == "__main__":
    main()
