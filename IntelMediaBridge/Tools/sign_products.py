#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Provision and sign existing SDK bundles with real, local Apple credentials.

Profile inspection is diagnostic, not Apple's authoritative DER/profile check.
This tool never installs, activates, notarizes, or changes system protections.
"""
import argparse
import datetime
import hashlib
import json
from pathlib import Path
import platform
import plistlib
import re
import shutil
import subprocess
import tempfile

DRIVER_ID = "org.whateverxe.IntelMediaBridge.driver"
TARGETS = {
    "driver": (DRIVER_ID, "IntelMediaBridgeHost.app/Contents/Library/SystemExtensions/" + DRIVER_ID + ".dext"),
    "client": ("org.whateverxe.IntelMediaBridge.client", "IntelMediaBridgeClient.app"),
    "host": ("org.whateverxe.IntelMediaBridge", "IntelMediaBridgeHost.app"),
}


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def utc(value):
    require(isinstance(value, datetime.datetime), "Profile has no valid expiration date")
    return value.replace(tzinfo=datetime.timezone.utc) if value.tzinfo is None else value.astimezone(datetime.timezone.utc)


def permits(grant, claim):
    """Profile allowlists may be broader than the exact signed entitlement."""
    if isinstance(claim, bool):
        return grant is claim
    if isinstance(claim, list):
        grants = grant if isinstance(grant, list) else [grant]
        return all(any(permits(item, value) for item in grants) for value in claim)
    if isinstance(claim, str) and isinstance(grant, str):
        return grant == claim or (grant.endswith("*") and "*" not in grant[:-1] and claim.startswith(grant[:-1]))
    return False


def profile_entitlements(profile, identifier, requested, team, identity, mode, now=None, device_id=None):
    """Validate the readable profile view without copying unrelated grants."""
    now = now or datetime.datetime.now(datetime.timezone.utc)
    require(profile.get("TeamIdentifier") == [team], "Profile belongs to another team")
    require(utc(profile.get("ExpirationDate")) > now, "Profile has expired")
    grants = profile.get("Entitlements", {})
    require(isinstance(grants, dict), "Profile has no entitlement dictionary")
    require(grants.get("com.apple.developer.team-identifier") == team, "Profile entitlement team differs")
    prefixes = profile.get("ApplicationIdentifierPrefix", [])
    require(isinstance(prefixes, list) and prefixes and all(isinstance(p, str) for p in prefixes),
            "Profile has no App ID prefix")
    app_ids = {key: grants[key] for key in ("com.apple.application-identifier", "application-identifier") if key in grants}
    require(app_ids and all(value in [p + "." + identifier for p in prefixes] for value in app_ids.values()),
            "Profile must name this explicit bundle ID; wildcard or mismatched App ID rejected")
    certificates = profile.get("DeveloperCertificates", [])
    require(any(isinstance(cert, bytes) and hashlib.sha1(cert).hexdigest().upper() == identity for cert in certificates),
            "Selected signing certificate is not authorized by this profile")
    if mode == "developer-id":
        require(profile.get("ProvisionsAllDevices") is True and not profile.get("ProvisionedDevices"),
                "Developer ID signing requires a distribution profile for all devices")
    else:
        require(isinstance(profile.get("ProvisionedDevices"), list) and profile["ProvisionedDevices"] and
                not profile.get("ProvisionsAllDevices"), "Development profile must contain registered devices")
        require(device_id and device_id in profile["ProvisionedDevices"],
                "Target device is not included in the development profile")
    result = dict(requested)
    for key, value in requested.items():
        # App Sandbox is unrestricted on macOS. Restricted DriverKit and
        # SystemExtensions rights must appear in the profile's allowlist.
        if key != "com.apple.security.app-sandbox":
            require(permits(grants.get(key), value), "Profile does not authorize " + key)
    result.update(app_ids)
    result["com.apple.developer.team-identifier"] = team
    return result


def run(arguments):
    return subprocess.run(arguments, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout


def bundle_info(bundle):
    contents = bundle / "Contents" if (bundle / "Contents/Info.plist").is_file() else bundle
    with (contents / "Info.plist").open("rb") as stream:
        info = plistlib.load(stream)
    executable = (contents / "MacOS" if contents != bundle else bundle) / info["CFBundleExecutable"]
    require(executable.resolve().is_relative_to(bundle.resolve()), "Executable is outside its bundle")
    return contents, info, executable


def inspect_sdk(sdk):
    manifest = json.loads((sdk / "build-manifest.json").read_text())
    require(manifest.get("code_signing") == "disabled", "Expected original unsigned SDK manifest")
    require(re.fullmatch(r"[0-9a-f]{40}", manifest.get("source_commit", "")), "SDK has no exact source commit")
    products = manifest.get("products", [])
    require(len(products) == 3, "SDK must contain exactly the three product records")
    records = {record["bundle_identifier"]: record for record in products}
    require(set(records) == {item[0] for item in TARGETS.values()}, "SDK identifiers differ from this signer")
    for identifier, relative in TARGETS.values():
        bundle = sdk / relative
        require(bundle.resolve().is_relative_to(sdk), "SDK bundle escapes its root")
        for path in bundle.rglob("*"):
            require(not path.is_symlink(), "SDK contains an unexpected bundle symlink")
        hashes = {path.relative_to(bundle).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                  for path in sorted(bundle.rglob("*")) if path.is_file()}
        require(hashes and hashes == records[identifier].get("files_sha256"),
                "SDK bundle files differ from the build manifest; rebuild or obtain the unmodified product")
        _, info, executable = bundle_info(bundle)
        require(info.get("CFBundleIdentifier") == identifier, "Bundle identifier differs from its manifest")
        require(info.get("CFBundleVersion") == records[identifier].get("build_version") and
                info.get("CFBundleShortVersionString") == records[identifier].get("version"),
                "Bundle versions differ or SDK predates version verification; rebuild this revision")
        require(hashlib.sha256(executable.read_bytes()).hexdigest() == records[identifier]["sha256"],
                "SDK executable differs from its build manifest")
        require(run(["lipo", "-archs", str(executable)]).decode().split() == ["x86_64"],
                "Expected x86_64 product")
    return manifest


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True, help="Original sdk-only directory with build-manifest.json")
    parser.add_argument("--team", required=True, help="Authorized Apple Team ID")
    parser.add_argument("--identity", required=True, help="40-character certificate SHA-1 from security find-identity")
    parser.add_argument("--mode", choices=("development", "developer-id"), required=True)
    parser.add_argument("--device-id", help="Registered target provisioning UDID; required for development, omitted from reports")
    for target in TARGETS:
        parser.add_argument("--" + target + "-profile", type=Path, required=True)
    parser.add_argument("--output", type=Path, help="New output directory; original SDK remains unchanged")
    parser.add_argument("--preflight-only", action="store_true", help="Inspect products/profiles/keychain, without signing")
    args = parser.parse_args(argv)
    require(platform.system() == "Darwin", "Real profile/signature validation requires macOS and Apple tools")
    require(re.fullmatch(r"[A-Z0-9]{10}", args.team), "Invalid Apple Team ID")
    identity = args.identity.upper()
    require(re.fullmatch(r"[A-F0-9]{40}", identity), "Specify the exact certificate SHA-1, not an ad hoc identity")
    require(args.preflight_only or args.output is not None, "--output is required for signing")
    sdk = args.sdk.resolve()
    manifest = inspect_sdk(sdk)
    identities = run(["security", "find-identity", "-v", "-p", "codesigning"]).decode()
    name = re.search(r'\b' + identity + r' "([^"\n]+)"', identities)
    require(name is not None, "Valid certificate with private key is not available in the local keychain")
    prefixes = ("Developer ID Application:",) if args.mode == "developer-id" else ("Apple Development:", "Mac Developer:")
    require(name.group(1).startswith(prefixes), "Certificate type does not match requested signing mode")
    source = Path(__file__).resolve().parents[1]
    prepared = {}
    report = {"schema": 1, "source_commit": manifest["source_commit"],
              "source_tree_dirty": manifest.get("source_tree_dirty"), "configuration": manifest["configuration"],
              "team_identifier": args.team, "certificate_sha1": identity, "mode": args.mode,
              "profile_inspection": "diagnostic-readable-view; macOS-validates-authoritative-DER",
              "status": "preflight-passed-not-signed", "notarized": False,
              "activated": False, "ihd_gpu_execution": False, "physical_decode_qualified": False, "products": []}
    for target, (identifier, relative) in TARGETS.items():
        profile_path = getattr(args, target + "_profile").resolve()
        profile = plistlib.loads(run(["security", "cms", "-D", "-i", str(profile_path)]))
        with (source / "Packaging" / (target.title() + ".entitlements")).open("rb") as stream:
            requested = plistlib.load(stream)
        entitlements = profile_entitlements(profile, identifier, requested, args.team, identity, args.mode,
                                             device_id=args.device_id)
        prepared[target] = (profile_path, entitlements)
        report["products"].append({"target": target, "bundle": relative, "bundle_identifier": identifier,
                                   "profile_sha256": hashlib.sha256(profile_path.read_bytes()).hexdigest(),
                                   "profile_expiration_utc": utc(profile["ExpirationDate"]).isoformat(),
                                   "entitlements_to_sign": entitlements,
                                   "signature_entitlements_verified": False})
    if args.preflight_only:
        print(json.dumps(report, indent=2))
        return 0
    output = args.output.resolve()
    require(not output.exists(), "Output already exists; refusing to replace previously signed products")
    require(not output.is_relative_to(sdk), "Signing output must be outside the original SDK directory")
    output.mkdir(parents=True)
    # A failed/incomplete output has no signing-manifest.json and is not releasable.
    for app in ("IntelMediaBridgeHost.app", "IntelMediaBridgeClient.app"):
        shutil.copytree(sdk / app, output / app, symlinks=True)
    with tempfile.TemporaryDirectory(prefix="imb-sign-") as temporary:
        for record in report["products"]:  # Driver and client before enclosing host.
            target = record["target"]
            bundle = output / record["bundle"]
            contents, _, _ = bundle_info(bundle)
            profile_path, entitlements = prepared[target]
            shutil.copy2(profile_path, contents / "embedded.provisionprofile")
            entitlements_path = Path(temporary) / (target + ".plist")
            entitlements_path.write_bytes(plistlib.dumps(entitlements))
            command = ["codesign", "--force", "--sign", identity, "--options", "runtime",
                       "--generate-entitlement-der", "--entitlements", str(entitlements_path)]
            if args.mode == "developer-id":
                command.append("--timestamp")
            run(command + [str(bundle)])
            requirement = '=anchor apple generic and identifier "' + record["bundle_identifier"] + '" and certificate leaf[subject.OU] = "' + args.team + '"'
            run(["codesign", "--verify", "--strict", "--all-architectures", "-R", requirement, str(bundle)])
            actual = plistlib.loads(run(["codesign", "--display", "--entitlements", "-", "--xml", str(bundle)]))
            require(actual == entitlements, "Effective signature entitlements differ from the scoped request")
            record["signature_entitlements_verified"] = True
            _, _, executable = bundle_info(bundle)
            record["signed_executable_sha256"] = hashlib.sha256(executable.read_bytes()).hexdigest()
    report["status"] = "signed-not-activated-not-notarized"
    manifest_bytes = (json.dumps(report, indent=2) + "\n").encode()
    with (output / "SHA256SUMS.txt").open("w") as stream:
        for path in sorted(output.rglob("*")):
            if path.is_file() and path != output / "SHA256SUMS.txt":
                stream.write(hashlib.sha256(path.read_bytes()).hexdigest() + "  " + path.relative_to(output).as_posix() + "\n")
        stream.write(hashlib.sha256(manifest_bytes).hexdigest() + "  signing-manifest.json\n")
    # Publish the success manifest only after every signature and checksum.
    temporary_manifest = output / ".signing-manifest.json.tmp"
    temporary_manifest.write_bytes(manifest_bytes)
    temporary_manifest.replace(output / "signing-manifest.json")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (ValueError, KeyError, OSError, plistlib.InvalidFileException, subprocess.CalledProcessError) as error:
        # Never print CMS payloads, keychain inventory, profile device lists or private keys.
        detail = ("Apple tool failed (exit " + str(error.returncode) + "): " + str(error.cmd[0])) if isinstance(error, subprocess.CalledProcessError) else str(error)
        raise SystemExit("Signing stopped: " + detail)
