# Tahoe Intel Graphics Observatory
Independent research branch, based on the existing Intel macOS driver research archive. No change to the production kext or releases.

## Evidence layers
1. Environment: OS build, CPU architecture, virtual machine model, Xcode.
2. Installed kext metadata: bundle identifiers, versions, declared dependencies and selected IOKit matching metadata. Installed is not loaded.
3. Loaded graphics bundles and selected IORegistry class/entry names. Loaded does not establish a physical GPU.
4. System Profiler graphics adapter inventory and WindowServer process presence.
5. Public API probe: CoreGraphics main display, IOSurface allocation, VideoToolbox hardware-decode capability flags, Metal device enumeration and a bounded blit/readback test.
6. Collector unit tests and per-command exit states. No GPU is an observation, not a failed collector.

The runner is a VM. VideoToolbox capability flags are not successful video decode; IOSurface allocation is not GPU acceleration; Metal device enumeration is not hardware execution; successful readback is evidence of the exposed device path, not proof of Intel Xe-LP acceleration. IORegistry class relationships and matching metadata are clues, not a private ABI specification.

Reports contain selected metadata only; no Apple binaries, disassembly, private user-client calls, device register access, serial numbers, credentials, or unrestricted system dumps. No SIP changes or elevated permissions. Results need comparison with a physical supported Intel Mac and the Acer target before transferring hypotheses to the driver.

Workflow: .github/workflows/tahoe-intel-observatory.yml. Artifact contains JSON reports and probe build diagnostics. Sources: https://docs.github.com/en/actions/reference/runners/github-hosted-runners ; https://developer.apple.com/documentation/metal/mtldevice ; https://developer.apple.com/documentation/videotoolbox ; https://developer.apple.com/documentation/iosurface .
