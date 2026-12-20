#!/usr/bin/env python3
"""Record candidate identity and validate it after an operator-controlled boot."""

import argparse
import hashlib
import json
import plistlib
from pathlib import Path
import re
import subprocess


KEXTS = {
    "WhateverXe": "org.b00t0x.WhateverXe",
    "AppleIntelTGLCompat": "org.b00t0x.AppleIntelTGLCompat",
}
UUID = r"[0-9A-Fa-f]{8}(?:-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}"
PROBE = Path(__file__).resolve().with_name("validate-acer-metal.sh")


def run(*args, timeout=45):
    return subprocess.check_output(args, text=True, stderr=subprocess.PIPE, timeout=timeout).strip()


def boot_session():
    return run("/usr/sbin/sysctl", "-n", "kern.bootsessionuuid")


def boot_environment():
    loaded = run("/usr/bin/kmutil", "showloaded")
    components = {}
    for identifier in (*KEXTS.values(), "as.vit9696.Lilu",
                       "com.apple.driver.AppleIntelTGLGraphics",
                       "com.apple.driver.AppleIntelTGLGraphicsFramebuffer"):
        match = re.search(rf"(?m)(?:^|\s){re.escape(identifier)} \(([^)]+)\)\s+({UUID})", loaded)
        if match:
            components[identifier] = {"version": match[1], "uuid": match[2].upper()}
    return {
        "boot_session": boot_session(),
        "os_build": run("/usr/bin/sw_vers", "-buildVersion"),
        "loaded": components,
    }


def candidate(root):
    manifest = {}
    for name, identifier in KEXTS.items():
        contents = root / f"{name}.kext" / "Contents"
        plist = contents / "Info.plist"
        info = plistlib.loads(plist.read_bytes())
        if info.get("CFBundleIdentifier") != identifier or info.get("CFBundleExecutable") != name:
            raise ValueError(f"Unexpected bundle identity in {plist}")
        executable = contents / "MacOS" / name
        output = run("/usr/bin/xcrun", "dwarfdump", "--uuid", str(executable))
        match = re.search(rf"UUID:\s+({UUID})\s+\(x86_64\)", output)
        if not match:
            raise ValueError(f"Missing x86_64 UUID in {executable}")
        manifest[identifier] = {
            "version": info["CFBundleVersion"],
            "uuid": match[1].upper(),
            "executable_sha256": hashlib.sha256(executable.read_bytes()).hexdigest(),
            "plist_sha256": hashlib.sha256(plist.read_bytes()).hexdigest(),
        }
    return manifest


def write_json(path, payload):
    with path.open("x") as out:
        json.dump(payload, out, indent=2)
        out.write("\n")


def prepare(root, output):
    record = {
        "format": 1,
        "candidate": candidate(root),
        "before": boot_environment(),
    }
    if output.exists():
        raise ValueError(f"Manifest already exists: {output}")
    write_json(output, record)
    print(f"Recorded two candidate identities and current boot in {output}")


def validate(manifest, evidence, deployed=None):
    record = json.loads(manifest.read_text())
    if record["format"] != 1 or set(record["candidate"]) != set(KEXTS.values()):
        raise ValueError("Invalid Acer boot qualification manifest")
    actual = boot_environment()
    errors = []
    if deployed is not None and candidate(deployed) != record["candidate"]:
        errors.append("Deployed kexts do not match the prepared executable and Info.plist hashes")
    if actual["boot_session"] == record["before"]["boot_session"]:
        errors.append("Same boot session as preflight")
    if actual["os_build"] != record["before"]["os_build"]:
        errors.append("macOS build changed since preflight")
    for identifier, expected in record["candidate"].items():
        found = actual["loaded"].get(identifier, {})
        if found.get("uuid") != expected["uuid"] or found.get("version") != expected["version"]:
            errors.append(f"{identifier}: expected {expected['version']} / {expected['uuid']}, found {found or 'absent'}")
    for identifier in ("as.vit9696.Lilu", "com.apple.driver.AppleIntelTGLGraphics",
                       "com.apple.driver.AppleIntelTGLGraphicsFramebuffer"):
        if identifier not in actual["loaded"]:
            errors.append(f"{identifier} was not loaded")

    evidence.mkdir(parents=True, exist_ok=False)
    write_json(evidence / "identity.json", {"actual": actual, "candidate": record["candidate"], "errors": errors})
    if errors:
        raise ValueError("\n".join(errors))

    with (evidence / "offscreen.log").open("x") as log:
        subprocess.run([PROBE, evidence], stdout=log, stderr=subprocess.STDOUT, check=True, timeout=480)
    if boot_session() != actual["boot_session"]:
        raise ValueError("Boot session changed during qualification")
    print(f"Candidate UUIDs and offscreen controls verified in {evidence}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    pre = commands.add_parser("prepare")
    pre.add_argument("candidate", type=Path)
    pre.add_argument("manifest", type=Path)
    post = commands.add_parser("validate")
    post.add_argument("manifest", type=Path)
    post.add_argument("evidence", type=Path)
    post.add_argument("--deployed", type=Path, help="optional read-only check of the folder used by OpenCore")
    args = parser.parse_args()
    try:
        if args.command == "prepare":
            prepare(args.candidate, args.manifest)
        else:
            validate(args.manifest, args.evidence, args.deployed)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f"Acer boot qualification: {error}\n")


if __name__ == "__main__":
    main()
