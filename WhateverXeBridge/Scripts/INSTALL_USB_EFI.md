# Candidate installation notes (manual, experimental USB EFI only)

This directory is a local development candidate for **lab validation only**. Nothing here
was installed, signed with a private certificate, or booted. Do not run it on a daily system
or modify the internal SSD EFI. Keep a backup of the experimental USB EFI.

## Preconditions

- The maintainer has explicitly authorized a physical boot test.
- Work only on a second OpenCore EFI on a USB stick that already boots WhateverXe.
- `packages/WhateverXe-0.9.0-RELEASE.zip` and `packages/WhateverXe-0.9.0-DEBUG.zip` were
  produced by the project's `tools/package.py`; each contains only `WhateverXe.kext` and
  `WhateverXe.kext.dSYM`. WhateverXe.kext is intentionally unsigned, matching the
  repository's established build/packaging flow; do not add ad-hoc or invented kext
  signatures. Preserve the existing OpenCore/AMFIAnchor trust chain and security policy.
- **AppleIntelTGLCompat 0.8.1 is not in this package.** It is a preinstalled external
  dependency supplied by WhateverXe Graphics 0.4.6 under
  `/Library/Extensions/AppleIntelTGLCompat.kext`, and it is **not** an EFI `Kernel > Add`
  entry. Preserve the existing installation and signature; do not copy it to EFI or add it
  to `Kernel > Add`.
- Host tools `tools/wexbridge` and `tools/wexbridge-probe` are ad-hoc signed and verified
  with `codesign --verify --strict`, matching the project's user-space packaging.
- This candidate does not change SIP, AMFI, NVRAM or any launch daemon.
- No XeGfx kexts are present in this package; do not install XeGfx alongside.

## Manual steps (on the USB EFI only)

1. Verify checksums before copying: `sh ./verify_candidate.sh` from this directory must print
   `verify_candidate: ok`.
2. On the USB EFI's kexts directory, back up the existing `WhateverXe.kext` to a timestamped
   folder on your workstation. Do not copy, replace or add `AppleIntelTGLCompat.kext` in
   `EFI/OC/Kexts` or in `Kernel > Add`.
3. Extract the chosen configuration's ZIP (`packages/WhateverXe-0.9.0-RELEASE.zip` for
   normal evaluation or `packages/WhateverXe-0.9.0-DEBUG.zip` for diagnostics) and replace
   only the complete `WhateverXe.kext` bundle in the test EFI. Leave `.dSYM` off the EFI.
4. Keep the existing `Kernel > Add` entry pointing at `WhateverXe.kext`, its order after
   Lilu, and the existing AMFIAnchor/AMFIAnchorInjector entries. Add `-wexbridge` to the USB
   EFI boot-args for this test entry only; keep all existing boot arguments. The hook is
   inactive when the flag is absent.
5. Reboot from the USB EFI.
6. After boot, collect read-only evidence (no `sudo` nvram writes):
   - `./tools/wexbridge-probe > probe-after.json`
   - `kmutil showloaded --list-only | grep -E 'WhateverXe|AppleIntelTGLCompat|XeGfx|Lilu'`
   - `log show --last boot --predicate 'eventMessage CONTAINS "WexBridge"'` (or dmesg
     equivalent) for `WexBridge kernel publication active`.
   - Check `probe-after.json` has `wexbridge_root_properties.WexBridgeState = "active"`,
     `WexBridgeHardwareDispatch = false`, and PCI identity `8086:46a3`, revision `0x0c`,
     subsystem `1025:1616`.
   - Confirm `AppleIntelTGLCompat` is still the preinstalled signed 0.8.1 bundle and is not
     listed in the experimental EFI's `Kernel > Add`.
7. Confirm existing desktop/display/accelerator behavior is unchanged compared to a baseline
   boot without `-wexbridge`. Capture both probe outputs and describe any regression.

## What is expected and what is not

- Expected: read-only `WexBridge*` keys on the IORegistry root, one kernel log line, no new
  media/render/display behavior, no bridge hardware dispatch.
- Not expected / not supported: playback or encode acceleration, colour changes, Metal or
  Vulkan interop, zero-copy scanout, or performance gains. Those remain blocked as described
  in `docs/bridge/KNOWN_BLOCKERS.md`.

If the system fails to boot or shows display/accelerator regression, use the USB EFI's
previous entry or restore the backed-up kext; see `ROLLBACK.md`.
