#!/usr/bin/env python3
"""Compile paired Metal pipeline scripts and record the actual GPU slices."""
import argparse
import hashlib
import json
import shutil
import subprocess
from pathlib import Path

if __package__:
    from . import nga232_airp
else:
    import nga232_airp

HERE = Path(__file__).resolve().parent
PIPELINES = HERE / "nga231-pipelines"
TARGETS = ("intelgpu_icl_1x8x8r7", "intelgpu_kbl_gt2r4", "applegpu_g13g", "intelgpu_tgl", "intelgpu_adl")
TOOLS = ("metal", "metallib", "metal-tt", "metal-config", "metal-lipo", "metal-source", "metal-ar", "llvm-objdump")


def run(args, directory=None, seconds=120):
    try:
        proc = subprocess.run(
            args, cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=seconds
        )
    except subprocess.TimeoutExpired as exc:
        return "timed-out", (exc.stdout or b"").decode(errors="replace")
    return proc.returncode, proc.stdout


def classify(status, inspect_status, slices, target):
    if status == "timed-out":
        return "timeout"
    if status is None:
        return "tool-missing"
    if status < 0:
        return "crashed"
    if status != 0:
        return "rejected"
    if inspect_status != 0:
        return "inspection-failed"
    return "native-slice" if target in slices.split() else "wrong-slice"


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def inventory(directory):
    records = {}
    for name in TOOLS:
        status, path = run(["xcrun", "--find", name])
        if status == 0:
            resolved = Path(path.strip()).resolve(strict=True)
            records[name] = {"path": path.strip(), "resolved": str(resolved), "sha256": sha256(resolved)}
            for label, args in (
                ("file", ["file", str(resolved)]),
                ("uuid", ["xcrun", "dwarfdump", "--uuid", str(resolved)]),
                ("links", ["otool", "-L", str(resolved)]),
                ("version", ["xcrun", name, "-version" if name in ("metal-tt", "metal-lipo") else "--version"]),
                ("help", ["xcrun", name, "-help" if name == "metal-tt" else "--help"]),
            ):
                code, message = run(args)
                records[name][label] = {"status": code, "text": message}
        else:
            records[name] = {"status": status, "text": path}
    if "resolved" in records["metal-tt"]:
        for name in ("intelgpu-nt", "applegpu-nt"):
            native = Path(records["metal-tt"]["resolved"]).with_name(name)
            if native.is_file():
                records[name] = {
                    "path": str(native), "resolved": str(native.resolve()), "sha256": sha256(native),
                    "version": run([str(native), "--version"])[1],
                    "uuid": run(["xcrun", "dwarfdump", "--uuid", str(native)])[1],
                    "dependencies": run(["otool", "-L", str(native)])[1],
                }
    (directory / "tools.json").write_text(json.dumps(records, indent=2) + "\n")
    return records


def commands(records, minimum, sdk):
    for target in TARGETS:
        vendor = target.split("_", 1)[0]
        native = records.get(f"{vendor}-nt")
        if native:
            yield target, [native["path"], "-arch", target, "-platform_version", "macos", minimum, sdk]
        else:
            yield target, None


def airp_receipt(status, paths):
    files = []
    for path in sorted(paths):
        with path.open("rb") as artifact:
            header = artifact.read(8)
        files.append({
            "bytes": path.stat().st_size, "magic": header[4:8].hex(), "sha256": sha256(path),
        })
    if status != 0:
        result = classify(status, None, "", "")
    elif not files:
        result = "missing-output"
    elif all(item["magic"] == "41495250" for item in files):
        result = "airp-identified"
    else:
        result = "unrecognized-output"
    return {"result": result, "files": files}


def materialize(directory, script, command, stage_name=None):
    stage = directory / (stage_name or f"materialize-{script.stem}")
    stage.mkdir()
    shutil.copyfile(script, stage / script.name)
    shutil.copyfile(directory / "batch.metallib", stage / "batch.metallib")
    args = command + ["-save-temps", "-stop-after", "materialize", "-N", script.name]
    status, log = run(args, stage)
    (directory / f"{stage.name}.log").write_text(log)
    return {"pipeline": script.stem, "command": args, **airp_receipt(status, stage.glob("*.airp"))}


