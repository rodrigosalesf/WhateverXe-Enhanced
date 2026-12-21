# E6 integrated batch — 30 Nov 2026
Maintainer directive: all E6.1–E6.10.8 constitute one batch. Former HDMI audio, suspend/resume and external recovery roadmap retired; E8 becomes E7 Metal 3/media. Existing HDMI picture, source code and historical records retained. No new release until physical gates.

## Research and design review
Scite searches covered display dithering, quantization/banding, GPU scheduling, shared memory and DVFS; targeted citation/metadata retrieval for three papers. Relevant findings:
- [Bit-depth extension, LCD driver limitations](https://doi.org/10.1889/1.1867100) and [spatiotemporal dithering](https://doi.org/10.1109/icsai.2014.7009412): perceptual depth extension is a research direction, not evidence of a supported ADL-P temporal register mode. Scite tallies for first work: 9 mentioning, 0 classified supporting/contrasting; second: no classified citations. Not independent proof of hardware behavior.
- [Image De-Quantization Using Plate Bending Model](https://doi.org/10.3390/a11080110): false contours follow quantization and perceptual thresholds; software reconstruction is not a kernel scanout fix. Keep gradient/alpha offscreen tests distinct from physical photographs.
- [Integrated CPU-GPU memory management](https://doi.org/10.1145/3156685.3092256), [XeroZerox](https://doi.org/10.1109/ACCESS.2024.3406893): shared physical RAM alone does not prove safe zero-copy, reuse or cache coherence. Require native allocation/fence ownership. No new pool.
- [Deadline-Based Scheduling for GPU with Preemption Support](https://doi.org/10.1109/RTSS.2018.00021): dependency-aware scheduling matters, not proof of Apple donor ABI. [Scenario-aware power management](https://doi.org/10.1109/ACCESS.2020.2986214): workload-dependent policy; no forced RPS/RC6 change.
- Exa: Intel-authored [ADL-P introduction](https://lists.freedesktop.org/archives/intel-gfx/2021-March/262168.html) separates Display13 from render/media version12. Firecrawl cross-check [Display13 gamma patch](https://lists.ubuntu.com/archives/kernel-team/2022-April/129628.html): legacy/no LUT selects 8-bit gamma; nonlegacy D13 10-bit, not unconditional gamma override. i915 [PIPE_MISC](https://code.googlesource.com/linux/torvalds/linux/+/7bcf809b1e7889ab7e75fe1fcf8f1a98332f36d2/drivers/gpu/drm/i915/display/intel_display.c) spatial mode and separate BPC; no proof of temporal/FRC.
- EDID 1.4 ASCII descriptor termination: 0x0a followed by 0x20 padding (VESA E-EDID A2 section 3.10.3.4). Exact reference model is 11 chars. Restrict opt-in policy to exact descriptor, preserve physical fixture; do not broaden depth support.

## Implemented in this batch
Kernel referencePanel rejects malformed model terminator/padding instead of accepting prefix. Python decoder uses same exact model and base length for reference admission; generic EDID observation remains unchanged. Local extracted C++ functions with physical fixture: old code fails suffix-mutation assertion; fixed code passes all 65,536 suffix combinations under clang ASan/UBSan. Repository regression added, pending CI. Qualification now records and rejects mismatched RPS opt-in in matched color/benchmark comparisons. Added CI241 modular memory regression. No new MMIO, LUT, CSB/recovery, allocator, power policy or EFI changes. Review by Agent Skills TDD/code review and Superpowers systematic debugging. GitHub source integration; full CI pending, no physical claim.

## CI241 reference
RELEASE UUID DAE3D296-6ED5-316A-BF26-241E71CA517C, Tahoe 25G342, 46A3. 59 s paired capture, owner reports 10/10 subjective improvements vs CI239. Parsed actual CSB 6 x 10 little-endian uint64: active 64547/2842/9019/4784 -> 74938/2906/9747/4784, total 81192 -> 92375 (+11183); active errors/retries/fallback zero, per-active-engine reset count unchanged at 1. RecoveryCount zero; inactive engine4 NotInitialized, engine5 None. GART used 316144640 -> 333347840; reusable 1567412224 -> 1571504128; inUseSysMemory raw 18446744072458284032 -> 18446744072471395328, exact modular differences -1251267584 and -1238156288. AGP bytes final high bit set. No swap/compression. No leak or allocator root cause established. No raw kernel addresses or private logs stored.

## Remaining gates (one batch)
| Module | Remaining |
|---|---|
| E6.1–2 | Native compositor/scanout evidence, 6/8/10-bpc external and internal mode tests; no forced depth |
| E6.3–5 | matched optical ramps, dark banding, flicker/noise; temporal/hybrid only on proven support |
| E6.6–9 | alpha and LUT/ICC evidence, Night Shift, actual panel FRC and unknown-panel fallback; preserve 30-bit and Metal 2 |
| E6.10.1 | CI211 raw 0x0004000000040000 same-submission no-newQueue detail4, prior 0x0004000500040001; matched HWSP/MMIO, semantic rejection remains unresolved. No silent drop/retirement or guessed admission |
| E6.10.2 | native quiescence, ownership and recovery/replay ABI still unproven |
| E6.10.3 | native allocator/counter writer, buffer/texture/IOSurface lifetime, RC6/RPS measurement, matched frame timing; no speculative zero-copy/CCS |
| E6.10.4 | CI warning-by-warning ABI/range audit, full host/CI validation |
| E6.10.5 | red logo reverse handoff cause/ownership unproven; no speculative plane write |
| E6.10.6 | matched offscreen and physical image/video/mode/ICC tests on Tahoe and Sequoia |
| E6.10.7 | 3/15/30/60 minute tests only after CSB incident correction; rollback |
| E6.10.8 | final review, artifact hashes/UUID, documentation and publication only after physical acceptance |

No claim of completed E6. Full native qualification unavailable from host-only checks. Preserve CI241 and CI239. No new release or merge.
