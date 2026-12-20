#!/usr/bin/env python3
"""Measure one-field Metal descriptor contrasts through AIRP and offline Intel CTNI."""

import argparse
import itertools
import json
import re
from pathlib import Path

if __package__:
    from . import nga231_translator as offline
    from . import nga232_airp as airp
    from . import nga233_patchtokens as ctni
else:
    import nga231_translator as offline
    import nga232_airp as airp
    import nga233_patchtokens as ctni

TARGETS = ("intelgpu_icl_1x8x8r7", "intelgpu_kbl_gt2r4", "intelgpu_tgl", "intelgpu_adl")
OBSERVED = TARGETS[:2]
OPTIONS = {
    "icb": "support_indirect_command_buffers",
    "width_multiple": "threadgroup_size_is_multiple_of_thread_execution_width",
}
OBJECT_ROW = re.compile(
    r"^\[0\]\s+0\s+0\s+"
    r"\(file offset:\s*(\d+), size:\s*(\d+)\)\s+"
    r"\(file offset:\s*(\d+), size:\s*(\d+)\)\s+"
    r"\(file offset:\s*(\d+), size:\s*(\d+)\)\s*$"
)


def slug(icb, width_multiple):
    return f"compute-i{int(icb)}-w{int(width_multiple)}"


def cases():
    """Generate a full two-factor grid and validate every axis changes one field."""
    control = (offline.PIPELINES / "compute.mtlp-json").read_text()
    for icb, width_multiple in itertools.product((False, True), repeat=2):
        request = json.loads(control)
        descriptor, = request["pipelines"]["compute_pipelines"]
        descriptor.update(zip(OPTIONS.values(), (icb, width_multiple)))
        yield slug(icb, width_multiple), request, airp.properties(request)


def differences(before, after):
    if before.keys() != after.keys():
        raise ValueError("incompatible normalized fields")
    return {
        key: [before[key], after[key]]
        for key in before
        if before[key] != after[key] or type(before[key]) is not type(after[key])
    }


def object_reflection(report, artifact):
    """Read only the measured ranges printed in a supported single-object table."""
    try:
        _, after_header = report.split("Object table:\n")
        table, _ = after_header.split("\nObject index table:")
        (row,) = [line for line in table.splitlines() if line.strip().startswith("[")]
        match = OBJECT_ROW.fullmatch(row.strip())
    except (IndexError, ValueError) as exc:
        raise ValueError("expected one auditable Metal object row") from exc
    if match is None:
        raise ValueError("unrecognized Metal object row")
    numbers = list(map(int, match.groups()))
    names = ("object", "reflection_prelowered", "reflection_driver")
    fields = {}
    for name, offset, size in zip(names, numbers[::2], numbers[1::2]):
        if size <= 0:
            raise ValueError(f"empty {name} range")
        fields[name] = ctni.measure(ctni.span(artifact, offset, size))
    object_start, object_size, pre_start, pre_size, driver_start, driver_size = numbers
    object_end = object_start + object_size
    if pre_start < object_end or driver_start < object_end:
        raise ValueError("reflection overlaps executable object")
    if (pre_start, pre_size) != (driver_start, driver_size):
        if max(pre_start, driver_start) < min(pre_start + pre_size, driver_start + driver_size):
            raise ValueError("overlapping reflection spans")
    return fields


def recorded(args, directory, receipt):
    status, output = offline.run(args, directory)
    (directory / receipt).write_text(output)
    return status, output


def read_bounded(path):
    with path.open("rb") as stream:
        data = stream.read(ctni.LIMIT + 1)
    if len(data) > ctni.LIMIT:
        raise ValueError("oversize Metal output")
    return data


def compile_case(directory, script, target, command, advertised):
    result_path = directory / f"{script.stem}.{target}.metallib"
    row = {"case": script.stem, "target": target, "advertised": target in advertised}
    materialized, status, log = offline.compile_validated(directory, script, target, command, result_path)
    (directory / f"{script.stem}.{target}.backend.txt").write_text(log)
    row.update(materialized=materialized, backend_status=status)
    if status is None:
        row["result"] = materialized["result"] if materialized["result"] != "airp-identified" else "airp-validation-failed"
        return row, None
    if status != 0:
        row["result"] = offline.classify(status, None, "", target)
        return row, None
    if not result_path.is_file():
        row["result"] = "missing-output"
        return row, None
    inspect, slices = recorded(
        ["xcrun", "metal-lipo", result_path.name, "-archs"], directory,
        f"{script.stem}.{target}.slices.txt"
    )
    row["result"] = offline.classify(status, inspect, slices, target)
    if row["result"] != "native-slice":
        return row, None
    artifact = read_bounded(result_path)
    row["artifact"] = ctni.measure(artifact)
    tables_status, table = recorded(
        ["xcrun", "metal-objdump", "--build-table=all", result_path.name], directory,
        f"{script.stem}.{target}.tables.txt"
    )
    size_status, _ = recorded(["xcrun", "metal-size", result_path.name], directory, f"{script.stem}.{target}.size.txt")
    if tables_status != 0 or size_status != 0:
        raise ValueError(f"failed build-table or size inspection for {result_path.name}")
    row["object_ranges"] = object_reflection(table, artifact)
    header, kernels = ctni.metal(artifact)
    return row, (header, kernels)


