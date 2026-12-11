#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Signing preflight contracts derived from Apple's profile/identity model.

Runs production profile checks and SDK-to-signing entry with modeled Apple
command responses. It does not qualify CMS trust, codesign, or OS activation.
"""
import contextlib
import copy
import datetime
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import plistlib
import subprocess
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("sign_products", ROOT / "Tools/sign_products.py")
signer = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(signer)
TEAM = "ABCDEFGHIJ"
PREFIX = "1234567890"  # Apple permits App ID prefixes that differ from Team ID.
CERTIFICATE = b"synthetic-certificate-not-an-Apple-identity"
IDENTITY = hashlib.sha1(CERTIFICATE).hexdigest().upper()
DEVICE = "synthetic-provisioning-device"
NOW = datetime.datetime(2026, 1, 2, tzinfo=datetime.timezone.utc)


def profile(identifier, requested, mode="development"):
    result = {
        "TeamIdentifier": [TEAM], "ApplicationIdentifierPrefix": [PREFIX],
        "ExpirationDate": datetime.datetime(2099, 1, 1),
        "DeveloperCertificates": [CERTIFICATE],
        "Entitlements": {"com.apple.application-identifier": PREFIX + "." + identifier,
                         "com.apple.developer.team-identifier": TEAM, **requested},
    }
    if mode == "development":
        result["ProvisionedDevices"] = [DEVICE]
    else:
        result["ProvisionsAllDevices"] = True
    return result


class SigningContracts(unittest.TestCase):
    def test_explicit_identity_narrow_claim_and_distinct_app_prefix(self):
        requested = {"com.apple.developer.driverkit.userclient-access": [signer.DRIVER_ID]}
        p = profile("org.whateverxe.IntelMediaBridge.client", requested)
        p["Entitlements"]["com.apple.developer.driverkit.userclient-access"] = ["org.whateverxe.*"]
        p["Entitlements"]["unrequested.right"] = True
        result = signer.profile_entitlements(p, "org.whateverxe.IntelMediaBridge.client", requested,
                                            TEAM, IDENTITY, "development", NOW, DEVICE)
        self.assertEqual(result["com.apple.developer.driverkit.userclient-access"], [signer.DRIVER_ID])
        self.assertEqual(result["com.apple.application-identifier"], PREFIX + ".org.whateverxe.IntelMediaBridge.client")
        self.assertNotIn("unrequested.right", result)

    def test_invalid_authorizations_reject(self):
        requested = {"com.apple.developer.driverkit": True, "com.apple.security.app-sandbox": True}
        valid = profile(signer.DRIVER_ID, requested)
        del valid["Entitlements"]["com.apple.security.app-sandbox"]  # Unrestricted macOS entitlement.
        self.assertTrue(signer.profile_entitlements(valid, signer.DRIVER_ID, requested, TEAM, IDENTITY,
                                                    "development", NOW, DEVICE)["com.apple.security.app-sandbox"])
        variants = []
        for key, value in (("TeamIdentifier", ["WRONGTEAM1"]),
                           ("ExpirationDate", datetime.datetime(2026, 1, 1)),
                           ("DeveloperCertificates", [b"wrong certificate"]),
                           ("ProvisionedDevices", ["different device"])):
            p = copy.deepcopy(valid)
            p[key] = value
            variants.append(p)
        for key, value in (("com.apple.developer.driverkit", False),
                           ("com.apple.developer.driverkit", 1),
                           ("com.apple.developer.team-identifier", "WRONGTEAM1"),
                           ("com.apple.application-identifier", PREFIX + ".*"),
                           ("com.apple.application-identifier", PREFIX + ".different.app")):
            p = copy.deepcopy(valid)
            p["Entitlements"][key] = value
            variants.append(p)
        for invalid in variants:
            with self.subTest(profile=invalid), self.assertRaises(ValueError):
                signer.profile_entitlements(invalid, signer.DRIVER_ID, requested, TEAM, IDENTITY,
                                            "development", NOW, DEVICE)

    def test_distribution_needs_distribution_profile_and_no_debug_claim(self):
        required = {"com.apple.developer.system-extension.install": True}
        p = profile("org.whateverxe.IntelMediaBridge", required, "developer-id")
        p["Entitlements"]["get-task-allow"] = True  # An allowlist is not a signed claim.
        result = signer.profile_entitlements(p, "org.whateverxe.IntelMediaBridge", required,
                                            TEAM, IDENTITY, "developer-id", NOW)
        self.assertNotIn("get-task-allow", result)
        del p["ProvisionsAllDevices"]
        with self.assertRaises(ValueError):
            signer.profile_entitlements(p, "org.whateverxe.IntelMediaBridge", required,
                                        TEAM, IDENTITY, "developer-id", NOW)

    def test_production_preflight_and_signing_order_and_failure(self):
        with tempfile.TemporaryDirectory() as temporary:
            sdk = Path(temporary) / "sdk-only"
            sdk.mkdir()
            records, profiles, arguments = [], {}, ["--sdk", str(sdk), "--team", TEAM, "--identity", IDENTITY,
                                                   "--mode", "development", "--device-id", DEVICE, "--preflight-only"]
            for target, (identifier, relative) in signer.TARGETS.items():
                bundle = sdk / relative
                contents = bundle if target == "driver" else bundle / "Contents"
                executable = contents / "program" if target == "driver" else contents / "MacOS/program"
                executable.parent.mkdir(parents=True, exist_ok=True)
                executable.write_bytes(b"synthetic-Mach-O-boundary")
                (contents / "Info.plist").write_bytes(plistlib.dumps({"CFBundleIdentifier": identifier,
                    "CFBundleExecutable": "program", "CFBundleShortVersionString": "0.3.0", "CFBundleVersion": "3"}))
                records.append({"bundle_identifier": identifier, "sha256": hashlib.sha256(executable.read_bytes()).hexdigest(),
                                "version": "0.3.0", "build_version": "3",
                                "files_sha256": {path.relative_to(bundle).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
                                                 for path in bundle.rglob("*") if path.is_file()}})
                requested = plistlib.loads((ROOT / "Packaging" / (target.title() + ".entitlements")).read_bytes())
                path = Path(temporary) / (target + ".provisionprofile")
                path.write_bytes(b"synthetic-CMS-boundary")
                profiles[str(path.resolve())] = plistlib.dumps(profile(identifier, requested))
                arguments += ["--" + target + "-profile", str(path)]
            (sdk / "build-manifest.json").write_text(json.dumps({"products": records, "code_signing": "disabled",
                "source_commit": "a" * 40, "source_tree_dirty": False, "configuration": "Release"}))
            calls = []
            signed = {}

            def apple_boundary(command):
                calls.append(command)
                if command[0] == "lipo":
                    return b"x86_64\n"
                if command[:2] == ["security", "find-identity"]:
                    return ('1) ' + IDENTITY + ' "Apple Development: synthetic (' + TEAM + ')"\n').encode()
                if command[:3] == ["security", "cms", "-D"]:
                    return profiles[command[-1]]
                if command[:2] == ["codesign", "--force"]:
                    entitlements = Path(command[command.index("--entitlements") + 1])
                    signed[command[-1]] = entitlements.read_bytes()
                    self.assertIn("--generate-entitlement-der", command)
                    return b""
                if command[:2] == ["codesign", "--verify"]:
                    self.assertTrue(command[command.index("-R") + 1].startswith("=anchor apple generic"))
                    self.assertIn(command[-1], signed)
                    return b""
                if command[:2] == ["codesign", "--display"]:
                    return signed[command[-1]]
                self.fail("Unexpected Apple boundary call: " + command[0])

            with patch.object(signer.platform, "system", return_value="Darwin"), patch.object(signer, "run", apple_boundary):
                output = io.StringIO()
                with contextlib.redirect_stdout(output):
                    self.assertEqual(signer.main(arguments), 0)
                report = json.loads(output.getvalue())
                self.assertEqual(len(report["products"]), 3)
                self.assertEqual(report["status"], "preflight-passed-not-signed")
                self.assertFalse(report["activated"])
                self.assertFalse(report["physical_decode_qualified"])
                self.assertNotIn(DEVICE, output.getvalue())
                self.assertFalse(any(command[0] == "codesign" for command in calls))
                calls.clear()
                signed_output = Path(temporary) / "signed"
                sign_args = [arg for arg in arguments if arg != "--preflight-only"] + ["--output", str(signed_output)]
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(signer.main(sign_args), 0)
                order = [Path(command[-1]).name for command in calls if command[:2] == ["codesign", "--force"]]
                self.assertEqual(order, [signer.DRIVER_ID + ".dext", "IntelMediaBridgeClient.app", "IntelMediaBridgeHost.app"])
                result = json.loads((signed_output / "signing-manifest.json").read_text())
                self.assertEqual(result["status"], "signed-not-activated-not-notarized")
                self.assertTrue(all(item["signature_entitlements_verified"] for item in result["products"]))
                self.assertFalse(any(sdk.rglob("embedded.provisionprofile")))
                failed_output = Path(temporary) / "failed-signing"

                def fail_verification(command):
                    if command[:2] == ["codesign", "--verify"]:
                        raise subprocess.CalledProcessError(1, command)
                    return apple_boundary(command)

                with patch.object(signer, "run", fail_verification), self.assertRaises(subprocess.CalledProcessError):
                    signer.main(sign_args[:-1] + [str(failed_output)])
                self.assertFalse((failed_output / "signing-manifest.json").exists())
                # A plist change or extra resource must not inherit the old source attribution.
                plist_path = sdk / "IntelMediaBridgeClient.app/Contents/Info.plist"
                original = plist_path.read_bytes()
                info = plistlib.loads(original)
                info["UnreviewedMetadata"] = "changed"
                plist_path.write_bytes(plistlib.dumps(info))
                with self.assertRaisesRegex(ValueError, "bundle files differ"):
                    signer.main(arguments)
                plist_path.write_bytes(original)
                extra = sdk / "IntelMediaBridgeClient.app/Contents/extra-resource"
                extra.write_bytes(b"not in the reviewed build")
                with self.assertRaisesRegex(ValueError, "bundle files differ"):
                    signer.main(arguments)
                extra.unlink()
                # Corrupt one product: production entry must stop before profile processing/signing.
                (sdk / "IntelMediaBridgeClient.app/Contents/MacOS/program").write_bytes(b"changed")
                calls.clear()
                with self.assertRaisesRegex(ValueError, "bundle files differ"):
                    signer.main(arguments)
                self.assertFalse(any(command[0] == "security" for command in calls))


if __name__ == "__main__":
    unittest.main()
