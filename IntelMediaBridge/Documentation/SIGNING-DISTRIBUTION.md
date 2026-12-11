# Signing and distribution gates

This process is prepared for a developer team that has the required real Apple
permissions. No certificate, Team ID, provisioning profile or activated driver
is supplied or claimed by this repository. The current CI outputs remain
**SDK_ONLY**, and no installation is performed automatically.

## Existing product layout

`IntelMediaBridgeHost.app` embeds
`Contents/Library/SystemExtensions/org.whateverxe.IntelMediaBridge.driver.dext`.
The client is packaged separately as `IntelMediaBridgeClient.app` so its code
signature and provisioning profile remain together. The driver's provider is
`IOUserResources`; the product does not request a second PCI owner.

| Target | Identifier in source | Entitlement source / requirement |
| --- | --- | --- |
| Host | `org.whateverxe.IntelMediaBridge` | `Packaging/Host.entitlements`: `com.apple.developer.system-extension.install` |
| Driver | `org.whateverxe.IntelMediaBridge.driver` | `Packaging/Driver.entitlements`: `com.apple.developer.driverkit` and app sandbox |
| Client | `org.whateverxe.IntelMediaBridge.client` | `Packaging/Client.entitlements`: `com.apple.developer.driverkit.userclient-access` listing the driver identifier |

Apple's [DriverKit entitlement process](https://developer.apple.com/documentation/driverkit/requesting-entitlements-for-driverkit-development)
ties granted capabilities to the team/profile. The
[client entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.driverkit.userclient-access)
names the dexts that the app may open. Source plist files declare requests; they
do not grant these rights. No allow-any-client entitlement is added.
`com.apple.developer.driverkit.communicates-with-drivers` is the iPadOS
alternative, not the macOS user-client entitlement used by this product.

## Reproducible preparation once credentials exist

1. Fix the exact git commit and preserve its passing Debug/Release software
   qualification. Record Xcode, macOS SDK, DriverKit SDK and x86_64 architecture.
2. Register three explicit bundle IDs under the authorized team. If the current
   identifiers cannot be registered, change `BundleIdentifiers.h`, target build
   settings, plist references, the client entitlement, and the identifier checks
   in `build_darwin.sh`/`sign_products.py` together before provisioning. Rebuild
   and verify the resulting source revision; do not relabel compiled bundles.
3. Obtain the appropriate granted DriverKit/SystemExtensions/client profiles
   through Apple's normal developer workflow. Keep private keys and profiles
   outside the repository and published diagnostics.
4. Keep the certificate and its private key in the authorized Mac's keychain.
   Use `security find-identity -v -p codesigning` locally to select the exact
   certificate SHA-1. Do not upload private keys, keychain passwords or full
   provisioning profiles to an issue or build log.
5. Run the preflight below against the freshly built `sdk-only` directory.
   It verifies the complete file inventory and hashes of each bundle, including
   Info.plists and resources, plus bundle IDs, expanded versions and
   x86_64 architecture against the original build manifest. Profiles must name
   the exact bundle IDs and authorize the selected certificate, team and
   restricted entitlements. Expired profiles and mismatched distribution types
   fail before signing. macOS App ID prefixes need not equal the Team ID.
6. Run the same command with `--output /tmp/imb-signed` in place of
   `--preflight-only`. This copies the existing products into a new directory,
   embeds the corresponding profiles and signs the driver, client, then host.
   The original SDK artifacts remain untouched. Signature verification requires
   an Apple-issued signing identity, the expected team/identifier, and the exact
   scoped entitlements. A failed output has no `signing-manifest.json` and must
   not be distributed.

For direct distribution, use a **Developer ID Application** identity and three
corresponding Developer ID profiles with the granted rights:

```sh
python3 IntelMediaBridge/Tools/sign_products.py \
  --sdk /tmp/imb-release/sdk-only \
  --team YOURTEAMID --identity CERTIFICATE_SHA1 \
  --mode developer-id \
  --host-profile /private/path/host.provisionprofile \
  --driver-profile /private/path/driver.provisionprofile \
  --client-profile /private/path/client.provisionprofile \
  --preflight-only
```

The same tool is included in SDK packages as `Tools/sign_products.py`; it uses
the package's `sdk-only/build-manifest.json` and does not require a git checkout.
For authorized development use `--mode development`, an **Apple Development**
identity and corresponding development profiles, plus `--device-id` with the
target's registered provisioning UDID. All three profiles must include that
device. The device ID and device lists are not emitted in the report.

