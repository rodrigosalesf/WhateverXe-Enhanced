# E6 consolidated development batch — initial candidate

Base: E5.1 RC Final a064a1246e19448f4971b5a3747895bd0bca1600 (CI #180 passed; E5.1 final physical qualification still pending). Isolated E6 branch, no merge or release until the gates are met.

## Actual implementation
The existing exact-donor Display12 RGB modeset path now supports experimental `-wex-e6-spatial` for physical 0x46A3 and a firmware-qualified internal port (DDI 0/1) whose currently bound, validated EDID advertises 6 bpc, with an already requested 6-bpc RGB SST stream. Unknown/8+/external/non-RGB plans, other PCI devices, Display13 native path and ADL-S are unchanged. FRC cannot be inferred from EDID. The plan sets the documented spatial dither type, enable and 6-bpc target only. No new link parameters, gamma/LUT, framebuffer format, offsets, or direct dither MMIO writes. A retained mode whose live dither fields differ requests the existing full native modeset, rather than changing the running pipe. A plan-only property is not proof of application. Disable argument and reboot for policy rollback; keep a separate E5.1 EFI backup.

Reference (original policy implementation, not transplanted Linux code): Linux i915, commit 7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2, [intel_display.c](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/display/intel_display.c) and [i915_reg.h](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/i915_reg.h). Native transport depth and dither target have different meanings on Display12 and Display13; do not extend the policy without qualification. Existing TGL retained route donor preflight remains mandatory. Exact donor replay and physical effectiveness still pending.

## Evidence and visual protocol
Generate input: `python3 tools/e6_display_probe.py pattern ~/Desktop/e6-ramp.png`. 16-bit RGB PNG with sRGB marker and six grayscale/dark/channel ramps; no claim about actual compositor output. Capture read-only properties on macOS (raw files may contain private data, do not publish):
```sh
ioreg -a -r -d 1 -k TGLPanelDepthLast > ~/Desktop/e6-panel.plist
ioreg -a -r -d 1 -k TGLRetainedDepthLast > ~/Desktop/e6-retained.plist
ioreg -a -r -d 1 -k WEXE6SpatialPlan > ~/Desktop/e6-plan.plist
python3 tools/e6_display_probe.py inspect ~/Desktop/e6-panel.plist
python3 tools/e6_display_probe.py inspect ~/Desktop/e6-retained.plist
python3 tools/e6_display_probe.py inspect ~/Desktop/e6-plan.plist
```
Use baseline E5.1, E6 flag-off, then E6 flag-on on same OS/payload, known-good EFI, ICC profile, native resolution, refresh, brightness, same app, PNG at 100% scale and fixed camera exposure; record actual boot UUID. Use screenshots viewed on a separate good display and fixed-exposure panel photos, compare banding, dark detail, neutrality and noise. Record 6/8-bpc link, dither state, modeset readback, and actual panel part number when available. Check Finder/Dock transparency, brightness, alternative resolution, external display, Metal probe and normal use. Stop at black screen, flicker, regressions or panic. No long-stability claim. Compare upstream only if safe and same configuration. No automatic grade of visual quality.

## Module status
- E6.1/2/3/9: first bounded functional plan, EDID depth and evidence parsing; physical proof and expansion pending. FRC, DPCD data and model-specific allowlist not yet qualified.
- E6.4/5/6/7/8: deterministic visual input and comparison procedure only; no proven gradient, compositor, gamma, color precision or transparency improvement yet.
- E6.10: CI gates for policy/decoder and existing DEBUG/RELEASE; static warnings, native donor checks, physical validation, audit, rollback and publication pending. No release tag support added before qualification. Keep Metal 3/media E8 and E7 separate.

## Physical observation and Display13 follow-up (29 Nov 2026)
Acer A515-57 user output confirmed RELEASE UUID BF637624-D5C1-3048-AF40-B28A74D2E806 and exact boot argument, TGLPanelDepthReady, internal DDI 0 EDID maximum 6 bpc, RGB timing mask 2 -> 1. WEXDisplay13BootReady and WEXDisplay13BootHandoff were present; WEXE6SpatialPlan and TGLRetainedHook absent. Initial E6 excluded Display13, explaining the missing plan. The follow-up reuses the Display13 RGB modeset and existing lock/port/EDID guards; only known SDR, six-bpc internal output on 46A3, opt-in. After existing native BPC normalization, changes only bits 4 and 3:2; preserves output-depth bits 7:5. A retained mismatch falls back to native full modeset, never adds live pipe writes. WEXE6Display13Observed is a conditional readback record (schema, ddi, pipe, plan, live, match), not proof of visual quality; missing is unknown. i915 bdw_set_pipe_misc in the cited source explicitly includes Display13 BPC and spatial dither separately. Physical requalification, exact native replay and visual improvement remain pending.

## Consolidated E6 color research and qualification batch — 29 November 2026

Physical result: on the Display13 candidate B9734AD0-DF73-33B6-B63E-B6CAA5F2D91B, the owner reported no visible improvement. WEXE6SpatialPlan before/after and WEXE6Display13Observed plan/live were all 0x01800050; the spatial dither was already enabled. This is a valid negative result, not a visual fix.

### Source review
- [Innolux N156HGA-EA3 Acer approval specification v3.0](https://www.panelook.com/upload/202310/N156HGA-EA3_Rev.C1_Ver3.0_20181129_Acer_202310277296.pdf), pp. 5, 31–32: 262144 colors, 45% NTSC, CMN product 15F5, EDID 6-bpc RGB/eDP, gamma 2.2. No established internal FRC. Panel white point, primaries and transfer response vary physically; EDID is not instrument calibration.
- [Linux i915 pinned bdw_set_pipe_misc](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/display/intel_display.c): spatial dithering, distinct port BPC for Display13, and truncation bit for Display12+. [Register definitions](https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_display_regs.h.html) identify bit 8. The older [RKL register manual](https://www.x.org/docs/intel/RKL/intel-gfx-prm-osrc-rkl-vol02-commandreference-registers.pdf) describes double-buffered rounding and other dither encodings, but does not establish their support on this ADL-P silicon. No temporal-mode write.
- [i915 pinned color pipeline](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/f51cae6603c05b4b1fac65c773592e5bc8037251/drivers/gpu/drm/i915/display/intel_color.c): selects 10-bit Display13 gamma for nonlegacy LUTs, not blindly for every configuration. [DRM color management](https://docs.kernel.org/gpu/drm-kms.html) distinguishes degamma, CTM and gamma.
- [Apple ColorSync](https://support.apple.com/guide/colorsync-utility/change-a-devices-color-profile-csync005/mac), [Quartz Display Services](https://developer.apple.com/documentation/coregraphics/quartz-display-services): inspect actual profile and mode via supported APIs. Do not assign sRGB as a calibration for a narrow-gamut panel or fake a profile. Pixel format, compositor precision, transport and physical panel are distinct.

### Implementation and safety
E6 spatial policy now additionally requires validated EDID manufacturer/product and matching model descriptor. Unknown/invalid/replaced panels, different bpc, non-RGB, external outputs, other PCI and unqualified ABI retain the E5.1 path. This gate does not disable the existing baseline EDID depth clamp or native gamma fixes. FRC remains unknown. New optional A/B `-wex-e6-trunc` requires `-wex-e6-spatial`, confirmed reference panel, Display13 SDR and spatial6 plan. Only bit 8 of the native modeset plan is set; no new live register writes. Conditional readback includes bit 8 and forces the existing native full modeset on mismatch. Truncation is not an established visual improvement and can worsen bias; do not ship enabled by default. No temporal dithering, HDR precision forcing, fabricated EDID, global LUT/ICC changes or new donor offsets.

Existing kernel color path was reviewed: 35-to-131 pre-CSC LUT interpolation, qualified 1024-entry post-CSC gamma upload and endpoint conversion are already present. Do not replace or expand those writes without exact producer, ownership and upload evidence. New read-only tooling decodes conditional gamma upload receipts and Display13 plan/observations, EDID chromaticities and gamma; Swift reports active display mode and ICC SHA256 without exposing profile contents or serial. Python quantization model isolates idealized code-space bias/RMSE, not physical GPU/optical metrics. Existing Metal diagnostic remains independent; no claim about WindowServer surfaces.

### One consolidated qualification
1. Preserve tested E5.1 EFI and exact E6 previous UUID; validate new artifact hash/UUID, boot with no E6 flags first, then spatial flag only, then optional truncation arm only after baseline comparison. Reboot between arms; remove both flags and restore original EFI for rollback. Do not enable truncation if visual/control regressions or unsupported panel.
2. Same Sequoia or Tahoe version, donor payload, profile hash, native resolution, fixed brightness/refresh, display viewing angle and camera exposure. Capture generated 16-bit sRGB ramp at 1:1, dark RGB ramps, identical Finder/Dock/menu transparency, screenshot on a separate display, fixed exposure panel photo. Profile hashes must match between arms. No forced ICC change, no fake 8-bpc/HDR. A mismatch or missing receipt is unknown, not success.
3. Use `python3 tools/e6_display_probe.py quantization` for simulation; inspect selected ioreg plist snapshots and `swift tools/e6_color_profile.swift` for read-only comparison. Include gamma receipts `N97FBPreGammaPipe0UploadLast` and `N97FBGammaUploadPipe0DataLast` if present. Capture actual panel photo and screenshots separately; no raw private registry upload.
4. Existing Metal workload and framebuffer checks, resolution/brightness changes, external display, ordinary usage, no panic or flicker. Compare E5.1 and upstream on identical safe configuration. No merge/tag until E5.1 gate and E6 physical evidence, exact donor replays where available, warnings triaged and rollback checked.
5. Final status must distinguish code implemented, host tests, compiled binaries, register evidence, and visible improvement. E6.4–8 not complete: actual upstream/compositor precision and gamma behavior need evidence before kernel changes. Native replay inputs and physical tests cannot be substituted by CI. Publish only after acceptance; no claim of native 8-bpc conversion.


## Consolidated qualification, offscreen precision and warning review

**Evidence boundary:** owner observed no visual improvement with 0x01800050 plan/live. The new code is a single experimental candidate, not an optical or end-user quality qualification. The final release gate is unchanged.

| E6 module | Current work | Remaining acceptance |
|---|---|---|
| E6.1 | Map donor path: mode timing and cached EDID -> Display13 RGB plan and native modeset; plane controls -> color/CSC -> pre/post LUT -> PIPE_MISC -> DDI. Compare i915 implementation and actual recorded register producer. | Confirm exact native binaries and physical path. |
| E6.2 | Reference-panel EDID guard, existing negotiated 6-bpc transport, preserved plane format. Decode RGB8, RGB10A2 and RGB16F family from existing trace. | 6/8/10-bpc panels, external displays and actual mode changes. |
| E6.3 | Linux source specifies spatial mode and TGL+ truncation; encodings ST1/ST2/TEMP exist but are not qualified on ADL-P. Explicit truncation opt-in only. | A/B on physical display; temporal/hybrid remain disabled. |
| E6.4–5 | Offscreen Metal render benchmark measures four ramps including dark tones and RGB. Decode actual packed output and compute unique codes, error, bias, reversals. | Compare matched GPU runs, screenshots and panel photos; locate loss before fixing. |
| E6.6–7 | Benchmark RGB8, RGB10A2 and RGBA16Float with hardware alpha blending, no WindowServer or IOSurface format forcing. | Prove available render target formats and distinguish application surfaces from actual composition; Liquid Glass remains a separate manual visual check. |
| E6.8 | Existing pre-CSC 35->131 interpolation and 1024-entry post-CSC upload retained. Bounds/null checks before donor qualification; prevent null access owner matching. Decode conditional LUT receipts and gamma mode. | Actual upload receipts, ICC/ColorSync/Night Shift and optical response. No global gamma override. |
| E6.9 | Existing reference-panel allowlist and fallback kept; unknown FRC. | Other panels and external screens; no claim of 8-bpc native panel. |
| E6.10 | Single collector, matching OS/profile/mode/GPU comparison, expanded CI, warning review, rollback instructions. | CI, native replays, Sequoia and Tahoe physical validation, release approval. |

Sources: [i915 PIPE_MISC](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/display/intel_display.c), [register bit definitions](https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_display_regs.h.html), [plane format mask including bit 23](https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/skl_universal_plane_regs.h.html), [i915 Display13 gamma selection](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/f51cae6603c05b4b1fac65c773592e5bc8037251/drivers/gpu/drm/i915/display/intel_color.c), [Apple Metal pixel formats](https://developer.apple.com/documentation/metal/mtlpixelformat). The trace parser binds its word positions to the existing production producer in a host test. No extra indexed LUT reads or register programming.

### CI #190 analyzer audit
Baseline commit 7e8ab96036e878e2c3cc13bb6aa8c2e6aa3e8fbd, job logs: https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46253019489. Twenty findings, not twenty proven crashes. Lines below refer to that baseline; no diagnostic suppression.

| Baseline findings | Disposition |
|---|---|
| kern_xe.cpp 8584, 11539, 11577, 13075, 13136, 13172, 13221, 13228 (8) | Explicit missing symbol/image guards in ABI checks. Valid donor bytes/offset checks unchanged. Re-run analyzer; reduction not yet measured. |
| kern_xe.cpp 19134, 20573 (2) | Explicit null config/port guards before dereference. Re-run analyzer. |
| kern_display13_fb_memory.hpp 59 (1) | Generic field() precondition requires qualified object. Do not silently return zero from every field access. Investigate callers/native replay. |
| kern_xe.cpp 5291, 5838, 7357, 7806, 8136 (5) | Lambda captures of static power/IRQ owner state; investigate lifetime and analyzer paths. Not dismissed as false positives. |
| kern_xe.cpp 8063 (1) | Native port retention contract; check exact SST owner and replay. |
| kern_xe.cpp 18060 (1) | Bootstrap AUX ownership/ref array; verify admission and native replay. |
| kern_xe.cpp 20089, 20134 (2) | Clock order target qualification; review caller/target ownership with original donor. Deferred rather than change E7 sequencing. |

Build logs also showed signedness, narrowing, shadowing, missing-field initialization and dependency/deployment-target warnings (including 333 warnings in a compilation of kern_xe.cpp). These are not all reviewed individually or resolved; avoid broad casts or warning suppression. Preserve scheduler, power and HDMI behavior.

### Single physical collector (once the candidate is approved)
From a checkout of the exact approved candidate:
`python3 tools/e6_qualification.py collect --expected-uuid UUID --arm e6-off --out ~/Desktop/e6-off`
Repeat using the matching arm/UUID for e51, upstream, e6-spatial and optional e6-trunc, rebooting between arms. The collector validates loaded UUID and exact E6 flags, gathers selected redacted I/O Registry evidence, ICC hash, display mode, OS build, offscreen Metal metrics and a 16-bit ramp. It requires macOS developer tools, refuses overwrites, does not edit EFI or ICC, and reports missing data. Optional existing -wex-display13-trace enables bounded scanout samples; leave the same trace setting in comparable arms. Use
`python3 tools/e6_qualification.py compare ~/Desktop/e6-off/report.json ~/Desktop/e6-trunc/report.json`.
Same OS build, display identities/modes/ICC and benchmark GPU required. Also hold brightness, viewing angle, donor and other boot configuration constant; manually compare photos and screenshots. Do not interpret the offscreen benchmark as a display measurement. Repeat the existing e51 scheduler/Metal qualification and verify no regression. No merge/tag or publication until all applicable gates are reviewed. If an experiment worsens quality, remove both E6 flags and restore known-good EFI.


## Final integrated review — 2026-11-29

### Cross-platform design evidence
- Intel's [Alder Lake-P introduction](https://lists.freedesktop.org/archives/intel-gfx/2021-March/262168.html) identifies Xe_LPD Display13 independently of render/media IP generation. Do not infer display capabilities from Iris Xe/UHD marketing or force link depth. [i915 pinned modeset](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/display/intel_display.c) and [register definitions](https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_display_regs.h.html) support distinct port BPC, spatial dither, and TGL+ truncation. Linux [KMS color management](https://docs.kernel.org/gpu/drm-kms.html) separates degamma, CTM, gamma and atomic state. These are architecture references, not drop-in code or proof of the donor ABI.
- Microsoft's [Advanced Color](https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range) uses FP16 DWM composition when active; [display calibration](https://learn.microsoft.com/en-us/windows/win32/wcs/display-calibration-mhc) separates color transforms and calibration. This does not establish the macOS compositor's internal format or Intel proprietary Windows driver behavior.
- Apple's [ColorSync](https://developer.apple.com/documentation/colorsync) and [CAMetalLayer colorspace](https://developer.apple.com/documentation/quartzcore/cametallayer/colorspace) distinguish pixel storage and color interpretation. [EDR tone mapping](https://developer.apple.com/documentation/metal/performing-your-own-tone-mapping) is an explicit application path, not permission to force HDR. Preserve ICC/Night Shift and avoid global gamma, saturation, contrast and compositor overrides. Lilu [upstream documentation](https://github.com/acidanthera/Lilu) describes a patching framework; exact donor identity and symbol/byte qualification remain necessary.

### Accepted physical reference, not final qualification
Acer Aspire A515-57, 46A3, Tahoe 26.7.3 build 25G342: loaded RELEASE UUID F4C834A5-CF98-3EF3-92F1-0CAC929BAF58 matches frozen f1a6c9c. Both experimental flags enabled; DDI 0 pipe 0 spatial and rounding observations reported plan/live 0x01800150 and match 1. macOS reports ARGB2101010 and Metal 2, not physical 10-bpc or Metal 3. Owner reports excellent perceived quality. CI #201 on c5061d1 passed 247 executed CPU tests, DEBUG/RELEASE and host-only diagnostics; native donor-dependent skips and real GPU tests remain separate. Analyzer reported 9 findings; kern_xe.cpp compilation reported 337 warnings. Do not confuse fewer analyzer findings with proof of fewer defects. Preserve frozen reference and both flags opt-in.

### Integrated batch changes and acceptance
Validate both native plan and live word before admitting retained E6 spatial mode; invalid or non-RGB plan must not be accepted based on live bits alone. This does not add MMIO writes or change the proven normal plan. Reject nonfinite, duplicate, missing or invalid offscreen benchmark rows and mismatched trace configuration. These are policy and evidence integrity changes, not optical improvement claims. Review analyzer findings in their precise owner/lifetime context; no blanket suppressions or speculative lock changes.

Shutdown logo discoloration remains open: prior upstream report [#189](https://github.com/b00t0x/WhateverXe/issues/189) and [experimental fork](https://github.com/vikenzo196/WhateverXe/commit/94fc201) are comparative evidence, not proof of the Acer symptom. Test boot/restart/shutdown with identical settings on frozen E6 and candidate; record whether logo colors differ, whether shutdown completes and whether image returns normally. Compare flag-off and flag-on where safe. Do not blank the plane or change tiling, gamma or surface format without qualified ownership, transition timing and evidence. No physical workaround is claimed.

### Physical release gate
Run the collector with exact candidate UUID; match OS/payload, ICC, resolution, refresh, brightness, trace flag and viewing conditions. Compare grayscale/dark/RGB ramps, shadow detail, neutral grays, fixed-exposure photos, screenshots on another display, Liquid Glass, Dock, Finder, Night Shift on/off and restoration, mode changes, brightness and external image. Record subjective comfort separately from measured results (no forced saturation, blue-light or flicker claims). Repeat sustained mixed Metal/scheduler workload with checkpoint and no panics, verify reboot and rollback to frozen reference. Sequoia and other hardware remain unqualified until separately tested. FRC/temporal/hybrid research is not an enabled feature. No merge or release until applicable gates are satisfied; E7/E8 remain separate.
