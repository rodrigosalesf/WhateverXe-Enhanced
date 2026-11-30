# E6 — Advanced Display Quality (planned)
Maintainer direction, 29 Nov 2026: prioritize perceived image quality, especially 6-bpc eDP panels with visible banding in gradients, shadows and macOS transparency. E5.1 remains frozen for qualification. Maintainer direction, 30 Nov 2026: remove the former E7 HDMI audio/suspend/resume/external-recovery roadmap from active scope; Metal 3/media is now [E7](E7-ROADMAP.md). Preserve existing HDMI picture and historical evidence; no audio development in this project.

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


## E6.10 final integration (single coordinated release gate)
| Workstream | Current scope and exit condition |
|---|---|
| E6.10.1 Scheduler | Exact same-identity rejection replay; late publication and sticky errors hardened. Actual rejection unresolved; prove native ownership and fix before physical stress. |
| E6.10.2 Recovery | Existing bounded domain poll and reset hook; native quiescence/replay ownership not proven for rejected events. Never issue speculative reset from CSB interrupt. |
| E6.10.3 Graphics Responsiveness & Fluidity | Single integrated 59.94 Hz frame pacing, UI rendering latency and qualification package; [research and gates](E6-RESPONSIVENESS.md). Audit relevant power/memory bottlenecks only; no speculative policy. |
| E6.10.4 Safety | CI213 analyzer zero; 338 warnings, 170 direct sites classified; fix scoped warnings, review remainder and new CI. |
| E6.10.5 Shutdown | Red logo persists; cause and safe reverse handoff unproven. |
| E6.10.6 Graphics | Preserve CI211 matched receipts and offscreen benchmarks; rerun exact candidate and manual optical/ICC/mode checks. |
| E6.10.7 Stability | Gate 3/15/30/60 min, video, everyday use, no panic/reset and rollback; previous CI211 failed at cycle5. |
| E6.10.8 Release | Draft PR32; no merge, tag or stable publication until physical acceptance. |

EFI and audio frozen; HDMI audio/sleep/external-recovery work is removed from the active roadmap; E7 Metal 3/media follows E6. This table is a single plan, not completion certification.

## Integrated E6 batch (30 Nov 2026)
All E6.1–E6.10.8 are one coordinated batch, not separate releases. CI241 is the matched short physical reference; CI239 is rollback. See [integrated review](E6-INTEGRATED-REVIEW.md) for research, changes and outstanding exit gates. Prioritize scheduler safety before sustained GPU qualification. No merge or tag before the physical gate.

## One integrated visual and performance follow-up
Maintainer direction: the eight workstreams (temporal/hybrid dithering, color precision, gradients, gamma/color management, texture cache, buffer reuse, frame pacing, RPS V3) are one batch inside E6, not eight releases. See [research and decisions](E6-VISUAL-PERFORMANCE.md). CI243 is source baseline, CI241 physical reference, CI239 rollback. No new physical stress until CSB12 semantic failure resolved.

## Integrated experimental candidate after CI254
Maintainer requested a single experimental batch. Three isolated opt-in active policies added on the existing reference hardware gate: ST1 with the existing spatial+truncation baseline, explicit round-up with spatial (no truncation), bounded RPS V3 with existing response flag. Retained mode must match the exact selected trial before success; no direct live register write. See [experimental test guide](E6-EXPERIMENTAL-TEST.md). These are candidates, not completed physical quality or stability gates. CSB12 remains a blocker for sustained load; do not admit an unknown event or guess allocator ownership. E6 remains open; no release/merge.

## CI258 physical reference and integrated follow-up
Group1 ST1+truncation+V3: matched native readback and nine of twelve subjective improvements, no reported flicker/artifacts; round arm rejected by owner. Keep Group1 reference and CI241 rollback. Next candidate adds separate ST2 trial and i915-inspired RCS CSB posting-read experiment, both off by default. See E6-EXPERIMENTAL-TEST.md. Neither readback nor the posting workaround closes the semantic CSB12 failure, native allocator, recovery, shutdown or physical stability gates. No sustained workload, merge or release before qualification.

## E6.10 integrated follow-up after CI260
GitHub CI260 passed; GitLab independent pipeline 3133870884 selected ten host tests, seven passed and three failed (e6_display_quality, tgl_csb, tgl_csb_integration). Initial Debian dependency list omitted libclang-rt-14-dev; corrected on the separate GitLab qa/linux-validation branch and added sanitizer smoke test, full failure logs and xelp_queue_memory coverage. Cause remains a hypothesis until rerun. Keep GitHub canonical, never push GitLab QA changes to E6. New kernel changes: requalify the existing opt-in RCS CSB posting-read at the native submit boundary (same owner, streamer, reset generation, BAR, nonfailed state; read existing render ACK, skip on missing/all-ones). No new queue admission, resets, MMIO writes or forcewake. Queue-memory probe validates inputs and commits decoded addresses transactionally, not a new allocator/cache or memory-speed claim. Group1 unchanged by default, ST2 independent. CI and physical gates still open. No release/merge or sustained stress until actual CSB semantic rejection resolved.

## E6.10 functional precision / ownership follow-up after CI273
CI272/273 and engineering quality #5/#6 passed; GitLab #6 approved the prior commit. Native retained RGB modes now require bit23 (native pipe precision) and rounding bit8 to agree with the requested plan, in addition to the existing 6-bpc dither check. All ST1/ST2/round arms require precision agreement; no new field is written and mismatch takes the existing full native modeset. A standalone extracted-helper regression reproduced the old false match (exit 134) and passed after the fix. Repository exhaustive and explicit negative tests are added, CI pending. Source: Linux i915 intel_display_regs.h PIPE_MISC_HDR_MODE_PRECISION, PIXEL_ROUNDING_TRUNC and ADLP+ BPC semantics (https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_display_regs.h.html); Intel TGL PRM vol12 p117–118 (https://cdrdv2-public.intel.com/705833/intel-gfx-prm-osrc-tgl-vol-12-display-engine.pdf) locates the color pipeline before dithering, not proof of ADLP register write qualification. Keep native precision and ColorSync, no forced HDR/8-bpc or LUT changes. New TSan workload uses the real CSB History try-gate with four concurrent writers and snapshot reader; verify receipt order, payload and accounting, not native scheduler synchronization. Google Benchmark now includes the real recent-CSB history, RPS V3 policy, and qualified queue-surface decoder. No changes to native scheduler admission, allocator or shutdown/reset without ownership proof. Physical ST2 and posting-read trials remain opt-in and independent; no stress, merge or stable release until semantic CSB gate is resolved. Next short visual test follows E6-EXPERIMENTAL-TEST.md, compare CI258 Group1 and ST2 one factor at a time, stop on flicker/black screen/hang. No significant optical or GPU speed gain established by this commit alone.