`signing-manifest.json` records public source/certificate/team identity, profile
hashes and expiry, requested entitlements and their observed signature match.
The status is **signed-not-activated-not-notarized**. The readable CMS profile
view is a diagnostic preflight; Apple's authoritative profile/DER and runtime
authorization checks still occur in macOS. No local tool can grant DriverKit
rights. See [TN3125](https://developer.apple.com/documentation/technotes/tn3125-inside-code-signing-provisioning-profiles)
and [TN3127](https://developer.apple.com/documentation/technotes/tn3127-inside-code-signing-requirements).

The alternative is to configure the same per-target identities/profiles in the
existing Xcode project and build with signing enabled. The SDK build script
intentionally continues to compile unsigned products. All three Info.plists
take the marketing and build versions from `Packaging/Common.xcconfig`; the
build verifies their expanded values so a later signed update can advance the
driver's `CFBundleVersion` through the existing replacement delegate.

`Sources/IntelMediaBridge/HostMain.m` already checks signatures, nonempty team
identity, host/driver identity agreement, relevant entitlements and profile
presence before requesting activation. It rejects ad-hoc/unsigned activation.
Its checks are preliminary: macOS remains the authority for profile, entitlement
and signature validity. The source does not contain a profile generator or an
approval bypass.

## Distribution

For direct Developer ID distribution, follow Apple's
[notarization workflow](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution):
use the appropriate Developer ID signing identity, valid signatures for nested
executables, hardened runtime where required, secure timestamps and no enabled
debugging entitlement in the distribution product. Submit the completed package
through the current Xcode/notarytool workflow, inspect the returned log, and
staple/validate the successful ticket before publishing the final signed hashes.
Notarization is not DriverKit entitlement approval and is not hardware
qualification. The Mac App Store distribution route has its own review and
packaging requirements; it is not asserted to be configured here.

Keep unsigned SDK_ONLY artifacts named and manifested as such. Do not relabel
them installable after ad-hoc signing. The signing tool creates a separate
manifest and hashes; it does not rename the original SDK package or imply
notarization. After successful notarization, staple the ticket, validate it and
regenerate final distribution hashes, because stapling changes the delivered
bundles. Keep the notary result alongside the signing manifest, with credentials
and profile contents excluded from public diagnostics.

## User-controlled activation and update

After a correctly signed build is available, put the host in an appropriate
Applications directory and use its **Activate signed extension** action. The
host submits the normal `OSSystemExtensionRequest`; macOS validates the bundle
and can request approval or a restart. The
[system extension installation contract](https://developer.apple.com/documentation/systemextensions/installing-system-extensions-and-drivers)
defines these checks. No EFI edit, stable-kext replacement or security-policy
change belongs to this process.

The host's replacement delegate accepts only a newer version of the same driver
identifier. Preserve the previous signed host until a change is accepted, and
retain both manifests for diagnosis. An update request or a registry entry proves
only lifecycle progress; decoder admission/output and hardware evidence remain
separate. Running the CLI binary outside its containing signed client bundle can
lose the expected provisioning context and is not the documented product path.

## Deactivation and removal

Use **Deactivate extension** in the correctly signed host and wait for the
reported OS result. Apple's
[deactivation contract](https://developer.apple.com/documentation/systemextensions/ossystemextensionrequest/deactivationrequest(forextensionwithidentifier:queue:))
allows completion after a restart; a pending extension may still appear
operational until then. Keep the host available until deactivation finishes,
then remove the app bundles normally. No system-volume rollback, EFI cleanup or
driver-security bypass is involved.

## Qualification status

| Gate | Current status |
| --- | --- |
| Driver/host/client source and entitlement declarations | Implemented from earlier phases and preserved |
| Unsigned SDK build and package | Covered by the exact revision's CI, see [QUALITY.md](QUALITY.md) |
| Version propagation and signing preflight/tool | Implemented; portable tests model Apple command boundaries, not certificate trust or actual signing |
| Real team/certificates/provisioning | Unavailable in this execution; not fabricated |
| Signed product/notarization | Not performed |
| Activated dext on macOS/Acer | Not observed |
| NativeVideoToolbox first-frame run | Not observed on the Acer; procedure in [NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md) |
| Custom iHD backend | Blocked independently on the missing authorized owner service |

The project owner must supply the authorized **Team ID**, access to register
the three **explicit App IDs**, Apple's granted **DriverKit/client rights**,
the appropriate **Apple Development or Developer ID Application certificate
with its private key in the local keychain**, and **three matching provisioning
profiles**. Development additionally needs the registered target device in all
profiles. Direct distribution needs a successful notarization using credentials
kept locally. None of those materials is present in this execution, so a signed
product cannot be produced here. An activated service would still need the
separate GPU-owner backend and physical decode validation.

See [INSTALLATION.md](INSTALLATION.md) for existing build/client commands and
[NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md) for the separate MediaExtension
entitlement and application opt-in requirements.
