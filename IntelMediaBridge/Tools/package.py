#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Package actual build outputs, preserving explicit nonqualification status."""
import argparse
import hashlib
import json
from pathlib import Path
import platform
import shutil
import subprocess
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument("--configuration", choices=("Debug", "Release"), required=True)
parser.add_argument("--build", type=Path, required=True)
parser.add_argument("--darwin", type=Path, required=True)
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
source = Path(__file__).resolve().parents[1]
commit = subprocess.check_output(["git", "-C", str(source), "rev-parse", "HEAD"], text=True).strip()
if platform.system() != "Darwin":
    raise SystemExit("macOS artifacts must be packaged on the macOS build host")
sdk = args.darwin.resolve() / "sdk-only"
sdk_manifest = json.loads((sdk / "build-manifest.json").read_text())
if sdk_manifest["source_commit"] != commit or sdk_manifest["configuration"] != args.configuration:
    raise SystemExit("SDK artifacts belong to another source/configuration")
versions = {product.get("version") for product in sdk_manifest.get("products", [])}
build_versions = {product.get("build_version") for product in sdk_manifest.get("products", [])}
if len(versions) != 1 or None in versions or len(build_versions) != 1 or None in build_versions:
    raise SystemExit("SDK product versions must be verified and consistent before packaging")
version = versions.pop()
build_version = build_versions.pop()
build = args.build.resolve()
output = args.output.resolve()
output.mkdir(parents=True, exist_ok=True)
name = f"IntelMediaBridge-{version}-{commit[:12]}-{args.configuration.upper()}-SDK_ONLY"
stage = output / name
if stage.exists():
    raise SystemExit("Refusing to overwrite a previously staged package")
stage.mkdir()
subprocess.run(["cmake", "--install", str(build), "--prefix", str(stage)], check=True)
shutil.copytree(sdk, stage / "sdk-only", symlinks=True)
for document in ("README.md", "README.pt-BR.md", "ROADMAP.md", "CHANGELOG.md", "LICENSE", "THIRD_PARTY_NOTICES.md"):
    shutil.copy2(source / document, stage / document)
shutil.copytree(source / "Documentation", stage / "Documentation")
shutil.copytree(source / "Dependencies", stage / "Dependencies")
shutil.copytree(source / "Packaging", stage / "Packaging")
shutil.copytree(source / "Benchmarks", stage / "Benchmarks")
shutil.copytree(source / "Tests/Fixtures", stage / "Tests/Fixtures")
(stage / "Tools").mkdir()
shutil.copy2(source / "Tools/make_vp9_reference.py", stage / "Tools/make_vp9_reference.py")
shutil.copy2(source / "Tools/sign_products.py", stage / "Tools/sign_products.py")
manifest = {
    "schema": 1, "product": "IntelMediaBridge", "version": version, "build_version": build_version,
    "source_commit": commit, "configuration": args.configuration, "architecture": "x86_64",
    "source_url": f"https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/{commit}/IntelMediaBridge",
    "classification": "compiled-darwin-kpi-codec-preparation-no-ihd-owner-backend",
    "driverkit_signed": False, "installed": False, "physically_validated": False,
    "signing_preparation_tool": "Tools/sign_products.py",
    "hardware_backend": "NativeVideoToolbox-conditional-runtime-support",
    "ihd_submission_backend": "unavailable-no-owner-context-resource-submit-contract",
    "native_backend_qualified": False,
    "darwin_media_kpi": "cpu-resources-and-ihd-scratch-planning",
    "darwin_media_kpi_contract_version": 1,
    "ihd_gpu_execution": False,
    "av1_video": "syntax-preparation-no-tile-entropy-or-pixels",
    "reason": "sdk-only-no-signed-target-runtime-or-ihd-owner-backend",
    "native_qualification_requires": "authorized-dext-target-gpu-native-vp9-decoder-and-verified-output",
    "ihd_qualification_requires": "authorized-owner-context-resource-submit-completion-and-verified-output",
    "measured_fps": None, "measured_latency": None, "measured_power": None,
    "observed_decoded_frames": None, "software_fallback": False,
    "sdk_build": sdk_manifest,
}
(stage / "BUILD-MANIFEST.json").write_text(json.dumps(manifest, indent=2) + "\n")
files = sorted(path for path in stage.rglob("*") if path.is_file())
with (stage / "SHA256SUMS.txt").open("w") as stream:
    for path in files:
        stream.write(hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.relative_to(stage).as_posix() + "\n")
archive = output / (name + ".zip")
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
    for path in sorted(stage.rglob("*")):
        if path.is_file():
            bundle.write(path, (Path(name) / path.relative_to(stage)).as_posix())
(output / (name + ".sha256")).write_text(hashlib.sha256(archive.read_bytes()).hexdigest() + "  " + archive.name + "\n")
print(archive)
