# Building, signing, installation and removal

**The published SDK_ONLY bundles are unsigned build artifacts. They cannot be
installed as a functional hardware accelerator.** Native library and CLI
checks may be run separately; they do not require activating a dext.

## Compile

Use Xcode with macOS SDK 26 or newer and DriverKit SDK 25 or newer. The CI uses
Xcode 26.3 and records the exact SDK/build versions in its manifest. Build the
portable/native CMake project, then run `Tools/build_darwin.sh Debug` or
`Tools/build_darwin.sh Release`. The script checks platform/SDK prerequisites,
builds the host/driver/client, and checks that each Mach-O is x86_64.

The host contains:

```
IntelMediaBridgeHost.app/Contents/Library/SystemExtensions/
  org.whateverxe.IntelMediaBridge.driver.dext
```

The dext's provider is `IOUserResources`. It has no `IOPCIMatch`, no PCI
transport entitlement and no raw GPU-memory/register access API.

## Legitimate signing and activation

Use an Apple Developer team with approved entitlements and explicit bundle IDs:

| Target | Identifier | Required entitlement |
| --- | --- | --- |
| Host | `org.whateverxe.IntelMediaBridge` | `com.apple.developer.system-extension.install` |
| Driver | `org.whateverxe.IntelMediaBridge.driver` | `com.apple.developer.driverkit` |
| Client | `org.whateverxe.IntelMediaBridge.client` | `com.apple.developer.driverkit.userclient-access` listing the driver ID |

Provision the identifiers under an authorized team, assign the corresponding
profiles and signing identity in Xcode, and build with signing enabled. A team
that cannot register these identifiers must change all three identifiers and
the matching entitlement/registry references consistently before provisioning.
Apple decides approval; the project cannot grant entitlement access.

Host and driver must share the valid team identity. Copy the signed host to
`/Applications`, open it and select **Activate signed extension**. The host
checks signatures, identifiers, team, relevant entitlement and profile presence;
macOS performs the authoritative entitlement/provisioning validation. Follow
the normal System Settings authorization if macOS requests it. Installation
does not enable VP9/AV1 decode in this revision.

No installation step requires changing EFI, replacing WhateverXe, disabling
SIP, bypassing AMFI, changing boot arguments or altering system security policy.
The host refuses unsigned/ad-hoc activation. See Apple's
[DriverKit entitlement](https://developer.apple.com/documentation/driverkit/requesting-entitlements-for-driverkit-development)
and [SystemExtensions](https://developer.apple.com/documentation/systemextensions) documentation.

## Diagnose an authorized installation

Run the CLI inside the signed client bundle, preserving its provisioning profile:

```sh
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl probe
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl probe --require-hardware
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl hardware-open vp9 10 3840 2160
```

A completed query is not hardware availability. `hardware-open` currently
returns `backend_unavailable`, exit 3. Missing service or authorization produces
a transport error, exit 5; this is distinct from a loaded but unavailable
backend. CPU inspection has its own explicit mode and never returns frames.

## Remove

Open the signed host and choose **Deactivate extension**. It submits an
`OSSystemExtensionRequest` deactivation request and reports success, pending
approval/restart or failure from the OS. After deactivation completes, the host
and client app bundles can be removed normally. Retain the correctly signed host
until deactivation finishes. No EFI/kext cleanup is part of this product.

Portuguese step-by-step notes: [Packaging/INSTALLATION.pt-BR.md](../Packaging/INSTALLATION.pt-BR.md).
