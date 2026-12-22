# Candidate installation notes (manual, experimental USB EFI only)

This directory is a local development candidate for **lab validation only**. Nothing here
was installed, signed by this script, or booted. Do not run it on a daily system or modify
the internal SSD EFI. Keep a backup of the experimental USB EFI.

## Preconditions

- The maintainer has explicitly authorized a physical boot test.
- Work only on a second OpenCore EFI on a USB stick that already boots WhateverXe.
- The kexts in `kexts/DEBUG` and `kexts/RELEASE` are unsigned local builds; follow the
  project's normal signing/release workflow before loading them. This candidate does not
  change SIP, AMFI, NVRAM or any launch daemon.
- No XeGfx kexts are present in this package; do not install XeGfx alongside.

## Manual steps (on the USB EFI only)

1. Verify checksums before copying: `sh ./verify_candidate.sh` from this directory must print
   `verify_candidate: ok`.
2. On the USB EFI's kexts directory, back up existing `WhateverXe.kext` and
   `AppleIntelTGLCompat.kext` (and any dSYM not needed on EFI) to a timestamped folder on
   your workstation.
3. Replace those two kexts with the chosen configuration (`kexts/RELEASE` or `kexts/DEBUG`).
4. Add `-wexbridge` to the USB EFI boot-args for this test entry only. Keep existing boot
   arguments needed by WhateverXe. The hook is inactive when the flag is absent.
5. Reboot from the USB EFI.
6. After boot, collect read-only evidence (no `sudo` nvram writes):
   - `./tools/wexbridge-probe > probe-after.json`
   - `kmutil showloaded --list-only | grep -E 'WhateverXe|AppleIntelTGLCompat|XeGfx|Lilu'`
   - `log show --last boot --predicate 'eventMessage CONTAINS "WexBridge"'` (or dmesg
     equivalent) for `WexBridge kernel publication active`.
   - Check `probe-after.json` has `wexbridge_root_properties.WexBridgeState = "active"`,
     `WexBridgeHardwareDispatch = false`, and PCI identity `8086:46a3`, revision `0x0c`,
     subsystem `1025:1616`.
7. Confirm existing desktop/display/accelerator behavior is unchanged compared to a baseline
   boot without `-wexbridge`. Capture both probe outputs and describe any regression.

## What is expected and what is not

- Expected: read-only `WexBridge*` keys on the IORegistry root, one kernel log line, no new
  media/render/display behavior, no bridge hardware dispatch.
- Not expected / not supported: playback or encode acceleration, colour changes, Metal or
  Vulkan interop, zero-copy scanout, or performance gains. Those remain blocked as described
  in `docs/bridge/KNOWN_BLOCKERS.md`.

If the system fails to boot or shows display/accelerator regression, use the USB EFI's
previous entry or restore the backed-up kexts; see `ROLLBACK.md`.
