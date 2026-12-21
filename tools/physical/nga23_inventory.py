#!/usr/bin/env python3
"""Collect selected compiler image receipts, including cache-backed dylibs."""

import hashlib
import json
import platform
import re
import subprocess
from pathlib import Path

TOKENS = re.compile(r"GPUCompiler|MTLCompiler|BinaryArchive|TargetDeviceArchitecture|"
                    r"IndirectCommand|AIR|IGC", re.I)
CACHE_DIRS = (
    Path("/System/Volumes/Preboot/Cryptexes/OS/System/Library/dyld"),
    Path("/System/Cryptexes/OS/System/Library/dyld"),
    Path("/System/Library/dyld"),
)
METAL = "/System/Library/Frameworks/Metal.framework/Versions/A/Metal"
SYSTEM_GPU = "/System/Library/Extensions"
LOCAL_GPU = Path("/Library/GPUBundles")


def run(*cmd):
    try:
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=35, check=False)
        return result.returncode, result.stdout.strip()
    except (OSError, subprocess.TimeoutExpired):
        return -1, ""


def candidates():
    for dirname in CACHE_DIRS:
        for cache in dirname.glob("dyld_shared_cache_*.map"):
            for line in cache.read_text(errors="replace").splitlines():
                path = line.strip()
                if not path.startswith("/System/Library/"):
                    continue
                if ("GPUCompiler.framework/" in path or "/MTLCompilerService" in path or
                    re.search(r"AppleIntel(?:ICL|KBL)GraphicsMTLDriver$", path)):
                    yield path
    yield METAL
    for gpu in ("KBL", "ICL"):
        name = f"AppleIntel{gpu}GraphicsMTLDriver"
        yield f"{SYSTEM_GPU}/{name}.bundle/Contents/MacOS/{name}"
    for name in ("AppleIntelTGLGraphicsMTLDriver", "XeCompilerAdapter"):
        for path in (LOCAL_GPU / (name + ".bundle") / "Contents" / "MacOS").glob("*"):
            if path.is_file() and path.suffix != ".bc":
                yield str(path)


def image(path):
    code, meta = run("xcrun", "dyld_info", "-uuid", "-dependents", path)
    item = {"path": path, "dyld_status": code, "metadata": meta}
    if code == 0:
        status, symbols = run("xcrun", "dyld_info", "-exports", "-imports", path)
        item["symbols_status"] = status
        item["selected_symbols"] = [s.strip() for s in symbols.splitlines() if TOKENS.search(s)][:120]
    if Path(path).is_file():
        with Path(path).open("rb") as source:
            item["file_sha256"] = hashlib.file_digest(source, "sha256").hexdigest()
        result = subprocess.run(["/usr/bin/codesign", "-dv", "--verbose=2", path],
                                capture_output=True, text=True, check=False, timeout=15)
        item["signature_metadata"] = [line for line in result.stderr.splitlines()
                                      if line.startswith(("Identifier=", "TeamIdentifier=", "Signature="))]
    else:
        item["cache_only"] = code == 0
    return item


def main():
    images = [image(path) for path in sorted(set(candidates()))]
    metal_status, metal_version = run("xcrun", "metal", "--version")
    print(json.dumps({"schema": 1, "os": run("sw_vers")[1], "architecture": platform.machine(),
                      "xcode": run("xcodebuild", "-version")[1], "metal_status": metal_status,
                      "metal_version": metal_version, "images": images}, indent=2))


if __name__ == "__main__":
    main()
