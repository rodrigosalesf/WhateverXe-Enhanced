# E6 — Advanced Display Quality (planned)
Maintainer direction, 29 Nov 2026: prioritize perceived image quality, especially 6-bpc eDP panels with visible banding in gradients, shadows and macOS transparency. E5.1 remains frozen for qualification. E7 retains HDMI audio, external-display recovery and suspend/resume; previous Metal 3/media objectives are preserved in [E8 roadmap](E8-ROADMAP.md) (provisional E8 numbering).

## Target and principles
Initial reference: Acer Aspire A515-57, Alder Lake-H 8086:46a3, owner-reported 6-bpc panel; actual panel model, EDID/DPCD, stream depth, FRC support, selected pipe and live dither state must be established. Compare Sequoia and Tahoe independently, with pinned Graphics/Lilu payload and known-good EFI. Preserve actual Metal 2, brightness, mode setting, boot and video functionality. No fabricated EDID, forced unsupported link depth, speculative MMIO, broad hooks or unconditional gamma changes.

| Module | Scope and exit evidence |
|---|---|
| E6.1 — Display Color Pipeline Research | Capture EDID/DPCD, firmware/native plans, current scanout, PIPE_MISC and transport MSA through existing qualified read-only paths; compare Windows/Linux/macOS where practical. Separate source/compositor artifacts from panel quantization using screenshots and fixed-exposure panel photographs. Establish exact donor ABI, pipe ownership and reproducible baseline before changes. |
| E6.2 — Adaptive Color Depth | Validate EDID depth and transport bandwidth, review TGLPanelDepth::maximum/clamp, timing copy, boot retention and RGB stream depth; preserve high internal composition precision where supported and select a real sink-supported output. Treat unknown EDID as unknown. Verify 6/8/10-bpc cases and avoid unsupported 8-bpc forcing. |
| E6.3 — Hardware Spatial Dithering | Review prepareDisplay12RGBMode and donor modeset, exact Intel PRM and i915 policy; prove whether dither enable and target are correct. Prefer qualified hardware spatial dithering at final quantization for 6-bpc output, opt-in until physically verified. Test full and retained modes, readback, unrelated bit preservation, rollback and visual improvement. |
| E6.4 — Advanced Gradient Rendering | Controlled grayscale/RGB gradients, dark ramps and alpha blending; trace early precision loss through compositor/IOSurface/color conversion where evidence allows. No unnecessary shader interception or claims that all application gradients can be fixed in a kernel extension. |
| E6.5 — Color Banding Reduction | Compare baseline and candidate on matched test patterns, fixed exposure and display brightness; measure visible contouring and spatial noise. Investigate temporal/FRC only if native documented support exists; reject flicker, unstable patterns and excessive noise. |
| E6.6 — Color Pipeline Precision | Distinguish surface format, blending precision, LUT precision, link bpc and physical panel bpc. Audit conversions, limited/full range, clipping and double quantization; preserve genuine high-precision internal data when possible, quantize at output only where proven. |
| E6.7 — Transparency Quality | Validate Finder, Dock, menus, shadows, blur and Tahoe Liquid Glass against the same backgrounds. Distinguish compositor artifacts from display output. Preserve performance and Metal 2; no global WindowServer patch without verified necessity and support. |
| E6.8 — Gamma & Color Management | Compare correct ICC profile, RGB range, gamma/LUT, gray neutrality and near-black behavior. Preserve native color management, user calibration and Night Shift compatibility; avoid global LUT overrides and false HDR claims. Instrumented color measurements if equipment available. |
| E6.9 — Panel-Specific Optimization | Identify actual panel and capabilities, implement bounded policy for proven devices rather than broad assumptions; 6-bpc, 6-bpc+FRC and native 8-bpc comparison. Test brightness/resolution/refresh changes, internal and external separation; unknown panels fall back to native behavior. |
| E6.10 — Advanced Display Quality Final Integration | Group functional changes, review C++/Python/Swift/kernel and Lilu ABI, run host tests/ASan/UBSan/CI DEBUG+RELEASE, visual A/B and rollback on real hardware. Report baseline/candidate measurements, limits and supported configurations; publish only after physical gate. |

## Execution batches
1. Evidence and color-depth contract: E6.1–E6.2.
2. Dither, gradients and banding: E6.3–E6.5.
3. Precision, transparency and color management: E6.6–E6.8.
4. Panel compatibility and integrated qualification: E6.9–E6.10.

## Quality gates
- Start with read-only evidence; inspect exact donor before implementing. Existing TGLPanelDepthLast and TGLRetainedDepthLast are conditional records, not proof of current state; capture only qualified paths.
- Use visual A/B with same content, ICC, brightness, refresh, resolution, camera settings and OS/payload. Digital screenshots may not capture output-stage dithering. Require improvement on physical display, without objectionable flicker/noise, color casts, clipping or visible boot/modeset regression.
- Keep unsupported options disabled; preserve unrelated register fields and native synchronization; no forcing physical 8-bit capability. Validate ordinary use, input, Metal, framebuffer, brightness, resolution and rollback.
- Document remaining physical limitations (6-bpc cannot become native 8-bpc through software) and any unresolved hypotheses. All modules are research/development objectives, not implemented features. Begin only after E5.1 qualification.

## Updated consolidated target after physical testing
See [E6 development and research](E6-DEVELOPMENT.md). Reference panel CMN15F5 / Innolux N156HGA-EA3. Spatial dither was already active and owner saw no improvement. Prioritize measured color-pipeline precision, gamma receipts and ICC-matched A/B; model-gated optional rounding comparison only. Keep temporal modes and global gamma overrides unimplemented until proven. All ten modules remain a single release gate, not separately published RCs.

The consolidated qualification implementation and full module-by-module evidence/acceptance matrix are in [E6-DEVELOPMENT.md](E6-DEVELOPMENT.md). CI host-only success cannot close the physical gate.
