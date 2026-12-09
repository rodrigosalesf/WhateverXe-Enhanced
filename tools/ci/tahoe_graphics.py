#!/usr/bin/env python3
"""Run bounded public-API graphics diagnostics on the Tahoe Intel CI VM."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile


def run(output, name, command, timeout=90):
    with (
        (output / f"{name}.stdout").open("wb") as stdout,
        (output / f"{name}.stderr").open("wb") as stderr,
    ):
        try:
            process = subprocess.run(command, stdout=stdout, stderr=stderr, timeout=timeout)
        except subprocess.TimeoutExpired:
            return {"status": "timed-out"}
        except OSError as error:
            return {"status": "could-not-start", "detail": str(error)}
    return {"status": "pass" if process.returncode == 0 else "failed", "exit": process.returncode}


def validate_image(report):
    expected = {(1920, 1080), (3840, 2160)}
    for backend in ("cpu", "metal_context"):
        rows = report.get(backend)
        if not isinstance(rows, list):
            return f"{backend} unavailable"
        if len(rows) != 2 or {(row.get("width"), row.get("height")) for row in rows} != expected:
            return f"{backend} did not return both image sizes"
        for row in rows:
            for stage, receipt in (("render", row), ("png", row["png"]), ("heic", row["heic"])):
                if receipt.get("status") != "pass":
                    return f"{backend} {row['width']}x{row['height']} {stage}: {receipt['status']}"
    return None


def validate_webgl(report):
    if report.get("status") != "observed":
        return report.get("status", "observation absent")
    observed = report["graphics"]
    failed = [f"{name}: {observed[name]['status']}" for name in ("canvas2d", "webgl1", "webgl2")
              if observed[name]["status"] != "pass"]
    return ", ".join(failed) or None


def validate(output, name, summary, check):
    if summary[name]["status"] != "pass":
        return
    try:
        reason = check(json.loads((output / f"{name}.stdout").read_bytes()))
    except (OSError, ValueError, TypeError, KeyError, AttributeError):
        reason = "invalid report"
    if reason:
        summary[name].update(status="incomplete", detail=reason)


def collect(output, binaries):
    results = {}
    cases = {
        "metal": ("metal_probe", ["--suite", "readback"]),
        "image": ("image_integrity_probe", []),
        "webgl": ("webgl_probe", ["tools/webgl_probe.js"]),
        "presentation": ("e6_ui_probe", ["--run"]),
    }
    for name, (probe, arguments) in cases.items():
        binary = str(binaries / probe)
        swift_flags = ["-parse-as-library"] if name == "webgl" else []
        build = ["/usr/bin/xcrun", "swiftc", "-swift-version", "5", *swift_flags,
                 f"tools/{probe}.swift", "-o", binary]
        results[f"{name}-compile"] = run(output, f"{name}-compile", build)
        if results[f"{name}-compile"]["status"] != "pass":
            results[name] = {"status": "blocked-by-compile"}
            continue
        results[name] = run(output, name, [binary, *arguments], timeout=120)

    validate(output, "image", results, validate_image)
    validate(output, "webgl", results, validate_webgl)
    if results["presentation"]["status"] == "pass":
        results["presentation-analysis"] = run(
            output, "presentation-analysis",
            [sys.executable, "tools/e6_ui_probe.py", str(output / "presentation.stdout")],
        )
    results["registry-memory"] = run(
        output, "registry-memory",
        [sys.executable, "tools/gpu_memory_probe.py", "--collect-duration", "10", "--interval", "2",
         "--output", str(output / "registry-memory.json")],
    )
    return results


def main():
    output = Path(sys.argv[1]).resolve()
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="wex-tahoe-") as temp:
        results = collect(output, Path(temp))
    summary = {"scope": "Tahoe Intel GitHub-hosted VM", "results": results}
    report = json.dumps(summary, indent=2) + "\n"
    (output / "summary.json").write_text(report)
    print(report, end="")
    return int(any(row["status"] != "pass" for row in results.values()))


if __name__ == "__main__":
    sys.exit(main())