def compile_validated(directory, script, target, command, artifact):
    stage_name = f"materialize-{script.stem}.{target}"
    receipt = materialize(directory, script, command, stage_name)
    stage = directory / stage_name
    candidates = sorted(stage.glob("*.airp"))
    compiled = stage / "verified.airp"
    if receipt["result"] != "airp-identified" or len(candidates) != 1:
        return receipt, None, "expected a single materialized AIRP"
    try:
        blob = candidates[0].read_bytes()
        receipt["decoded"] = nga232_airp.verify(blob, json.loads(script.read_text()))
    except (ValueError, OSError) as exc:
        return receipt, None, str(exc)
    # The backend receives the bytes that passed comparison and the same library
    # input used to materialize them. No JSON is rematerialized at this stage.
    with compiled.open("xb") as verified:
        verified.write(blob)
    args = command + ["-N", compiled.name, "batch.metallib", "-o", str(artifact)]
    status, log = run(args, stage)
    receipt["backend_command"] = args
    return receipt, status, log


def compile_matrix(directory, records, minimum, sdk, validated_airp=False):
    for name, args in (
        ("toolchain", ["xcodebuild", "-version"]),
        ("host", ["sw_vers"]),
        ("machine", ["uname", "-m"]),
        ("architectures", ["xcrun", "metal-config", "--native-archs"]),
        ("target-mac2", ["xcrun", "metal-config", "--native-archs-supported", "macos", minimum, "--gpu-family", "mac2"]),
        ("air-architectures", ["xcrun", "metal-config", "--air-archs"]),
        ("legacy-toolchains", ["xcrun", "metal-config", "--all-legacy-toolchains"]),
    ):
        _, log = run(args)
        (directory / f"{name}.txt").write_text(log)

    compile_args = ["xcrun", "-sdk", "macosx", "metal", "-std=macos-metal2.3", f"-mmacosx-version-min={minimum}"]
    status, log = run(compile_args + ["-S", "-emit-llvm", str(HERE / "nga23_batch.metal"), "-o", "batch.ll"], directory)
    (directory / "air.log").write_text(log)
    if status != 0:
        raise RuntimeError("AIR generation failed")
    status, log = run(compile_args + ["-c", str(HERE / "nga23_batch.metal"), "-o", "batch.air"], directory)
    if status == 0:
        status, log = run(["xcrun", "metallib", "batch.air", "-o", "batch.metallib"], directory)
    (directory / "library.log").write_text(log)
    if status != 0:
        raise RuntimeError("offline Metal library generation failed")
    scripts = sorted(PIPELINES.glob("*.mtlp-json"))
    for script in scripts:
        shutil.copyfile(script, directory / script.name)

    rows = []
    stages = []
    for target, command in commands(records, minimum, sdk):
        selected = scripts if target in TARGETS[:3] else [PIPELINES / "compute.mtlp-json"]
        for script in selected:
            name = f"{script.stem}.{target}"
            artifact = directory / f"{name}.metallib"
            status, inspect_status, slices = None, None, ""
            if command:
                if validated_airp and target in TARGETS[:3]:
                    receipt, status, log = compile_validated(directory, script, target, command, artifact)
                    stages.append(receipt)
                    if status is None:
                        (directory / f"{name}.validation-error.txt").write_text(log + "\n")
                else:
                    status, log = run(command + ["-N", script.name, "-o", artifact.name], directory)
                (directory / f"{name}.log").write_text(log)
                if status == 0 and artifact.is_file():
                    inspect_status, slices = run(["xcrun", "metal-lipo", artifact.name, "-archs"], directory)
                    (directory / f"{name}.slices").write_text(slices)
                    if not validated_airp and target == TARGETS[0]:
                        stages.append(materialize(directory, script, command))
            rows.append({
                "pipeline": script.stem, "target": target, "compiler_status": status,
                "inspection_status": inspect_status, "slices": slices.split() if inspect_status == 0 else [],
                "result": "materialization-rejected" if command and status is None else
                classify(status, inspect_status, slices, target),
                "sha256": sha256(artifact) if artifact.is_file() else None,
                "command": command,
            })
    (directory / "matrix.json").write_text(json.dumps(rows, indent=2) + "\n")
    (directory / "materialization.json").write_text(json.dumps(stages, indent=2) + "\n")
    for row in rows:
        print(row["pipeline"], row["target"], row["result"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new directory for local artifacts and receipts")
    parser.add_argument("--minimum", default="13.0", help="macOS deployment version")
    parser.add_argument("--validated-airp", action="store_true", help="verify AIRP before replaying it into the vendor backend")
    args = parser.parse_args()
    status, sdk = run(["xcrun", "-sdk", "macosx", "--show-sdk-version"])
    if status:
        parser.error(sdk.strip())
    directory = args.output.resolve()
    directory.mkdir()
    compile_matrix(directory, inventory(directory), args.minimum, sdk.strip(), args.validated_airp)


if __name__ == "__main__":
    main()
