# Signing and distribution gates

This process is prepared for a developer team that has the required real Apple
permissions. No certificate, Team ID, provisioning profile or activated driver
is supplied or claimed by this phase. The current build outputs remain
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

## Reproducible preparation once credentials exist

1. Fix the exact git commit and preserve its passing Debug/Release software
   qualification. Record Xcode, macOS SDK, DriverKit SDK and x86_64 architecture.
2. Register three explicit bundle IDs under the authorized team. If the current
   identifiers cannot be registered, change `BundleIdentifiers.h`, target build
   settings, plist references and the client entitlement together before
   provisioning; do not sign inconsistent names.
3. Obtain the appropriate granted DriverKit/SystemExtensions/client profiles
   through Apple's normal developer workflow. Keep private keys and profiles
   outside the repository and published diagnostics.
4. Select the real team and matching per-target profile/signing configuration
   in the existing Xcode project. Host and embedded dext must have the expected
   identity relationship. A profile for one target is not interchangeable with
   the others.
5. Build the existing driver, host and client schemes with signing enabled in
   that configured project. `Tools/build_darwin.sh` intentionally forces unsigned
   output; use it for SDK qualification, not as a signed-distribution command.
6. Verify each target's signature, embedded profile, identifier, architecture
   and effective entitlements. Preserve the verification log and public artifact
   hashes; never include signing secrets. Check the embedded dext separately
   before checking the enclosing host.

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
them installable after ad-hoc signing. A future signed artifact needs its own
manifest with exact source, certificate/team public identity, effective
entitlements, profile identity/expiry and notarization result, with private
material excluded.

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
| Real team/certificates/provisioning | Unavailable in this execution; not fabricated |
| Signed product/notarization | Not performed |
| Activated dext on macOS/Acer | Not observed |
| NativeVideoToolbox first-frame run | Not observed on the Acer; procedure in [NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md) |
| Custom iHD backend | Blocked independently on the missing authorized owner service |

See [INSTALLATION.md](INSTALLATION.md) for existing build/client commands and
[NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md) for the separate MediaExtension
entitlement and application opt-in requirements.
