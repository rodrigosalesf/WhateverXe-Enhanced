#!/usr/bin/env python3
"""Compare offline ICL render objects with matched ICB and metadata inputs."""

import argparse
import json
from pathlib import Path
import re
import shutil
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import nga231_translator as offline
import nga233_patchtokens as native
from nga236_toolchain import read_bounded

TARGET = "intelgpu_icl_1x8x8r7"
OBJECT = re.compile(r"metal-framework\s+(vertex|fragment)\s+\(file offset:(\d+), size:(\d+)\)")


def checked(args, directory):
    status, output = offline.run(args, directory)
    if status != 0:
        raise ValueError(f"{args[0]} failed: {output.strip()}")
    return output


def render_objects(table, artifact, required):
    ranges = {}
    for stage, offset, size in OBJECT.findall(table):
        if stage in ranges or int(size) == 0:
            raise ValueError("invalid or duplicate render object")
        start = int(offset)
        ranges[stage] = (start, start + int(size))
    if ranges.keys() != required:
        raise ValueError("unexpected render stage set")
    ordered = sorted(ranges.values())
    if any(a[1] > b[0] for a, b in zip(ordered, ordered[1:])):
        raise ValueError("render stage objects overlap")
    return {stage: native.span(artifact, start, end - start) for stage, (start, end) in ranges.items()}


def compile_pair_member(directory, case, command):
    script = directory / (case + ".mtlp-json")
    shutil.copyfile(offline.PIPELINES / script.name, script)
    artifact = directory / (case + ".metallib")
    receipt, status, output = offline.compile_validated(directory, script, TARGET, command, artifact)
    (directory / f"{case}.backend.txt").write_text(output)
    if status != 0:
        raise ValueError(f"offline {case} failed: {output.strip()}")
    descriptor = receipt["decoded"]
    slices = checked(["xcrun", "metal-lipo", artifact.name, "-archs"], directory).split()
    if slices != [TARGET]:
        raise ValueError("expected one ICL slice")
    table = checked(["xcrun", "metal-objdump", "--build-table=all", artifact.name], directory)
    (directory / f"{case}.tables.txt").write_text(table)
    stages = {"vertex", "fragment"} if descriptor["fragment"] else {"vertex"}
    return descriptor, render_objects(table, read_bounded(artifact), stages)


def compare(before, after):
    if before.keys() != after.keys():
        raise ValueError("render stages do not match")
    return {
        stage: {"before": native.measure(data), "after": native.measure(after[stage]),
                "equal": data == after[stage]}
        for stage, data in before.items()
    }


def run(directory, metadata_trial):
    directory.mkdir()
    tools = offline.inventory(directory)
    sdk = checked(["xcrun", "-sdk", "macosx", "--show-sdk-version"], directory).strip()
    command = [tools["intelgpu-nt"]["path"], "-arch", TARGET, "-platform_version", "macos", "13.0", sdk]
    checked(["xcrun", "metal", "-std=macos-metal2.3", "-mmacosx-version-min=13.0", "-S", "-emit-llvm",
             str(offline.HERE / "nga23_batch.metal"), "-o", "batch.ll"], directory)
    checked(["xcrun", "air-as", "batch.ll", "-o", "batch.air"], directory)
    checked(["xcrun", "metallib", "batch.air", "-o", "batch.metallib"], directory)
    report = {"scope": "offline ICL render objects", "target": TARGET, "pipelines": {}}
    for name in ("color", "depth"):
        baseline, before = compile_pair_member(directory, name, command)
        variant, after = compile_pair_member(directory, f"{name}-icb", command)
        if baseline["icb"] or {**baseline, "icb": True} != variant:
            raise ValueError("pipeline contrast changed more than the ICB property")
        report["pipelines"][name] = compare(before, after)
    if metadata_trial:
        source = (directory / "batch.ll").read_text()
        if "!IGCMetadata" in source or re.search(r"^!100[01]\s*=", source, re.M):
            raise ValueError("unexpected existing IGC metadata or occupied metadata nodes")
        objects = {0: [], 1: []}
        for value in (0, 1):
            for repeat in range(2):
                case = directory / f"metadata-{value}-run-{repeat + 1}"
                case.mkdir()
                extra = ('\n!IGCMetadata = !{!1000}\n!1000 = !{!"ModuleMetadata", !1001}\n'
                         f'!1001 = !{{!"EnableICBIndirection", i32 {value}}}\n')
                # Both variants keep support_indirect_command_buffers enabled in AIRP.
                (case / "batch.ll").write_text(source + extra)
                checked(["xcrun", "air-as", "batch.ll", "-o", "batch.air"], case)
                checked(["xcrun", "metallib", "batch.air", "-o", "batch.metallib"], case)
                descriptor, pair = compile_pair_member(case, "color-icb", command)
                if not descriptor["icb"]:
                    raise ValueError("metadata trial dropped the ICB property")
                objects[value].append(pair)
        repeats = {value: compare(*runs) for value, runs in objects.items()}
        report["metadata_trial"] = {
            "within_value_repeats": repeats,
            "between_values": [
                compare(zero, one) for zero, one in zip(objects[0], objects[1])
            ],
            "repeatable_by_stage": {
                stage: all(result[stage]["equal"] for result in repeats.values())
                for stage in objects[0][0]
            },
        }
    (directory / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("new_output_directory", type=Path)
    parser.add_argument("--metadata-trial", action="store_true")
    args = parser.parse_args()
    try:
        print(json.dumps(run(args.new_output_directory.resolve(), args.metadata_trial), indent=2))
    except (KeyError, OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
