# v1.0.06 — HDMI route evidence

## Finding
AppleALC uses a NUL-terminated OSData value when creating hda-gfx (see [kern_alc.cpp](https://github.com/acidanthera/AppleALC/blob/master/AppleALC/kern_alc.cpp), sizeof("onboard-1")). The existing read-only HDMI probe compared that representation as opaque bytes against a printable OSString. Thus identical textual route intent could appear different. Normalize one trailing NUL only after a nonempty printable ASCII prefix; preserve opaque binary tokens, length bounds and redaction. Add an explicit diagnostic category. This is textual agreement only, not proof of physical codec or connector association.

## Validation
The repository hdmi_audio_probe regression passed in [GitHub CI #443](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46998419075) and [GitLab #98](https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/3145866023). Earlier local extracted-harness results were not independently verified and are withdrawn. No physical audio claim.

## Integration boundary
The existing C++ ELD and DIP contracts are standalone; no runtime caller of HDMIAudioPayload was found in kern_xe.cpp at this base. Linux [i915 audio documentation](https://www.kernel.org/doc/html/v6.3/gpu/i915.html) and [intel_audio.c](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/refs/heads/master/drivers/gpu/drm/i915/display/intel_audio.c) establish the need to coordinate display and HDA ownership, ELD and codec enable/disable. They do not establish Apple donor ABI or authorize port/pin mapping. Before runtime integration, collect actual connected/disconnected AppleGFXHDA/IOHDACodecDevice and framebuffer evidence, compare matched boot UUID, and establish native notification and lifetime ownership. Preserve the working video path, no fabricated ELD, no new MMIO or HDA commands, no EFI change. Scite search returned no directly applicable Apple donor evidence.

## CI
Require hdmi_audio_probe, hdmi_audio_payload, hdmi_hotplug_replay and existing display regressions in independent GitLab source qualification; retain GitHub native builds and HDMI reference ABI audit. No assertion of working HDMI sound.
