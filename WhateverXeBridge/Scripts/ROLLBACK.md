# Rollback

All rollback actions are manual. This candidate never modifies the SSD EFI, never writes
NVRAM from a script, never unloads/loads kexts and never reboots automatically.

## Before booting

- Keep a copy of the previous USB EFI `WhateverXe.kext` in a dated folder on the
  workstation.
- Leave the existing `/Library/Extensions/AppleIntelTGLCompat.kext` (0.8.1) and its
  WhateverXe Graphics installation untouched; do not add it to EFI or `Kernel > Add`.
- Keep a second OpenCore boot entry without `-wexbridge` so you can compare behavior.

## If the `-wexbridge` boot regresses

1. Boot the USB EFI entry without `-wexbridge` (the hook is not called and no bridge state
   is allocated). This is the first check and requires no file changes.
2. If needed, boot the previous USB EFI or restore the backed-up `WhateverXe.kext` into the
   USB EFI kexts folder, then reboot from that USB EFI. Do not alter `AppleIntelTGLCompat`,
   the Graphics package, SIP/AMFI or NVRAM.
3. Remove `-wexbridge` from the test boot entry's boot-args in the USB EFI configuration.
4. If the machine does not reach the desktop, use the existing OpenCore picker/recovery path
   on that USB stick. Do not attempt automated EFI or NVRAM edits from this repository.

## Collecting a report

If a regression occurs, before changing anything further, save from the USB boot (or recovery
if accessible): `probe.json` from `tools/wexbridge-probe`, the kernel panic/log snippet
containing `WexBridge`, `kmutil showloaded --list-only` output, and the exact USB EFI
configuration/boot-args used. Attach them to the maintainer notes with the candidate commit
from `manifest.json`. Keep the failed candidate directory for reproduction.
