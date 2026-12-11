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

Alternatively, the included `Tools/sign_products.py` accepts the existing
`sdk-only` products and three actual profiles, checks their identities and
complete bundle hashes, and signs copies with a local Apple keychain identity.
Use `--preflight-only` first; the concrete command and required materials are in
[SIGNING-DISTRIBUTION.md](SIGNING-DISTRIBUTION.md). It never activates the dext
or notarizes automatically. A successful signing result remains
`signed-not-activated-not-notarized` until those distinct steps are verified.

Host and driver must share the valid team identity. Copy the signed host to
`/Applications`, open it and select **Activate signed extension**. The host
checks signatures, identifiers, team, relevant entitlement and profile presence;
macOS performs the authoritative entitlement/provisioning validation. Follow
the normal System Settings authorization if macOS requests it. Installation alone does not add VP9/AV1 capability. The conditional native
executor requires VP9 hardware support already exposed by the native stack.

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

## VP9 preparation and native reference command

After legitimate activation and signing, the client can transfer complete raw
VP9 frames (not IVF containers):

```sh
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl prepare-vp9 8 1920 1080 frame.vp9
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl decode-vp9 1920 1080 frame.vp9 new-output.nv12
```

`prepare-vp9` accepts a sequence of raw frames and commits syntax only. The
`decode-vp9` command accepts one visible P0 key frame, requires exact dimensions,
prepares it in the real dext, then explicitly requests NativeVideoToolbox hardware
on the observed target GPU. It fails if unavailable; it never invokes a software
fallback. Output is created exclusively and never overwrites an existing file.
A failed write can leave a partial file, reported as failure. No successful
end-to-end target execution has yet been recorded.

Generate an independent reference with
`python3 Tools/make_vp9_reference.py --help`, then compare using the existing
`intelmedia-bench compare nv12` command. The reference helper invokes a software
decoder only offline; it is not part of the product decode path. Pixels alone do
not prove physical engine execution.

## KPI and AV1 preparation

With the same legitimately activated dext and signed client, the additive
commands query the production KPI contract and prepare AV1 frame packets:

```sh
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl kpi-status
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl prepare-av1 8 1920 1080 key.obu inter.obu
```

`kpi-status` reports the actual compiled execution domain and the configured
target, with zero available custom owner capabilities. This is not a new GPU
observation. `prepare-av1` accepts one complete low-overhead frame packet per
file, including its frame header and tiles; the initial packet must supply a
usable sequence and key frame. It does not accept an IVF container as a packet.
Use `10` instead of `8` only for admitted Main 10-bit input. The command reuses
the frame transport, queries the matching selected scratch plan, commits syntax
and reports no decoded pixels or GPU resources. Unsupported syntax fails
explicitly; see [AV1-VIDEO.md](AV1-VIDEO.md).

No successful signed invocation of these commands on the Acer is claimed by
SDK compilation. The full signing/distribution procedure is in
[SIGNING-DISTRIBUTION.md](SIGNING-DISTRIBUTION.md); the observed software/SDK
qualification is recorded by exact revision in [QUALITY.md](QUALITY.md).

## Remove

Open the signed host and choose **Deactivate extension**. It submits an
`OSSystemExtensionRequest` deactivation request and reports success, pending
approval/restart or failure from the OS. After deactivation completes, the host
and client app bundles can be removed normally. Retain the correctly signed host
until deactivation finishes. No EFI/kext cleanup is part of this product.

Portuguese step-by-step notes: [Packaging/INSTALLATION.pt-BR.md](../Packaging/INSTALLATION.pt-BR.md).