def compare_native(before, after):
    ah, ak = before
    bh, bk = after
    kernels = ctni.compare_kernels(ah, ak, bh, bk)
    for report, left, right in zip(kernels, ak, bk):
        report["identical_isa"] = left.isa == right.isa
        report["identical_dynamic"] = left.dynamic == right.dynamic
        report["identical_general"] = left.general == right.general
    return kernels


def run_matrix(directory, minimum):
    directory.mkdir()
    records = offline.inventory(directory)
    for name in ("metal-objdump", "metal-dsymutil", "metal-size"):
        status, path = recorded(["xcrun", "--find", name], directory, f"{name}.path.txt")
        if status == 0:
            resolved = Path(path.strip()).resolve(strict=True)
            recorded(["xcrun", name, "--version"], directory, f"{name}.version.txt")
            recorded(["xcrun", name, "--help"], directory, f"{name}.help.txt")
            records[name] = {"resolved": str(resolved), "sha256": offline.sha256(resolved)}
    (directory / "tools.json").write_text(json.dumps(records, indent=2) + "\n")

    status, advertised = recorded(["xcrun", "metal-config", "--native-archs"], directory, "architectures.txt")
    sdk_status, sdk = recorded(["xcrun", "-sdk", "macosx", "--show-sdk-version"], directory, "sdk.txt")
    if status != 0 or sdk_status != 0 or "intelgpu-nt" not in records:
        raise ValueError("unavailable local Metal Intel offline toolchain")
    recorded(["xcodebuild", "-version"], directory, "xcode.txt")
    compile_args = ["xcrun", "-sdk", "macosx", "metal", "-std=macos-metal2.3", f"-mmacosx-version-min={minimum}"]
    status, _ = recorded(
        compile_args + ["-S", "-emit-llvm", str(offline.HERE / "nga23_batch.metal"), "-o", "batch.ll"],
        directory, "metal-ir.txt"
    )
    if status != 0:
        raise ValueError("Metal IR compilation failed")
    status, _ = recorded(
        compile_args + ["-c", str(offline.HERE / "nga23_batch.metal"), "-o", "batch.air"],
        directory, "metal.txt"
    )
    if status != 0:
        raise ValueError("Metal AIR compilation failed")
    status, _ = recorded(["xcrun", "metallib", "batch.air", "-o", "batch.metallib"], directory, "metallib.txt")
    if status != 0:
        raise ValueError("Metal library compilation failed")

    rows = {}
    compiled = {}
    normalized = {}
    for name, request, properties in cases():
        script = directory / f"{name}.mtlp-json"
        script.write_text(json.dumps(request, indent=2) + "\n")
        normalized[name] = properties
        for target in TARGETS:
            command = [records["intelgpu-nt"]["path"], "-arch", target, "-platform_version", "macos", minimum, sdk.strip()]
            row, native = compile_case(directory, script, target, command, advertised.split())
            rows[(target, name)] = row
            if native is not None:
                compiled[(target, name)] = native

    comparisons = []
    for target in TARGETS:
        for field, left, right in (
            ("icb", slug(False, False), slug(True, False)),
            ("icb", slug(False, True), slug(True, True)),
            ("width_multiple", slug(False, False), slug(False, True)),
            ("width_multiple", slug(True, False), slug(True, True)),
        ):
            delta = differences(normalized[left], normalized[right])
            if delta != {field: [False, True]}:
                raise ValueError(f"non-isolated {field} contrast")
            a = rows[target, left]
            b = rows[target, right]
            if not ((target, left) in compiled and (target, right) in compiled):
                continue
            comparisons.append({
                "target": target, "left": left, "right": right, "descriptor_delta": delta,
                "identical_driver_reflection": a["object_ranges"]["reflection_driver"] == b["object_ranges"]["reflection_driver"],
                "object_ranges": [a["object_ranges"], b["object_ranges"]],
                "kernels": compare_native(compiled[target, left], compiled[target, right]),
            })
    result = {
        "scope": "offline only",
        "input": {"metal": offline.sha256(offline.HERE / "nga23_batch.metal"),
                  "metallib": offline.sha256(directory / "batch.metallib")},
        "results": list(rows.values()), "comparisons": comparisons,
    }
    (directory / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    if any((target, case) not in compiled for target in OBSERVED for case in normalized):
        raise ValueError("missing previously qualified ICL or KBL offline output")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new output directory")
    parser.add_argument("--minimum", default="13.0", help="macOS deployment version")
    args = parser.parse_args()
    try:
        result = run_matrix(args.output.resolve(), args.minimum)
    except (OSError, ValueError, RuntimeError) as exc:
        parser.exit(1, f"{exc}\n")
    for row in result["results"]:
        print(row["target"], row["case"], row["result"])


if __name__ == "__main__":
    main()
