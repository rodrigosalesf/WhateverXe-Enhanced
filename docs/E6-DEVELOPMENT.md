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
