# E6 — integrated Advanced Visual & Performance Engine
30 Nov 2026. CI243 source; CI241 short physical reference (10/10 subjective improvement vs CI239), CI239 rollback. Eight workstreams one batch. No E7 work or separate RCs. Preserve Metal2, XR30, current spatial/truncation flags, EFI and native caps.

## Hardware evidence
- Acer 46a3 ADL-H Xe-LP 48 EUs; Display13 distinct from render/media Gen12 (Intel [ADL-P introduction](https://lists.freedesktop.org/archives/intel-gfx/2021-March/262168.html)).
- [Innolux N156HGA-EA3 rev C1 Acer approval specification v3.0](https://www.panelook.com/upload/202310/N156HGA-EA3_Rev.C1_Ver3.0_20181129_Acer_202310277296.pdf), p5: 1920x1080, 262144 colors, RGB vertical stripe, 220 cd/m2, 45% NTSC, optimum viewing direction 6 o'clock. PSR/MBO/G-Sync/NVSR explicitly not supported; no enabling them. FRC not established by this sheet. Physical viewing angle, brightness, ICC, and camera exposure must match. EDID nominal gamma 2.2 is not optical calibration.
- Existing E6-RESPONSIVENESS records original Linux i915 timing summary 152840 kHz, 2250x1132 (60.00785 Hz), XRandR 59.96; owner Windows 59.94. Raw Linux capture was not recovered this round. Keep native rational timing; no fixed rate override.
- [Intel-authored Display13 dithering patch](https://lists.freedesktop.org/archives/intel-gfx/2021-January/259639.html): 6bpc uses legacy block, post-CC1 dithering for 12bpc, not a reason to enable CC1 on this panel. [i915 PIPE_MISC](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/display/intel_display.c) selects spatial mode. Temporal/hybrid encodings alone do not prove ADL-P support or panel benefit. Keep spatial fallback and trunc opt-in.

## Apple primary material
- [MTLPixelFormat](https://developer.apple.com/documentation/metal/mtlpixelformat), [CAMetalLayer pixelFormat](https://developer.apple.com/documentation/QuartzCore/CAMetalLayer/pixelFormat): storage representation vs display color space; RGB10A2 or FP16 surfaces do not prove WindowServer composition precision or physical depth. No global formats forced.
- [Intel/AMD resource storage modes](https://developer.apple.com/documentation/metal/choosing-a-resource-storage-mode-for-intel-and-amd-gpus), [resource synchronization](https://developer.apple.com/documentation/metal/resource-synchronization), [managed resource synchronization](https://developer.apple.com/documentation/metal/synchronizing-a-managed-resource-in-macos): shared, managed and private resources have different access/coherence contracts. No safe native reuse or zero-copy established by shared RAM alone.
- [CAMetalLayer](https://developer.apple.com/documentation/QuartzCore/CAMetalLayer): drawable pool and presentedTime; retain distinction from command completion and app launch. No global swap-chain change.

## Scite targeted review
Six search queries and three targeted DOI follow-ups:
- FRC [LCD image improvement](https://doi.org/10.1109/isce.2008.4559534), [FRC quality](https://doi.org/10.1002/sdtp.17605) and [FRC quality](https://doi.org/10.1002/sdtp.17065): noise/stripes/flicker risk. No evidence these algorithms match Intel hardware. No direct panel temporal support.
- [Capturing Banding in Images](https://doi.org/10.1109/icassp39728.2021.9413884): objective contour assessment is a separate problem from pixel RMSE; Scite 11 mentioning, no classified supporting/contrasting. [Frequency-domain bit depth enhancement](https://doi.org/10.1587/nolta.14.449): 1 supporting and 1 mentioning citation; reconstruction research, not a display register mode.
- [Integrated CPU/GPU memory management](https://doi.org/10.1145/3156685.3092256), [XeroZerox](https://doi.org/10.1109/ACCESS.2024.3406893): lifetime/coherency gate. No native Apple ownership from these. Resource-reuse search returned mostly unrelated HPC/ML papers; do not treat as relevant evidence.
- [Mobile GPU DVFS](https://doi.org/10.17760/d20292369): frequency interacts with memory demand. No validated V3 policy. Frame pacing literature search mostly unrelated applications; use Apple receipt and Intel IRQ references instead.
- Full text not available for all retrieved papers; abstract/metadata/citation evidence only where excerpts absent. Citation tally is not verification of native driver behavior. Exa cross-check Intel patch; Firecrawl Apple page query did not establish native zero-copy. Agent Skills/Superpowers used for test and review.

## Uploaded E7 suggestions — disposition
Three supplied analyses provide useful hypotheses, not implementation authority. Adopt control-map (kext vs Graphics vs closed Apple), matched tests >=5 repeats after scheduler qualification, p50/p95/p99, actual CPU/GPU synchronization and fence lifetime, and explicit go/no-go decisions. Preserve existing source ownership. Reject forced SIMD width/threadgroup/GRF settings, blind PIPE_CONTROL removal, CCS percentages, PSR/RC6 forcing, assumed WindowServer blur algorithms, spoofed Metal families, fixed thermal thresholds, and blanket IOSurface changes without evidence. UHD630 is not Xe-LP. Prior E7 proposals remain outside this E6 batch. No 24–72h stress until CSB semantic failure fixed.

## Executed experiments and implementation
- New offline e6_visual_model: adjacent 6-bit codes and equal-weight sample average using ideal gamma 2.2. At 10-bit source, 1/4/16 samples give 64/253/1009 mean code levels and normalized linear-light RMSE .00546467/.00136754/.00034460. Dark RMSE .00046199/.00011627/.00004130. Max sample luminance span .0345884 for multiple samples. These are mathematical averages, NOT actual FRC, actual number of display colors, perceptual thresholds or proof of quality gain. Spatial and temporal integration are not equivalent perceptually. 3 local tests pass, all 8/10/16-bit input codes for 1/4/16 samples (200448 combinations), monotonic means, exact endpoints and nearest mean bounds. Test registered with repository suite.
- Reviewed exact pre-CSC 35->131 interpolation; compared candidate explicit weighted arithmetic vs original in standalone C++ under ASan/UBSan and optimized build: 20000 seeded curves plus 25 alternating boundary cases matched. Optimized host timings for 80000 curves: original 5.929/6.446/5.960ms vs candidate 6.482/6.325/5.731ms; mixed, no robust improvement. REJECT candidate. Keep original knot precision, callback ordering and extended endpoints. No gamma override.
- Add frame-pacing P99 paired delta and UI timing deltas only when every submitted command has relevant timing receipts in both arms; partial data explicitly null. Regression added; full CI pending. No change to WindowServer, scheduler, cache, allocation, power, MMIO or GPU execution. No new kext runtime behavior in this commit.

## Decisions and next evidence
| Workstream | Decision / next required evidence |
|---|---|
| Temporal/hybrid | Defer programming; prove actual ADL-P mode and optical flicker/noise with fixed exposure. Existing spatial is active. |
| Color precision | Preserve XR30 and native gamma, use matched Metal RGB8/RGB10A2/FP16 offscreen + scanout receipt; no forced FP16. |
| Gradients | Model added; matched screenshots and fixed-angle photographs of dark ramps, RGB, alpha before further driver changes. |
| Gamma | Keep pre-CSC exact 35->131, post-CSC 1024 and ColorSync; require actual receipts, ICC hashes, Night Shift restoration. |
| Texture cache | CI241 anomalous raw counters already recorded; producer and lifetime unresolved. Do not infer leak/cache hit rate from modular arithmetic. |
| Buffer reuse | Require owner/fence/coherency and native allocator entry points; no speculative pool/CCS/zero-copy. |
| Frame pacing | Compare matched presentation distributions, separate GPU/CPU/callback timing; no claim of whole desktop measurement. |
| RPS V3 | Keep V2; prove a specific response gap and thermal/power tradeoff. No new register, governor or RC6 override. |

Single integrated batch remains OPEN. Same-identity CSB12 semantic failure unresolved; no sustained stress, merge, or release. Physical gains must be established on hardware; this commit is measurement/research only.
