# Inventário upstream WhateverXe — 2026-12-08

Triagem de metadados paginados, não auditoria integral de cada diff, comentário ou anexo. Histórico de commits da branch padrão (não todos os forks/branches). Links diretos permitem investigação posterior. PRs são excluídos da seção Issues para não duplicar contagem.

Issues: 293; PRs: 17; releases: 15; commits: 523.

## Issues

| Issue | Estado | Comentários | Título |
|---|---|---:|---|
| [#311](https://github.com/b00t0x/WhateverXe/issues/311) | open | 6 | Lenovo IdeaPad Slim 3i-14IAH8 Show 7MB Graphics and no Metal. Processor i5-12450H GPU : 0x46A3 Rev : 0x0C |
| [#310](https://github.com/b00t0x/WhateverXe/issues/310) | open | 0 | Raptor Lake-HX (A788) 内蔵 eDP: Razer Blade 18 (2024) で成功。 — VBT パネルタイプ 0xFF / PWM の FUSE ビット判定 / パネル電源サイクル |
| [#309](https://github.com/b00t0x/WhateverXe/issues/309) | open | 1 | [ADL-P 46A6] GPU reset leaves the L3 cache control table (LNCFCMOCS 0xB020-0xB09C) invalid: compute stalls 100-600 ms per context restore until reboot (fix tested) |
| [#308](https://github.com/b00t0x/WhateverXe/issues/308) | open | 0 | [Raptor Lake-P / 8086:A7AB] Lenovo Core 5 210H: Display13 bootstrap fails (board.panel = 0, bootDDI = 0xFFFFFFFF, WEXDisplay13BootReady = No) |
| [#307](https://github.com/b00t0x/WhateverXe/issues/307) | open | 0 | Kernel panic in AppleIntelPort::linkTraining when a DisplayPort display removed during sleep is re-trained on FullWake with laneCount == 0 |
| [#306](https://github.com/b00t0x/WhateverXe/issues/306) | open | 0 | Patch / Feature Request: Tiger Lake — Enable HBR3 (8.1 Gbps, rate 30) on Dekel PHY DP-Alt and Legacy TC Ports |
| [#305](https://github.com/b00t0x/WhateverXe/issues/305) | open | 0 | Feature Request & Hardware Report: Tiger Lake (0x9A40) Dual-Link Command-Mode MIPI DSI Support |
| [#304](https://github.com/b00t0x/WhateverXe/issues/304) | open | 0 | [Display13 8086:A7A0] Fix 120Hz scaled HiDPI flicker: AppleIntelScaler::isSupportedByScaler compares against 2x CDCLK instead of 1x CDCLK |
| [#303](https://github.com/b00t0x/WhateverXe/issues/303) | open | 0 | AirPlay receiver: internal display goes black with the backlight on during an active mirroring session (RPL-P 0xA7A8, 0.8.7 + Graphics 0.4.6) |
| [#302](https://github.com/b00t0x/WhateverXe/issues/302) | open | 0 | [TGL 9A49] 22→42 FPS transition in the same Unity process without a corresponding GT clock/power increase |
| [#301](https://github.com/b00t0x/WhateverXe/issues/301) | open | 0 | [TGL 9A49] Surface-state no-AUX fast path: guarded candidate and improved initial FPS observation |
| [#300](https://github.com/b00t0x/WhateverXe/issues/300) | open | 0 | Memoji/Animoji eyes-only or invisible on TGL-U 0x9A49; disableSubdivision is only a partial workaround |
| [#299](https://github.com/b00t0x/WhateverXe/issues/299) | open | 6 | [Display13 / TGL S0ix] Opt-in sleep power-well release + DC9 restore, 2-slice Planar DBUF wake fix, and deferred TGL CSB wake reset (patches included, related to #286) |
| [#298](https://github.com/b00t0x/WhateverXe/issues/298) | open | 3 | [TGL / Display13] Fix gatherKeyRingData(CCS0) SafeForceWake domain-4 refcount underflow after GPU reset (patch included) |
| [#297](https://github.com/b00t0x/WhateverXe/issues/297) | open | 3 | [Display13 / ADL-P / RPL-P] External display fixes: MBUS 2x2 slice-pair power, GPU-scaled HiDPI (fb+0x4340), pipe-scaler WM & 2-PPC CDCLK (patch included) |
| [#296](https://github.com/b00t0x/WhateverXe/issues/296) | open | 4 | [TGL-U 9A49/A0C8] HDMI codec 2 returns 0x818e7836 instead of 0x80862812 - Latitude 5520 |
| [#295](https://github.com/b00t0x/WhateverXe/issues/295) | open | 0 | [RPL-HX 0xA78B, Tahoe 26.7.3] Hardware VP9 decode on Gen12 (Safari and Chrome, up to 4K60): how it works and source |
| [#294](https://github.com/b00t0x/WhateverXe/issues/294) | open | 20 | [RPL-HX 0xA78B, Tahoe 26.7.3] GuC 70 firmware scheduling (SLPC + GuC RC6) as an option against the RCS hangs: results and how to try it |
| [#293](https://github.com/b00t0x/WhateverXe/issues/293) | open | 0 | [Alder Lake-P / i7-1260P] RCS Ring hang (WAIT_ON_SCANLINE) on WhateverXe 0.8.7 + Graphics 0.4.6 causes IOServiceTerminateThread deadlock in AppleIntelTGLGraphics and WindowServer watchdog panic |
| [#292](https://github.com/b00t0x/WhateverXe/issues/292) | open | 5 | UHD stuck below RP0 (1200 of 1450 MHz on RPL): PG_ENABLE (0xA210) is never programmed |
| [#291](https://github.com/b00t0x/WhateverXe/issues/291) | closed | 6 | Tiger Lake 0x9A49 Lenovo 82NC: internal eDP black, link training Phase 1 fails, -wex-tgl-edp-keep ends with reason 4 |
| [#290](https://github.com/b00t0x/WhateverXe/issues/290) | open | 1 | Internal eDP: fullscreen video triggers AppleGVA assert (SIGABRT) or scanout loss; external display unaffected |
| [#289](https://github.com/b00t0x/WhateverXe/issues/289) | open | 0 | [TGL-U 9A49] USB-C DP alt mode limited to 4K60: HBR3 training fails because the Type-C signal levels refuse rate 30 (patch included) |
| [#288](https://github.com/b00t0x/WhateverXe/issues/288) | open | 2 | [TGL 9A49] Metal ray tracing: Apple's software RT path is reached but fails in the Xe compiler (IGC compile status 8) |
| [#287](https://github.com/b00t0x/WhateverXe/issues/287) | open | 0 | 0.8.7 regression on TGL-U 0x9A49 (Dynabook G83/HS, Sharp SHP14B8 eDP): internal panel stays black after handoff, 0.8.6 works |
| [#286](https://github.com/b00t0x/WhateverXe/issues/286) | open | 5 | Raptor Lake-P A7A1: package stays in PC2 during Deep Idle, display power well requests remain set |
| [#285](https://github.com/b00t0x/WhateverXe/issues/285) | open | 0 | Tiger Lake 80 EU laptop (i5-1135G7) on Tahoe 26.7.3: rolling luminance band on internal eDP |
| [#284](https://github.com/b00t0x/WhateverXe/issues/284) | open | 1 | Tiger Lake laptop (Dynabook G83, Iris Xe 0x9A49): built-in HDMI output shows scrambled colors; USB-C output and Windows are correct |
| [#283](https://github.com/b00t0x/WhateverXe/issues/283) | open | 7 | USB-C DP-alt external video + HDMI audio working on RPL-HX (Dell G15 5530): causes found and fixes (related to #161, #142, #155) |
| [#282](https://github.com/b00t0x/WhateverXe/issues/282) | open | 1 | Screen glitch (strips, then noise) on shutdown/restart on RPL-HX eDP: Y-tiled descriptor armed over console; measured cause and a fix (related to #131) |
| [#281](https://github.com/b00t0x/WhateverXe/issues/281) | open | 1 | Alder Lake-H 46A3 (i5-12450H, Beelink SEi12 mini PC): 31 MB VRAM, no Metal on macOS 26.7 (N97NativePreflight = No) |
| [#280](https://github.com/b00t0x/WhateverXe/issues/280) | open | 0 | [TGL-U 9A49 / Tahoe 25G342] Intermittent desktop stutter and WindowServer fence timeouts on Latitude 3420 |
| [#279](https://github.com/b00t0x/WhateverXe/issues/279) | open | 1 | 0.8.7 + Graphics 0.4.6: display sleep/wake fails with FB0 hardware mode set error (kIOReturnNotReady) and black screen — Alder Lake-U 0x46A8 |
| [#278](https://github.com/b00t0x/WhateverXe/issues/278) | open | 0 | Will this work as a second GPU? |
| [#277](https://github.com/b00t0x/WhateverXe/issues/277) | open | 2 | 0.8.7 + Graphics 0.4.6: WebKit.GPU policy does not list the new MTLDriver dependency CS (same mechanism as #202) |
| [#276](https://github.com/b00t0x/WhateverXe/issues/276) | open | 3 | Safari WebGL 2.0 regression in WhateverXe 0.8.7 + Graphics 0.4.6 — missing CS dependency in WebKit GPU policy (tested fix) |
| [#275](https://github.com/b00t0x/WhateverXe/issues/275) | closed | 0 | Withdrawn |
| [#274](https://github.com/b00t0x/WhateverXe/issues/274) | open | 1 | [TGL 9A49] Surface Laptop 4 eDP runs at 48 Hz instead of 60 Hz: confirmed DPLL / M/N mismatch and working guarded correction |
| [#273](https://github.com/b00t0x/WhateverXe/issues/273) | open | 0 | GPU hang storm from mediaanalysisd → WindowServer watchdog kill (black screen) on Raptor Lake 8086:A7A0, WEX 0.8.7 |
| [#272](https://github.com/b00t0x/WhateverXe/issues/272) | open | 0 | Tiger Lake-H45 (i7-11850H, 0x9A60): internal eDP goes dark after macOS takes over (with -wex-skip-gputicks); external monitor works |
| [#271](https://github.com/b00t0x/WhateverXe/issues/271) | open | 0 | Intel UHD 730: Godot 4.7.2 crashes in MTLIGCounterSampleBuffer::Init on macOS Ventura |
| [#269](https://github.com/b00t0x/WhateverXe/issues/269) | closed | 0 | DL-P UHD (8086:46B3) on Tahoe: host RPS (GPU frequency control) never installed with `-disablegfxfirmware`, so the UI is sluggish |
| [#268](https://github.com/b00t0x/WhateverXe/issues/268) | open | 0 | [Display13 / HDMI] Garbled/purple/black screen on external HDMI monitors advertising >8bpc, YCbCr, or >340 MHz modes (patch reference attached) |
| [#267](https://github.com/b00t0x/WhateverXe/issues/267) | open | 7 | TGL (9A49): intermittent GPU hang at login / after wake: RCS idle with pending stamps (sig 801), reset fails into all rings NOT enabled (sig 1000), WindowServer watchdog |
| [#266](https://github.com/b00t0x/WhateverXe/issues/266) | open | 0 | [Raptor Lake 8086:A7A8] S3 resume -> submitToRing work-queue panic; display sleep/wake -> NMIPI spinlock self-deadlock in FBProcessIRQ (0.8.2 + local patches) |
| [#265](https://github.com/b00t0x/WhateverXe/issues/265) | open | 1 | ThinkPad E15 Gen 2 (TGL): works well, but internal display stays black after S3 wake |
| [#264](https://github.com/b00t0x/WhateverXe/issues/264) | open | 0 | Dell Latitude 3420: power-button wake from Deep Idle requires a PRW0 SSDT |
| [#263](https://github.com/b00t0x/WhateverXe/issues/263) | open | 1 | 0x9A60 (Tiger Lake-H): Can't load boot com.apple.driver.IOVersatile - failed to resolve library dependencies |
| [#262](https://github.com/b00t0x/WhateverXe/issues/262) | open | 0 | [TGL] Kernel panic (CSB12-intake e=1 error=4) when using Microsoft Windows App (AVC hardware decoding) |
| [#261](https://github.com/b00t0x/WhateverXe/issues/261) | open | 3 | issue 0.8.6: On Tiger Lake laptops whose internal eDP display goes dark when macOS takes over from the boot screen not fixed |
| [#260](https://github.com/b00t0x/WhateverXe/issues/260) | open | 6 | Whatever xe error |
| [#259](https://github.com/b00t0x/WhateverXe/issues/259) | closed | 1 | WhateverXe Graphics: impostor.dylib renderPass calls dladdr() on every render pass (CPU cost in CoreAnimation-heavy apps) |
| [#258](https://github.com/b00t0x/WhateverXe/issues/258) | closed | 3 | Tiger Lake-H45 (i7-11850H, 0x9A60): hard freeze during boot after installing WhateverXe Graphics 0.4.5 |
| [#257](https://github.com/b00t0x/WhateverXe/issues/257) | open | 4 | [ADL-H 46A6] eDP 1.4 OLED (SDC4170 2880x1800) black screen: AUX RD 100,2 = 0x1 0x84 -> Invalid bit rate 0x1 |
| [#256](https://github.com/b00t0x/WhateverXe/issues/256) | open | 0 | Pointer drawn corrupted ("dotted") on Tiger Lake-U 48 EU laptop (i3-1115G4, 8086:9a78) once acceleration is active; normal under Zoom |
| [#255](https://github.com/b00t0x/WhateverXe/issues/255) | open | 0 | [Proposal] Would it be possible to merge the -wex-edp-fix-training fix for Tiger Lake 0x9A49 internal display into main? |
| [#254](https://github.com/b00t0x/WhateverXe/issues/254) | open | 3 | [RPL-U A7A1] AirPlay screen mirroring OUT gives black screen on receiver |
| [#253](https://github.com/b00t0x/WhateverXe/issues/253) | open | 4 | [ADL-P 8086:46A6, ThinkPad X1 Yoga Gen 7] 0.8.6 eDP black screen on boot: display13BootPanelDSCOff() fails under RetainedCMTG + donor Phase 2 link training failure |
| [#252](https://github.com/b00t0x/WhateverXe/issues/252) | open | 2 | [ADL-P 8086:46A6] Display13 sleep/wake IOWorkLoop gate contention race (single-shot tryCloseGate -> 120s WindowServer watchdog panic) |
| [#251](https://github.com/b00t0x/WhateverXe/issues/251) | open | 1 | Symptom: internal eDP physically black; VNC works; GPU accel OK   (Metal 2, 1536MB, internal Online 1920x1080@60 ARGB2101010) |
| [#250](https://github.com/b00t0x/WhateverXe/issues/250) | open | 0 | Alder Lake-N (46D1) laptop, 3072×1920 eDP: internal panel goes dark after the boot screen, but rarely boots fine |
| [#249](https://github.com/b00t0x/WhateverXe/issues/249) | open | 4 | [TGL-H35 9A49, Tahoe 25G342] RCS reset returns successfully but the pending stamp never reaches its target and WindowServer panics |
| [#248](https://github.com/b00t0x/WhateverXe/issues/248) | open | 0 | Kernel panic on display sleep/wake with external HDMI on Raptor Lake-H (13900H) |
| [#247](https://github.com/b00t0x/WhateverXe/issues/247) | open | 20 | ADL-H 96EU + non-native 2K 144Hz eDP panel: 165Hz phantom modes, link-rate ceiling 75Hz, full diagnosis |
| [#246](https://github.com/b00t0x/WhateverXe/issues/246) | open | 2 | 0.8.6 regression: internal eDP goes black right after the Apple progress bar on Tiger Lake-U i5-1135G7 / 0x9A49 (1920x1080 60 Hz) — stock official 0.8.3 works, -wex-tgl-edp-keep has no effect |
| [#245](https://github.com/b00t0x/WhateverXe/issues/245) | open | 0 | Fullscreen flicker (whole-screen pulse) on Tiger Lake eDP — only when one surface covers the display; windowed/composited output clean |
| [#244](https://github.com/b00t0x/WhateverXe/issues/244) | open | 0 | [TGL-U 9A49] ~3.9 s silent stall on the WindowServer thread after FB enable at boot, before the first modeset (0.8.4 to 0.8.6) |
| [#243](https://github.com/b00t0x/WhateverXe/issues/243) | open | 0 | ThinkPad X1 Carbon Gen 9 (i7-1165G7, 8086:9A49): 3840x2400 4K eDP (CSOT MNE007ZA1-2) black screen / no backlight, external USB-C display works with Metal |
| [#242](https://github.com/b00t0x/WhateverXe/issues/242) | closed | 1 | TGL-H35 96EU laptop (0x9A49, 2520x1680@90Hz eDP): internal panel never enables — EDID: AUX: 1 Time out, DISPLAY: FB0: not enabled, with or without -wex-tgl-edp-keep |
| [#241](https://github.com/b00t0x/WhateverXe/issues/241) | open | 0 | TGL-H35 96EU laptop (0x9A49, 2520x1680@90Hz eDP): internal panel never enables — EDID: AUX: 1 Time out, DISPLAY: FB0: not enabled, with or without -wex-tgl-edp-keep |
| [#240](https://github.com/b00t0x/WhateverXe/issues/240) | open | 10 | [TGL-H35 9A49] 0.8.6 + -wex-edp-fix-training: cold boot OK, but display-sleep wake still fails Phase 2 (WindowServer panic later) |
| [#239](https://github.com/b00t0x/WhateverXe/issues/239) | open | 25 | [RPL-HX 0xA78B, Tahoe 26.7.3] Help wanted: intermittent iGPU hang under mixed load (RCS stops with no CSB progress, WindowServer watchdog): reproducer, evidence and what was ruled out |
| [#238](https://github.com/b00t0x/WhateverXe/issues/238) | open | 3 | TGL-H GT1 9A68 (i5-11400H) Tahoe 26.7.3: internal eDP link training phase 2 fails, panel dark (with -wex-skip-gputicks) |
| [#237](https://github.com/b00t0x/WhateverXe/issues/237) | closed | 1 | Raptor Lake-H A7A8 rev 04 on a desktop (no eDP, HDMI/DP only): is this configuration supported, and which DDI does the VBT route? |
| [#236](https://github.com/b00t0x/WhateverXe/issues/236) | open | 21 | ADL-P Intel Core i7-1270P Iris Xe 8086:46A6 Samsung 0x415a eDP-1 3840x2400 — internal panel black screen after install WhateverXe Graphics driver |
| [#235](https://github.com/b00t0x/WhateverXe/issues/235) | open | 2 | Graphics 0.4.5 (ADL-S UHD 770 0x4680, Tahoe): h264.gva hardware encoder produces severe blur, bitrate overshoot, and static-frame flicker |
| [#234](https://github.com/b00t0x/WhateverXe/issues/234) | open | 2 | [Alder Lake-P / i7-1260P] GPU Reset & CoreImage/BCS Ring hang when zooming HEIC images in Quick Look and Preview |
| [#233](https://github.com/b00t0x/WhateverXe/issues/233) | open | 1 | Raptor Lake-H (A7A0): backlight never illuminates despite all PWM/AUX registers correct — eDP link never completes training (DPCD link-status evidence) |
| [#232](https://github.com/b00t0x/WhateverXe/issues/232) | open | 0 | Tiger Lake 9A49: HDRP compute compiler crash in SWSB::addGlobalDependence (local bounds fix) |
| [#230](https://github.com/b00t0x/WhateverXe/issues/230) | open | 0 | Kernel panic / system freeze: userspace watchdog timeout (WindowServer no check-ins for 120s) on Lenovo IdeaPad Slim 3 15IAH8 (i5-12450H, UHD 0x46A3), macOS 25G342, WhateverXe 0.8.5 |
| [#229](https://github.com/b00t0x/WhateverXe/issues/229) | open | 7 | ADL-P 96EU (8086:46A6 rev 0x0C) ThinkPad X1 Carbon Gen 10 — device admitted but NativeStartAllowed=No, acceleration never starts |
| [#228](https://github.com/b00t0x/WhateverXe/issues/228) | open | 0 | S0ixSleep: macOS sleep on S0ix-only laptops, notes for the graphics side |
| [#227](https://github.com/b00t0x/WhateverXe/issues/227) | closed | 6 | Consider adopting opt-in XE-PM (hybrid CPU turbo + C8/C10 idle) — existing community ports |
| [#226](https://github.com/b00t0x/WhateverXe/issues/226) | closed | 0 | 已撤回 |
| [#225](https://github.com/b00t0x/WhateverXe/issues/225) | open | 0 | 机械革命无界14pro，打完补丁重启就黑屏， |
| [#224](https://github.com/b00t0x/WhateverXe/issues/224) | open | 0 | When using screenshots or QuickTime player to record the screen, an error is reported and cannot be recorded |
| [#223](https://github.com/b00t0x/WhateverXe/issues/223) | open | 0 | [ADL-S headless] UHD 770 SafeForceWake panic after system sleep on Tahoe 26.7.4 |
| [#222](https://github.com/b00t0x/WhateverXe/issues/222) | open | 1 | ADL-P 4628 (i5-1245U) stays in load-only mode on Tahoe; native accelerator never starts |
| [#221](https://github.com/b00t0x/WhateverXe/issues/221) | open | 0 | 极光x2024版 14650HX 4060款内民间背光修复 |
| [#220](https://github.com/b00t0x/WhateverXe/issues/220) | open | 0 | [TGL 9A49] Brightness slider reaches 100% but PWM duty stays at 0x454D / 0x17700 (~18.5%) |
| [#219](https://github.com/b00t0x/WhateverXe/issues/219) | open | 3 | Hardware dossier: Panasonic CF-SV1 DDI5/TC3 native HDMI (VBT 0x60d2, ddc_pin 6 -> GMBUS pin 11) + Stage 1 EDID PoC |
| [#218](https://github.com/b00t0x/WhateverXe/issues/218) | closed | 0 | TGL: skip AUX polling on absent DDI0 (12-line fast-fail in wrapTGLRunAUX — 630 timeouts / ~20 s boot delay gone) |
| [#217](https://github.com/b00t0x/WhateverXe/issues/217) | open | 0 | TGL: fix ~50% reboot link loss on 2-lane HBR Type-C (DKL PLL 4-register GOP match, 0x39/0x3A/0x3C/0x3E) |
| [#216](https://github.com/b00t0x/WhateverXe/issues/216) | open | 7 | Alder Lake-U (i3-1215U, 0x46B3) on Tahoe 26.7.3: N97NativeStartAllowed = No, N97NativeRoutingUnavailable = Yes, no Metal |
| [#215](https://github.com/b00t0x/WhateverXe/issues/215) | open | 1 | ADL-S UHD 730 (0x4692) on MSI B660M: framebuffer driver never loads and ADLSDPWiringApplied stays 0 with an Apple Studio Display on the DP port |
| [#214](https://github.com/b00t0x/WhateverXe/issues/214) | open | 1 | ADL-S UHD 770 (0x4680), Tahoe: MacPro7,1 hardware decode fails and iMac20,1 freezes on display wake |
| [#213](https://github.com/b00t0x/WhateverXe/issues/213) | open | 1 | CSB12-intake panic (error=4/Rejected) on a same-context completion entry — TGL 9A49, 0.8.4 |
| [#212](https://github.com/b00t0x/WhateverXe/issues/212) | open | 0 | RPL-H 0xA7A0 rev04: N97GTStep="unknown" blocks native start — IOAccelerator=0 / Metal=0, falls back to IONDRVFramebuffer (0.8.5 + Graphics 0.4.5) |
| [#211](https://github.com/b00t0x/WhateverXe/issues/211) | open | 0 | Internal panel brightness requires SSDT-PNLF _UID 19 on Raptor Lake-P (A7A8); with _UID 10 the slider is grey and hwSetBacklight is never re-called |
| [#210](https://github.com/b00t0x/WhateverXe/issues/210) | open | 5 | [TGL-H35 0x9A49] BOE HD140ZB-01A eDP 1.4 optional link-rate (MAX_LINK_RATE=0): Phase 2 link training fails, internal panel black on 0.8.4/0.8.5 |
| [#209](https://github.com/b00t0x/WhateverXe/issues/209) | open | 0 | Sharp SHP14B8 eDP black screen on Dynabook G83/HS — optional link-rate fix tested on hardware |
| [#208](https://github.com/b00t0x/WhateverXe/issues/208) | open | 12 | [TGL-H35 0x9A49] Xiaomi Mi Notebook Pro X 15, 3456x2160 OLED eDP: accelerated boot stalls at the login-screen progress bar with colour corruption (WEX 0.8.4 + Graphics 0.4.5 + AMFIAnchor) |
| [#207](https://github.com/b00t0x/WhateverXe/issues/207) | open | 1 | Intel 12th Gen Processor igpu Graphics acceleration issue |
| [#206](https://github.com/b00t0x/WhateverXe/issues/206) | open | 0 | RPL-P (A7A8), Tahoe 26.7.3: RCS hang + Metal 'Compiler failed to build request' during Geekbench 7 Metal |
| [#204](https://github.com/b00t0x/WhateverXe/issues/204) | closed | 4 | [Fix verified] TGL Metal MTLHeap depth sampling returns stale data: use selected ResourceInfoEntry Hi-Z offset |
| [#203](https://github.com/b00t0x/WhateverXe/issues/203) | open | 23 | [Solved] Tiger Lake Iris Xe (9A49) — Display Sleep and Deep Idle Wake Support on WhateverXe 0.8.4 |
| [#202](https://github.com/b00t0x/WhateverXe/issues/202) | closed | 1 | 0.8.4 + Graphics 0.4.5: WebKit.GPU sandbox denies mapping of the new VADriver file `P`, VA path fails with VideoToolbox -12906 (fix: allow `P` in kern_xe_data_policy.hpp) |
| [#201](https://github.com/b00t0x/WhateverXe/issues/201) | open | 3 | 0.8.4 regression: internal eDP stays black after sleep on Tiger Lake (0.8.3 + four -wex-* eDP flags works) |
| [#200](https://github.com/b00t0x/WhateverXe/issues/200) | open | 8 | TGL: Geekbench 7 Metal "Feature Matching" hangs the GPU; Apple's hang report names the CCS ring, repeated resets until reboot |
| [#199](https://github.com/b00t0x/WhateverXe/issues/199) | open | 7 | [Tiger Lake 9A49] HP EliteBook x360 1040 G8 (i7-1185G7, 96 EU) — test report: working on Tahoe, offering hardware data |
| [#197](https://github.com/b00t0x/WhateverXe/issues/197) | open | 18 | TGL (9A49) Deep Idle wake: EL-null panic in wrapTGLCSBProcess, black eDP (fix exists in a fork) |
| [#196](https://github.com/b00t0x/WhateverXe/issues/196) | open | 1 | [Tiger Lake 9A49] Laptop HDMI wired to DDI TC3 in legacy mode (TMDS-only VBT entry): no output, request for TC HDMI support |
| [#195](https://github.com/b00t0x/WhateverXe/issues/195) | closed | 0 | ADL-P 4628 (i5-1245U) stays in load-only mode on Tahoe; native accelerator never starts |
| [#194](https://github.com/b00t0x/WhateverXe/issues/194) | open | 2 | Tiger Lake-H45 (8086:9A60, i5-11400H): instant hard freeze at IntelAccelerator::probe: FB on MSI GF63 Thin 11SC |
| [#193](https://github.com/b00t0x/WhateverXe/issues/193) | open | 0 | Alder Lake-P (Vostro 3520, i5-1235U) internal eDP: link training never completes – full DPCD + PHY trace |
| [#192](https://github.com/b00t0x/WhateverXe/issues/192) | open | 1 | OLVED: TGL internal eDP stays black after S3 resume — DKL PHY/DPLL left at reset values, fix included below |
| [#191](https://github.com/b00t0x/WhateverXe/issues/191) | closed | 1 | AlderLake S - No display acceleration on UHD 770 (0x4690) - HP desktop routes outputs to PHY D / PHY E |
| [#190](https://github.com/b00t0x/WhateverXe/issues/190) | open | 0 | [Tiger Lake] HDMI detects Samsung TV and reads EDID, but no image is displayed |
| [#189](https://github.com/b00t0x/WhateverXe/issues/189) | open | 0 | Display 13: white bands at boot/shutdown (firmware image scanned out Y-tiled) — fix available |
| [#188](https://github.com/b00t0x/WhateverXe/issues/188) | closed | 0 | [Tiger Lake-U 8086:9A78 rev 0x03, 48 EU] ProfileMismatch prevents IntelAccelerator/Metal on Sonoma 14.8.9 |
| [#187](https://github.com/b00t0x/WhateverXe/issues/187) | open | 0 | Tiger Lake (9A49) on Ventura 13.7.8: MTLCompilerService crashes in libigc-tgl (CompilePixelShader), plus GPU hangs / WindowServer watchdog |
| [#186](https://github.com/b00t0x/WhateverXe/issues/186) | closed | 1 | ADL-P/RPL-P eDP boot source rejected by reserved bits in TRANS_DDI_FUNC_CTL2 (InvalidDPSource, planStatus=0xb) — fix included and hardware-verified |
| [#185](https://github.com/b00t0x/WhateverXe/issues/185) | open | 11 | ADLP eDP: firmware leaves ctl2 bit3 set at handoff; strict !ctl2 check (kern_alderlake_n.hpp:243) rejects boot source, no framebuffer or acceleration (0.8.3) |
| [#184](https://github.com/b00t0x/WhateverXe/issues/184) | closed | 2 | ADLP/ADLN: unaligned aperture sub-range request latches memoryFaulted and blocks scanout setup (0.8.3) |
| [#183](https://github.com/b00t0x/WhateverXe/issues/183) | open | 1 | ADL-P / Iris Xe (8086:A7A0) + 2560x1600 eDP — accelerator works, internal panel never lights up |
| [#182](https://github.com/b00t0x/WhateverXe/issues/182) | open | 9 | RPL-H A7A8 rev 04 (MSI Thin 15): internal eDP at 144 Hz works with two fixes (VBT duplicate DDI A, 2 px/clock watermark check) |
| [#181](https://github.com/b00t0x/WhateverXe/issues/181) | open | 1 | [TGL-H35 9A49] Display audio register dump on macOS 26.7.3 + SimpleHDA: AUD_FREQ ok, ELD never valid, codec never enumerated |
| [#180](https://github.com/b00t0x/WhateverXe/issues/180) | open | 2 | Black internal display |
| [#179](https://github.com/b00t0x/WhateverXe/issues/179) | open | 0 | [Tiger Lake-H 0x9a68] Progressive UI lag under heavy CPU load that only a reboot clears; Intel accelerator counters stay at 0 while WindowServer burns CPU |
| [#178](https://github.com/b00t0x/WhateverXe/issues/178) | open | 1 | Boot loop in my Tiger Lake H45 |
| [#177](https://github.com/b00t0x/WhateverXe/issues/177) | open | 0 | RPL-P (A7A8): GPU hang under sustained compute, framebuffer lost after WindowServer restart, system restart ~2 min after S3 wake |
| [#176](https://github.com/b00t0x/WhateverXe/issues/176) | open | 3 | Without GuC (-disablegfxfirmware) the GT runs at RP0 all the time on Raptor Lake-P; activity-based HostRPS governor proposal |
| [#175](https://github.com/b00t0x/WhateverXe/issues/175) | open | 1 | [Twin Lake / ADL-N / 8086:46d3] Internal eDP boot source rejected with status 0x0b (TRANS_DDI_FUNC_CTL2_A 0x60404 = 0x000000c0) |
| [#174](https://github.com/b00t0x/WhateverXe/issues/174) | open | 1 | Graphics acceleration issue |
| [#173](https://github.com/b00t0x/WhateverXe/issues/173) | open | 0 | RPL-P 0xA7A0 internal eDP (LEN160-3.2K, 3200×2000): panel supports 48–165 Hz VRR but macOS is locked to 60 Hz — feature request for high-refresh eDP modeset |
| [#172](https://github.com/b00t0x/WhateverXe/issues/172) | open | 0 | [Tiger Lake-U] Repeated WindowServer GPU hangs followed by a watchdog timeout on Sequoia 15.8.2 |
| [#171](https://github.com/b00t0x/WhateverXe/issues/171) | open | 10 | Alder Lake-H 46A3 (0.8.3): idle RCS hangs recover, but desktop compositing stays slow until reboot; idle CSB12-intake panic also recurs |
| [#170](https://github.com/b00t0x/WhateverXe/issues/170) | open | 4 | Raptor Lake-U (8086:A721, i5-1334U) – TGL kexts load but don't attach to IGPU (HP ProBook 450 G10) |
| [#169](https://github.com/b00t0x/WhateverXe/issues/169) | closed | 1 | [ADL-U 8086:46B3 rev 0C] Display & brightness work on 0.8.3 + 0.4.4, but N97GTTopologyReady=No due to VCS2-only fuse (fuses[4]=0x000E00FB, video=4) |
| [#168](https://github.com/b00t0x/WhateverXe/issues/168) | open | 2 | [ADL-P 0x46A6] HEVC seek hangs VTDecoderXPCService in AppleIntelTGLGraphicsVADriver fence wait, self-recovers |
| [#167](https://github.com/b00t0x/WhateverXe/issues/167) | open | 1 | Random kernel Panic |
| [#166](https://github.com/b00t0x/WhateverXe/issues/166) | open | 6 | [TGL 0x9A49 / Sequoia 15.8.2] GPU hang recovery leaves WindowServer stuck at initialization (post IOKitWaitQuiet) → userspace watchdog kernel panic |
| [#165](https://github.com/b00t0x/WhateverXe/issues/165) | open | 0 | Is audio on a intel n100 a possibility or even possible at all? |
| [#164](https://github.com/b00t0x/WhateverXe/issues/164) | open | 3 | Successfully Booted on a display using an i9-13900H + iGPU eDP configuration. + Metal 2 Support (hardware acceleration) |
| [#163](https://github.com/b00t0x/WhateverXe/issues/163) | open | 1 | GPU hang with compute on the CCS (Preview/Live Text, Vision) on Gen12 LP: Apple enables the Compute Command Streamer (`EnableMultiContext=1`), Intel's PRM says RCS and CCS must not run in parallel; disabling it fixes the hang |
| [#162](https://github.com/b00t0x/WhateverXe/issues/162) | open | 6 | Tiger Lake-H45 (0x9A68) bootloop after Graphics 0.4.4 installation |
| [#161](https://github.com/b00t0x/WhateverXe/issues/161) | open | 8 | External display attaches over direct USB-C but never through a Lenovo USB-C Dock Gen2 (DP-alt) on Raptor Lake-U (0xA7A1) |
| [#159](https://github.com/b00t0x/WhateverXe/issues/159) | open | 0 | System freeze & reboot (SMC shutdown cause 5) during Discord screen share (ScreenCaptureKit + VideoToolbox/H264 encoder blocked) on Tiger Lake-H (0x9a68) |
| [#158](https://github.com/b00t0x/WhateverXe/issues/158) | open | 5 | Tiger Lake-H45 (8086:9A60): instant hard freeze when acceleration is enabled |
| [#157](https://github.com/b00t0x/WhateverXe/issues/157) | open | 21 | [Bug] Tiger Lake eDP laptop: system sleep never completes — GPU SafeForceWake panic and WindowServer watchdog after wake |
| [#156](https://github.com/b00t0x/WhateverXe/issues/156) | closed | 1 | [TGL-U 0x9A78 / Ventura 13.7.8] Pixel-shader compile null-derefs libigc-tgl (llvm::Module::getOrInsertNamedMetadata +10981240, rdi=0): Photos aborts 26x, MTLCompilerService dies 39x — WEX 0.8.2 + Graphics 0.4.4 |
| [#155](https://github.com/b00t0x/WhateverXe/issues/155) | open | 0 | Native HDMI output corrupted on Tiger Lake combo-PHY (USB-C DP works) — analysis and repro plan |
| [#154](https://github.com/b00t0x/WhateverXe/issues/154) | open | 4 | Internal panel black on Tiger Lake (eDP 1.4 optional link-rate, MAX_LINK_RATE=0) — working fix in kern_xe.cpp offered |
| [#153](https://github.com/b00t0x/WhateverXe/issues/153) | open | 0 | Hardware Report: working Tahoe graphics with one issue |
| [#152](https://github.com/b00t0x/WhateverXe/issues/152) | open | 0 | Black screen after WhateverXe initialization on Intel UHD 8086:4688 (i7-12650HX, 144Hz eDP) |
| [#151](https://github.com/b00t0x/WhateverXe/issues/151) | closed | 4 | Feasibility question: Intel Jasper Lake UHD iGPU (8086:4E61 / Gen11-LP GT1) |
| [#150](https://github.com/b00t0x/WhateverXe/issues/150) | open | 2 | Contribution offer: Alder Lake-H / Raptor Lake-P laptops - eDP, Type-C, HDMI/DP audio and GPU-hang recovery |
| [#149](https://github.com/b00t0x/WhateverXe/issues/149) | open | 4 | Raptor Lake-H (i7-13705H, Iris Xe 8086:A7A0), Sequoia 15.8.3: TGL kexts load but GPU stays unaccelerated (24 MB, no Metal); "Display13 bootstrap ready=0, donor blocked" |
| [#148](https://github.com/b00t0x/WhateverXe/issues/148) | closed | 1 | AMFIPass 1.4.1 Mod: can locally patched payloads be used with AMFI enabled? |
| [#147](https://github.com/b00t0x/WhateverXe/issues/147) | open | 8 | [Raptor Lake-P 0xA7A0 / Tahoe 26.7.1] High idle WindowServer CPU (~30%–85%), IOAccelerator 0% utilization, and impostor.dylib dladdr in renderPass hot path |
| [#146](https://github.com/b00t0x/WhateverXe/issues/146) | open | 6 | Raptor Lake-U (A7A1) eDP: complete modeset fails, Display13 dual-clock change can't acquire work-loop gate (plus VBT panel type 0xFF) |
| [#145](https://github.com/b00t0x/WhateverXe/issues/145) | open | 4 | [0.8.2] Internal eDP black after boot on ADL-H 0x46A6: AAPL,ig-platform-id no longer injected |
| [#144](https://github.com/b00t0x/WhateverXe/issues/144) | open | 1 | Using iPhone or iPad to project the AirPlay receiver to the computer using wex will cause the window server to crash |
| [#143](https://github.com/b00t0x/WhateverXe/issues/143) | open | 0 | Parallels desktop rendering is not normal |
| [#142](https://github.com/b00t0x/WhateverXe/issues/142) | open | 5 | [TGL-H35 9A49] USB-C DP external: 2560x1440 switch goes black although link training (HBR2 x4) and complete modeset both report success; 1080p works |
| [#141](https://github.com/b00t0x/WhateverXe/issues/141) | closed | 5 | [TGL-H 9A68] System sleep (S0ix / Deep Idle) never wakes on 0.8.2 + Graphics 0.4.4 (GFX0 setPowerState); worked on 0.7.0 + 0.4.0 |
| [#140](https://github.com/b00t0x/WhateverXe/issues/140) | open | 1 | Raptor Lake-HX (A788) internal eDP: FB driver starts, AUX times out, panel never lights |
| [#139](https://github.com/b00t0x/WhateverXe/issues/139) | closed | 3 | Kernel panic "submitToRing: Work queue failure detected" under GPU saturation (BCS blit queue full while the RCS is busy): root cause and a progress-based wait in IGScheduler5::push |
| [#138](https://github.com/b00t0x/WhateverXe/issues/138) | closed | 1 | Kernel panic "submitToRing: Work queue failure detected" under GPU saturation (BCS blit queue full while the RCS is busy): root cause and a progress-based wait in IGScheduler5::push |
| [#137](https://github.com/b00t0x/WhateverXe/issues/137) | open | 3 | [TGL 0x9A78 / Sonoma 14.8.9] VCS0 (Channel 26/27) fault (GFXREG_VCS0_EIR=0x4) loops GPU reset and causes GPURestartSkipped on shared RCS/BCS channels (stampIdx=1/16), freezing WindowServer |
| [#136](https://github.com/b00t0x/WhateverXe/issues/136) | open | 4 | Unable to boot with WXE |
| [#135](https://github.com/b00t0x/WhateverXe/issues/135) | open | 2 | Support for Intel UHD 730 (Rocket Lake-S / i5-11400). |
| [#134](https://github.com/b00t0x/WhateverXe/issues/134) | open | 0 | [Hardware Report] Raptor Lake-HX 0xA78B (Dell G15 5530, i5-13450HX): internal eDP at 120 Hz with Metal on Tahoe 26.7.3 using the ADL-S backend, with caveats and links to separate reports |
| [#133](https://github.com/b00t0x/WhateverXe/issues/133) | open | 3 | [ADL-S 0xA78B, Tahoe 26.7.3] Measured Metal/video baseline: one reproducible GPU hang (RGBA16F 8192x8192 compute copy), safe limits observed, VP9/AV1 decode gaps, blit at 13.5 GB/s |
| [#132](https://github.com/b00t0x/WhateverXe/issues/132) | open | 0 | [ADL-S 0xA78B] Internal eDP black after a complete modeset (HBR x4 trained by GOP vs HBR2 x2 requested by donor); conditional "keep the live link" with fastset semantics, soft display sleep and pre-CSC gamma restore |
| [#131](https://github.com/b00t0x/WhateverXe/issues/131) | open | 2 | [ADL-S 0xA78B] Boot logo drawn 8x / white noise and flash at boot (also on a mirrored HDMI display): the GOP console is LINEAR but IOAccelDisplayPipe describes it as X-tiled; fix at the source |
| [#130](https://github.com/b00t0x/WhateverXe/issues/130) | open | 1 | IOAccelFenceMachine: GPU command completions can wait for a fixed 100 ms timer on ADL-S (Chrome Graphite canvas 13.8 Hz, dropped video frames); fix: re-check stamps after a flush-notify that did not kick |
| [#129](https://github.com/b00t0x/WhateverXe/issues/129) | closed | 16 | [Tiger Lake 9A49] WindowServer aborts when the VA VP HAL rejects a 2560x1440 conversion (AppleGVACore asserts via WS::GVAInstance::transfer_image_async, 0.8.2 + Graphics 0.4.4) |
| [#128](https://github.com/b00t0x/WhateverXe/issues/128) | open | 1 | [Tiger Lake-U 0x9A49] Built-in eDP display shows corruption with Metal acceleration enabled on HP Spectre x360 13-aw2xxx |
| [#127](https://github.com/b00t0x/WhateverXe/issues/127) | open | 0 | Purple screen after installing WhateverXe-Graphics |
| [#126](https://github.com/b00t0x/WhateverXe/issues/126) | open | 14 | [Bug] RCS ring hang and GPU reset loop causing WindowServer watchdog freeze and shutdown stall (-allow3d) |
| [#125](https://github.com/b00t0x/WhateverXe/issues/125) | open | 17 | Contribution: XPS 13 Plus 9320 (RPL-P) + XPS 17 9720 (ADL-H) fixes in one tree, toward a single unified mobile Xe-LP driver |
| [#124](https://github.com/b00t0x/WhateverXe/issues/124) | open | 6 | [ADL-H 46A6] iGPU HDMI audio: Intel display codec enumerates (codec wake) but never answers verbs - findings |
| [#123](https://github.com/b00t0x/WhateverXe/issues/123) | closed | 0 | [Feature Request] Add Alder Lake-U (i3-1215U) GPU support |
| [#122](https://github.com/b00t0x/WhateverXe/issues/122) | open | 20 | Alder Lake-H 46A3 (i5-12450H, HP Victus 15): 7 MB VRAM, no Metal on 15.8.3 |
| [#121](https://github.com/b00t0x/WhateverXe/issues/121) | open | 2 | ADL-S UHD 770 (0x4680) on ASRock B660M: WindowServer aborts (0 of 3 framebuffers opened) with HDMI on DDI TC1; hang at accelerator start when a dGPU is installed |
| [#120](https://github.com/b00t0x/WhateverXe/issues/120) | open | 11 | Tiger Lake-H35 0x9A49: external HDMI display lights but colours are corrupted (pixel-format mismatch), 2K monitors only |
| [#118](https://github.com/b00t0x/WhateverXe/issues/118) | open | 3 | [CHUWI MiniBook X N150] Hardware test: correct internal MIPI DSI panel orientation |
| [#117](https://github.com/b00t0x/WhateverXe/issues/117) | open | 12 | [ADL-P 46A6] Deep Idle (S0ix) wake: IOAcceleratorFamily2 spinlock deadlock with acceleration; S3 firmware resume also fails |
| [#116](https://github.com/b00t0x/WhateverXe/issues/116) | closed | 2 | [TGL 9A49] Sleep request stops at display Doze; platform rejects suspend (Sequoia, WEX 0.8.2) |
| [#115](https://github.com/b00t0x/WhateverXe/issues/115) | open | 0 | [Hardware Report] Raptor Lake-P 96 EU (0xA7A0 rev 0x04) Mini-PC working at 4K60 HiDPI over DisplayPort on macOS Tahoe 26.7.1 |
| [#114](https://github.com/b00t0x/WhateverXe/issues/114) | open | 19 | No graphics acceleration on Alder Lake-H (0x46A3) with WhateverXe 0.8.2 + Graphics 0.4.3 on macOS Sequoia 15.8.3 (8 MB VRAM, stub IOAccelerator) |
| [#113](https://github.com/b00t0x/WhateverXe/issues/113) | open | 0 | 极光x2024版14650HX 4060,165HZ 2560X1600核显以安装上，修改了黑屏不亮，亮度条最暗20%，刷新率提到90HZ |
| [#112](https://github.com/b00t0x/WhateverXe/issues/112) | closed | 3 | Not work for my Alder Lake-N N95 with 16EU |
| [#111](https://github.com/b00t0x/WhateverXe/issues/111) | open | 2 | [Tiger Lake-U 0x9A49][Tahoe 26.7.3] Hardware cursor corrupted into repeated stripes; screen capture shows normal cursor (Metal working) |
| [#110](https://github.com/b00t0x/WhateverXe/issues/110) | open | 3 | TGL-U (Iris Xe 96 EU) + internal eDP 2160x1350: divide-by-zero in SetupTimings / setupPipeWatermarks on first mode set (Tahoe 26.7.2) |
| [#109](https://github.com/b00t0x/WhateverXe/issues/109) | open | 5 | [TGL-U 9A49] Opt-in fixes for GPU hang recovery, the Metal leak (#47) and a VA crash (changes ready) |
| [#106](https://github.com/b00t0x/WhateverXe/issues/106) | open | 2 | Raptor Lake-U eDP (8086:A7A1): garbled internal panel because the GOP's pipe A DSC (0x78004) stays enabled after handoff |
| [#105](https://github.com/b00t0x/WhateverXe/issues/105) | closed | 3 | [Proposal] Upstream collaboration and integration of 6bit internal eDP panels |
| [#104](https://github.com/b00t0x/WhateverXe/issues/104) | open | 1 | Raptor Lake-P 8086:A7A0 internal eDP: first boot dark, later boot lit — clock-gate retry, dropped deferred clock writes, and panel admission veto |
| [#103](https://github.com/b00t0x/WhateverXe/issues/103) | open | 2 | Raptor Lake-H 8086:A7AA / Sequoia 15.8.1: FB-only, 15 MB, no Metal on 0.8.0 RELEASE and the RPL-P DEBUG build |
| [#102](https://github.com/b00t0x/WhateverXe/issues/102) | open | 1 | ADL-P: intermittent black screen — adlnSetDualClock silently skips on workLoop gate contention (no retry); bounded retry fixes it |
| [#101](https://github.com/b00t0x/WhateverXe/issues/101) | open | 4 | [Hardware Report] Tiger Lake 96 EU (9A49) working on macOS Tahoe |
| [#100](https://github.com/b00t0x/WhateverXe/issues/100) | open | 6 | [Raptor Lake-P 8086:A7A0] Internal eDP: WEX 0.8.0 stops at InvalidDPSource; forcing eDP adopt black-screens |
| [#99](https://github.com/b00t0x/WhateverXe/issues/99) | closed | 3 | Internal display brightness is significantly lower on Tiger Lake-U than in Windows/Linux |
| [#98](https://github.com/b00t0x/WhateverXe/issues/98) | open | 3 | Alder Lake-S UHD 730 (0x4692): board outputs sit on TC3/TC4, WEX admits no ports, framebuffer never starts (7 MB, no acceleration) |
| [#97](https://github.com/b00t0x/WhateverXe/issues/97) | open | 3 | Bootloop after WhateverXe Graphics installation – ASUS TUF F15, i5-11400H(Tiger Lake-H45), Intel UHD (0x9A68), macOS Sequoia 15 |
| [#96](https://github.com/b00t0x/WhateverXe/issues/96) | closed | 1 | TGL VA image conversion: NULL-pointer write in AppleIntelTGLGraphicsVADriver crashes Photo Booth, mediaanalysisd and WebKit GPU (9A49) |
| [#95](https://github.com/b00t0x/WhateverXe/issues/95) | open | 1 | G614JVR: internal eDP working on Raptor Lake-S/HX (A788) — two blocking defects in 0.8.0, patch and hardware report |
| [#94](https://github.com/b00t0x/WhateverXe/issues/94) | open | 5 | Tiger Lake-H45 (8086:9A68, GT1): TGL driver loads but eDP link training fails (Phase 2) - no internal display |
| [#93](https://github.com/b00t0x/WhateverXe/issues/93) | open | 2 | Lenovo 启天 M455-A234 (OEM) , i5-12500, iGPU 0x4690 rev 0x0C, no dGPU |
| [#92](https://github.com/b00t0x/WhateverXe/issues/92) | closed | 6 | AppleIntelTGLGraphicsVADriver crashes in AVD_DestroyAVDAccelerator during media processing |
| [#91](https://github.com/b00t0x/WhateverXe/issues/91) | open | 0 | [RPL-P 0xA7A0] Mini PC: HDMI on TC3 stays dark, VBT flags the fixed DP-to-HDMI port as Type-C + TBT (branch) |
| [#90](https://github.com/b00t0x/WhateverXe/issues/90) | open | 2 | [ADL-P 0x46A6] Dell Precision 5570: eDP acceleration on 0.8.0 and display sleep/wake fixes (branch) |
| [#89](https://github.com/b00t0x/WhateverXe/issues/89) | closed | 3 | [Alder Lake-H] [eDP] Internal display stuck in 7MB FB-only mode (N97FramebufferStartAccepted = No, adoptDPBootAUX NotReady) on 0x46A6 |
| [#88](https://github.com/b00t0x/WhateverXe/issues/88) | open | 4 | [Tiger Lake UP4 0x9A40] Kernel panic (null page fault) in AppleIntelPort::linkTraining during eDP LightUp |
| [#87](https://github.com/b00t0x/WhateverXe/issues/87) | open | 14 | [Request] DMC firmware / DC5-DC6 on the Alder/Raptor Lake display backend (package never below C6/C7) |
| [#86](https://github.com/b00t0x/WhateverXe/issues/86) | open | 0 | Tiger Lake: hard freeze in GFX0 setPowerState on sleep entry (Deep Idle, mostly on AC), also with -wex-noaccel |
| [#85](https://github.com/b00t0x/WhateverXe/issues/85) | open | 1 | [A788 / RPL-HX] Cold boot: internal eDP backlit but no image until one S3 cycle — AppleIntelPowerWell::init skips enableDisplayEngine |
| [#84](https://github.com/b00t0x/WhateverXe/issues/84) | closed | 0 | Tahoe: MPS pooling shaders fail to compile with air.convert asm declarations |
| [#83](https://github.com/b00t0x/WhateverXe/issues/83) | closed | 2 | Intel UHD 0x46D0 — Lenovo IdeaPad Slim 3 14IAN8 — No Metal / 7 MB VRAM / Internal eDP stays on .Display_boot |
| [#82](https://github.com/b00t0x/WhateverXe/issues/82) | open | 0 | Raptor Lake-S (UHD 770) support on Tahoe: fork ready for review |
| [#81](https://github.com/b00t0x/WhateverXe/issues/81) | closed | 3 | Good news! Latest Tiger Lake WhateverXe driver & App Store video hang and VA fallback screensaver hang analysis report & mitigation |
| [#80](https://github.com/b00t0x/WhateverXe/issues/80) | open | 3 | ADL-S/RPL-HX laptop (Dell G15 5530, A78B): Deep Idle sleep/wake fixed on 0.8.0, plus lid/keyboard/trackpad wake |
| [#79](https://github.com/b00t0x/WhateverXe/issues/79) | open | 4 | Tiger Lake H45: No external display detected (HDMI/Mini-DP). Probably it can't detect which ports are wired to Intel iGPU |
| [#78](https://github.com/b00t0x/WhateverXe/issues/78) | closed | 42 | [Patch] Dell XPS 13 9320 (RPL-P): native internal eDP admission and hibernation (S4) resume, branch ready to merge |
| [#77](https://github.com/b00t0x/WhateverXe/issues/77) | closed | 5 | [i5-1130G7][Tiger Lake UP4 0x9A40] Internal eDP OLED black screen after loading WhateverXe+WhateverXe Graphics |
| [#76](https://github.com/b00t0x/WhateverXe/issues/76) | closed | 10 | Intel UHD Graphics Alder Lake-H 46A3 (i5-12450H, 48 EU, rev 0x0C): GT profile mismatch (video mask 4), and hard lockup in accelerator start when bypassed |
| [#75](https://github.com/b00t0x/WhateverXe/issues/75) | open | 3 | GPU hang/restart loop on hardware video decode (VideoToolbox) on Tiger Lake 9a49: request a boot-arg to disable video acceleration while keeping Metal |
| [#74](https://github.com/b00t0x/WhateverXe/issues/74) | open | 1 | Alder Lake-H (8086:46A0): HDMI colour corruption - sink YCbCr/deep-colour EDID claims are followed instead of RGB 8 bpc |
| [#73](https://github.com/b00t0x/WhateverXe/issues/73) | open | 0 | Alder Lake-H (8086:46A0): Combo DisplayPort never admitted - bootDDI() returns UINT32_MAX |
| [#72](https://github.com/b00t0x/WhateverXe/issues/72) | open | 3 | Graphics Metal driver allocates Stencil8 at 4 KB (not 64 KB) and mixes 2D/3D blit paths in one CB (NG libxedrv v16/v17) |
| [#71](https://github.com/b00t0x/WhateverXe/issues/71) | closed | 0 | (withdrawn) |
| [#70](https://github.com/b00t0x/WhateverXe/issues/70) | open | 1 | RPL-P eDP OLED (0xA7A0): AUX backlight dies after display doze; CoreDisplay EDR clamped to 1.0 without SGX |
| [#69](https://github.com/b00t0x/WhateverXe/issues/69) | open | 1 | Feature request: Metal 3 support on Tiger Lake (Iris Xe 0x9A49) |
| [#68](https://github.com/b00t0x/WhateverXe/issues/68) | open | 3 | [0.8.0] Alder Lake-P 0x46A6 (eDP): acceleration lost, FB0 "FB has no memory allocated" |
| [#67](https://github.com/b00t0x/WhateverXe/issues/67) | open | 0 | Intel uhd graphica problem |
| [#66](https://github.com/b00t0x/WhateverXe/issues/66) | open | 1 | No HDMI/VGA output on Intel Core i5-1135G7 CPU |
| [#64](https://github.com/b00t0x/WhateverXe/issues/64) | open | 3 | [Report] i5-1235U (0x46A8) on Lenovo IdeaPad 3 15IAU7 with WhateverXe (-wex-edp-keep) works with Metal 2 |
| [#63](https://github.com/b00t0x/WhateverXe/issues/63) | open | 7 | [TGL-U 9A49] Internal eDP black screen on wake unless -nodisplaysleepDC6 -noDC9 dc6config=0 flags are used (tested on WEX 0.8.0) |
| [#62](https://github.com/b00t0x/WhateverXe/issues/62) | open | 4 | [Tiger Lake] WebRTC video context teardown causes repeated GPU reset / freeze loop on macOS Tahoe |
| [#61](https://github.com/b00t0x/WhateverXe/issues/61) | closed | 2 | TGL-U 9A49 (i5-1155G7, 80 EU, 6 L3 banks) rejected by decodeTGLGT2: TGLGT2Qualified = No, IntelAccelerator never starts |
| [#60](https://github.com/b00t0x/WhateverXe/issues/60) | closed | 2 | App Store video can freeze the GPU on Sequoia. |
| [#59](https://github.com/b00t0x/WhateverXe/issues/59) | open | 4 | TGL-H35 (9A49) donor eDP: system sleep enters but never wakes; display sleep flaps the HDMI DDI |
| [#58](https://github.com/b00t0x/WhateverXe/issues/58) | open | 0 | Sandbox denies /Library/GPUBundles mmap for whitelisted identities on Sequoia 15.8.2 / RPL-P A7A0 (WhateverXeDataAccess=Yes, no VA access) |
| [#57](https://github.com/b00t0x/WhateverXe/issues/57) | open | 3 | ADL-P 46A6 under Proxmox GVT-d passthrough: Metal works with a small stolen-memory fix (branch linked) |
| [#56](https://github.com/b00t0x/WhateverXe/issues/56) | open | 0 | [Report] i5-11260H use WhateverXe 0.8.0 + WhateverXe Graphics 0.4.1 Works good. |
| [#55](https://github.com/b00t0x/WhateverXe/issues/55) | closed | 7 | RPL-U (0xA7A1, i5-1335U): combo eDP needs port mode 0 accepted at boot handoff; USB-C DP-alt sink detected but AUX/DPCD and link training fail |
| [#54](https://github.com/b00t0x/WhateverXe/issues/54) | closed | 0 | After Installation of WhateverXe Graphics.pkg it stuck in bootloop not starting. Before that Mac is opening but with 7mb VRAM graphics. |
| [#53](https://github.com/b00t0x/WhateverXe/issues/53) | closed | 3 | RPL-H (A7A0) internal eDP: mode set succeeds and Metal is up, but the donor never writes its plane surface (no flips) |
| [#52](https://github.com/b00t0x/WhateverXe/issues/52) | open | 1 | No gpu acceleration on HP ProTower 280 |
| [#51](https://github.com/b00t0x/WhateverXe/issues/51) | open | 1 | 13650HX 16EU no FB no Metal |
| [#50](https://github.com/b00t0x/WhateverXe/issues/50) | open | 2 | ADL-H 46A6: runtime eDP link loss retrains the panel and ends in WindowServer watchdog / kernel panic |
| [#49](https://github.com/b00t0x/WhateverXe/issues/49) | open | 3 | ASUS ROG Strix G16 |
| [#48](https://github.com/b00t0x/WhateverXe/issues/48) | open | 5 | TGL-H 96 EU (9A49): FairPlay DRM fails (Apple Music can't play) — "ME not loaded" with -disablegfxfirmware; removing it breaks Metal (GuC load STATUS 0x830000EC) |
| [#47](https://github.com/b00t0x/WhateverXe/issues/47) | closed | 15 | Graphics Metal driver leaks 72 KB per command buffer (MTLIGAccelCommandBuffer POSH buffer never freed); fix included |
| [#46](https://github.com/b00t0x/WhateverXe/issues/46) | open | 2 | ADL-S UHD 770 (8086:4680) on NUC12: framebuffer never starts, HDMI wired to DDI 5 (Combo PHY D) is outside ComboBackendMask 0x19 so ADLSClockReady stays No |
| [#44](https://github.com/b00t0x/WhateverXe/issues/44) | open | 5 | TGL-H GT1 (9A68, i5-11260H) Tahoe 26.7.2: WindowServer watchdog, IGAccelEventMachine eventTimeout -> checkForProgress stall (same offsets as #40) |
| [#43](https://github.com/b00t0x/WhateverXe/issues/43) | open | 34 | Alder Lake-H eDP: keep the firmware-trained panel link (-wex-edp-keep), patches on a fork |
| [#42](https://github.com/b00t0x/WhateverXe/issues/42) | open | 1 | ADL-H 46A6 / i5-12500H: full-machine freezes with 12 CPUs, short cpus=1 runs remain usable (triage request) |
| [#41](https://github.com/b00t0x/WhateverXe/issues/41) | open | 1 | ADL-S UHD 770: native HDMI 300MHz timing limit blocks 4K60 / HiDPI60; opt-in fix tested on Tahoe 25G229 |
| [#40](https://github.com/b00t0x/WhateverXe/issues/40) | open | 5 | ADL-S UHD 770 (4680), Tahoe 26.7: BCS hang followed by submitToRing work queue panic during Metal blit (WEX 0.7.0 / Graphics 0.4.0) |
| [#39](https://github.com/b00t0x/WhateverXe/issues/39) | open | 0 | Raptor Lake-H 8086:A7A0 / Tahoe 26.7.2: Display13 bootstrap never runs, stays on IONDRVFramebuffer (15 MB, no Metal) |
| [#38](https://github.com/b00t0x/WhateverXe/issues/38) | open | 6 | Display 13 mobile fixes on separate branches: eDP, aperture, scaled modes, sleep, USB-C |
| [#37](https://github.com/b00t0x/WhateverXe/issues/37) | open | 12 | Tiger Lake-H35 96 EU (9A49): internal eDP 1920x1080@144 Hz stays black — "Phase 2 of link training failed" (HBR2 x4), accelerator and framebuffer start fine |
| [#36](https://github.com/b00t0x/WhateverXe/issues/36) | closed | 1 | Graphics Metal driver: stencil read through X32_Stencil8 view is wrong (white blocks in 3D on ADL-S/RPL-HX); workaround on a branch |
| [#35](https://github.com/b00t0x/WhateverXe/issues/35) | open | 1 | ADL-P 0x46A3 internal eDP (MSI Katana GF76 12UD): three blockers in 0.7.0 - VBT duplicate child, eDP port mode 0 at boot handoff, cold CDCLK start - 3-line patch tested |
| [#34](https://github.com/b00t0x/WhateverXe/issues/34) | open | 1 | Alder Lake-H / i5-12500H] Hard freeze on internal 144Hz eDP after Play13 / GPU data access read |
| [#33](https://github.com/b00t0x/WhateverXe/issues/33) | closed | 0 | Feature Request: Raptor Lake-U display-clock support (i5-1335U / PCI ID 0xA7A1) |
| [#32](https://github.com/b00t0x/WhateverXe/issues/32) | open | 3 | Alder Lake-H 48EU (0x46A3) on Sequoia 15.8.2: internal eDP stays on .Display_boot (no Metal); USB-C DP at boot blocks preflight (bootDDI=0xFFFFFFFF) |
| [#31](https://github.com/b00t0x/WhateverXe/issues/31) | open | 7 | ADL-S/RPL-HX laptops: duplicate VBT child, unsupported firmware CDCLK, backlight fallback (fixes on a branch) |
| [#30](https://github.com/b00t0x/WhateverXe/issues/30) | open | 5 | TGL-H35 (i5-11300H): Metal works after 6-bank + DVMT + release-skip fixes, but display bring-up fails (eDP AUX timeout, FB0 not enabled) |
| [#29](https://github.com/b00t0x/WhateverXe/issues/29) | open | 1 | ADL-P (46A6): VBT Status::Conflict + two internal+DP records block Display13 |
| [#28](https://github.com/b00t0x/WhateverXe/issues/28) | open | 0 | Help with i9-13900H Raptor Lake-P deviceID（0XA720）Vram: 15Mb didn't work |
| [#27](https://github.com/b00t0x/WhateverXe/issues/27) | closed | 2 | New update causes Metal support to be unavailable (0.7.0) |
| [#26](https://github.com/b00t0x/WhateverXe/issues/26) | open | 0 | Built in Screenshot app on Sonoma keeps crashing upon trying to record a video |
| [#25](https://github.com/b00t0x/WhateverXe/issues/25) | open | 0 | Alder Lake-N (8086:46D4): Geekbench 5 Metal hard-hangs GPU in Gaussian Blur (CCS stuck, all sampler units not-done) → reset storm → WindowServer watchdog panic — WEX 0.7.0 + Graphics 0.4.0 |
| [#24](https://github.com/b00t0x/WhateverXe/issues/24) | closed | 1 | 0.7.0: Tiger Lake GT2 gate rejects i5-1145G7 (0x9A49) with 80 EU / 5 DSS / 6 L3 banks, so no Metal (0.6.1 accelerated) |
| [#23](https://github.com/b00t0x/WhateverXe/issues/23) | open | 5 | Graphics 0.4.0 / 24H232 / 0x9A49: VA +0x1336f3 crash, App Store GPU hang, AppleGVACore assert; TV fullscreen after nogva |
| [#22](https://github.com/b00t0x/WhateverXe/issues/22) | open | 1 | ADL-P 46A6 2880x1800 eDP (Yoga Slim 7 Pro 14IAP7): six fixes for working Metal, brightness and display sleep/wake |
| [#21](https://github.com/b00t0x/WhateverXe/issues/21) | open | 3 | Tiger Lake-U internal eDP: "Invalid bit rate 0x0" → link training phase 1 fails, panel stays black (Dell Latitude 7420 2-in-1, 96 EU) |
| [#20](https://github.com/b00t0x/WhateverXe/issues/20) | open | 6 | Alder Lake-H i5-12500H (80EU) on Tahoe:  FB-only, no Metal acceleration, 19MB VRAM |
| [#19](https://github.com/b00t0x/WhateverXe/issues/19) | closed | 0 | [Bug] UHD 770 (ADL-S, 4690) on Sequoia 15.8.2: boots but stuck at 7MB VRAM, no acceleration, WhateverXe 0.7.0 |
| [#18](https://github.com/b00t0x/WhateverXe/issues/18) | open | 0 | RPL-P (0xA7A0) internal eDP rejected: TRANS_DDI_FUNC_CTL2 bit 3 set |
| [#17](https://github.com/b00t0x/WhateverXe/issues/17) | closed | 0 | [recovery] Sequoia is missing from the single-pass hang-recovery allowlist: recoveryRequested covers Big Sur and Tahoe only |
| [#16](https://github.com/b00t0x/WhateverXe/issues/16) | open | 2 | [ADL-HX 4688] Internal eDP on the ADL-S backend: brightness stuck at firmware duty, black screen after display sleep |
| [#15](https://github.com/b00t0x/WhateverXe/issues/15) | closed | 2 | i5-11260H (Tiger Lake GT1 0x9A68) Stuck at system booting |
| [#14](https://github.com/b00t0x/WhateverXe/issues/14) | open | 2 | Alder Lake-P iGPU 0x46A0 + internal eDP: native preflight blocked (bootDDI=0xFFFFFFFF), no framebuffer/Metal on Tahoe 26.7.1 |
| [#13](https://github.com/b00t0x/WhateverXe/issues/13) | open | 13 | ADL-H 46A6 internal eDP: Display13 bootstrap rejected, linearPlan = InvalidDPSource (FB never attaches, IONDRVFramebuffer stays) |
| [#12](https://github.com/b00t0x/WhateverXe/issues/12) | open | 0 | kernel load after black screen |
| [#11](https://github.com/b00t0x/WhateverXe/issues/11) | open | 16 | TGL-H GT1 (9A60): boot hang on GPU_TICKS (0x2910) read; opt-in -wex-skip-gputicks workaround |
| [#10](https://github.com/b00t0x/WhateverXe/issues/10) | closed | 29 | TGL 80EU with 6 L3 banks rejected by decodeTGLGT2 - accelerator never probes, no Metal |
| [#9](https://github.com/b00t0x/WhateverXe/issues/9) | open | 0 | Request for Intel Rocket Lake-S (UHD 750) Support |

## Commits

| Commit | Data | Assunto |
|---|---|---|
| [9092eb48c4](https://github.com/b00t0x/WhateverXe/commit/9092eb48c4865df1136d5f472339ae5c8c735e5c) | 2026-12-01 | Merge pull request #270: Release 0.8.7: heap depth, queue progress and native video fixes |
| [a8596063d6](https://github.com/b00t0x/WhateverXe/commit/a8596063d651517a90abe78b4325ea077c36a5d3) | 2026-12-01 | Clarify low-latency H.264 hardware coverage |
| [7748165a6a](https://github.com/b00t0x/WhateverXe/commit/7748165a6aebea38b7c02496a0698baf25bf7316) | 2026-11-29 | Prepare 0.8.7 release metadata and known limits |
| [9805a66def](https://github.com/b00t0x/WhateverXe/commit/9805a66defbf4dfc58422f828c1d222217ac9f97) | 2026-11-28 | Scope VDEnc finalization to the native Media context |
| [a64cb30b20](https://github.com/b00t0x/WhateverXe/commit/a64cb30b202a567755c15445794128325dd30db6) | 2026-11-27 | Adapt legacy AVC VDEnc commands and status reads for Gen12 |
| [3ec0fe48f0](https://github.com/b00t0x/WhateverXe/commit/3ec0fe48f0a8042ea2a5b51b801d9e5e126cc0ac) | 2026-11-27 | Remove temporary scheduler wait telemetry after validation |
| [15488e2873](https://github.com/b00t0x/WhateverXe/commit/15488e28739090c58ef395be5e55bb9c384f4ce5) | 2026-11-27 | Validate scheduler Mach imports through kernel collection stubs |
| [ffd64701c0](https://github.com/b00t0x/WhateverXe/commit/ffd64701c03ef93aa599d70d36b204067c379ff7) | 2026-11-27 | Qualify scheduler sleep calls after native branch relocation |
| [3dff3cdcbb](https://github.com/b00t0x/WhateverXe/commit/3dff3cdcbba3ae649742554fffc61516bd7bde86) | 2026-11-27 | Preserve scheduler backpressure while dependent GPU work advances |
| [c2011e4549](https://github.com/b00t0x/WhateverXe/commit/c2011e454900937400e571bd4f42dca6df74d2a7) | 2026-11-27 | Validate texture-copy registration against pinned donor images |
| [c3efafc4f3](https://github.com/b00t0x/WhateverXe/commit/c3efafc4f306341f81bfe5ae4a3f2079ed5c6a3d) | 2026-11-27 | Submit deferred rendering before native texture-copy decoding |
| [9d6e67158d](https://github.com/b00t0x/WhateverXe/commit/9d6e67158d24cac57c41a8f5e1c8c16dbe70485e) | 2026-11-27 | Skip absent TGL panel AUX on explicit no-eDP wiring |
| [ac070caa9f](https://github.com/b00t0x/WhateverXe/commit/ac070caa9f9828c2b717ce3b41169e5157032937) | 2026-11-26 | Fix selected heap texture depth resolve checks |
| [88c489522c](https://github.com/b00t0x/WhateverXe/commit/88c489522c0637a40f01aec36ec67bda84043f95) | 2026-11-26 | Reconcile the development baseline with release 0.8.6 |
| [30f6604585](https://github.com/b00t0x/WhateverXe/commit/30f6604585988a80a6cc5e469f17c8b4da1a27d2) | 2026-11-26 | Clarify the user-visible changes in 0.8.6 |
| [5a20ed29c1](https://github.com/b00t0x/WhateverXe/commit/5a20ed29c156cc76c0020d11f1d40803ae897b92) | 2026-11-26 | Release WhateverXe 0.8.6 (#231) |
| [747e777d7d](https://github.com/b00t0x/WhateverXe/commit/747e777d7d540bdbf0f1546a525640adb80e57b4) | 2026-11-26 | Release WhateverXe 0.8.6 |
| [172cdc21c2](https://github.com/b00t0x/WhateverXe/commit/172cdc21c2be668e5b48108164f7b0bcdf9f3226) | 2026-11-26 | Derive Display13 RGB pipe output depth independently of dithering |
| [98ae174ea8](https://github.com/b00t0x/WhateverXe/commit/98ae174ea8ba0a25349f926bf3d423bedd3ea285) | 2026-11-26 | Normalize 12-bit RGB pipe depth before native mode comparison |
| [1d7c07210c](https://github.com/b00t0x/WhateverXe/commit/1d7c07210c1f6b816f065a60c56a1f2af74d0846) | 2026-11-26 | Translate native 12-bpc RGB plans to the active display backend |
| [8845b2cc2f](https://github.com/b00t0x/WhateverXe/commit/8845b2cc2fa936ec7561b199850256cc4572eb0c) | 2026-11-26 | Derive full-mode RGB notification before reading retained display state |
| [c1eb054cde](https://github.com/b00t0x/WhateverXe/commit/c1eb054cde45ef9a66afb203d1237363d5186171) | 2026-11-26 | Keep native full-mode plans coherent when retained RGB updates fail |
| [a5a8145cc6](https://github.com/b00t0x/WhateverXe/commit/a5a8145cc673d9c886bd2c9745468c0497db1004) | 2026-11-26 | Restore retained display resources and RGB depth across Xe display backends |
| [93376f6c40](https://github.com/b00t0x/WhateverXe/commit/93376f6c404e0dc5da6430ff1e482344a0791ddd) | 2026-11-26 | Pair Tiger Lake display retention with native HWDC6 reference transitions |
| [d910a9c17d](https://github.com/b00t0x/WhateverXe/commit/d910a9c17d2f0e09e1af81dc537477b55d77a799) | 2026-11-26 | Require firmware readiness before resuming the display PLL |
| [62da0ddc32](https://github.com/b00t0x/WhateverXe/commit/62da0ddc32bd0d2668389aaa6bd0dbc39fd5b563) | 2026-11-26 | Bound display PLL relock on Tiger Lake wake |
| [4aca049d55](https://github.com/b00t0x/WhateverXe/commit/4aca049d55ce02d71145ea5fc0b0484f8bc0109e) | 2026-11-26 | Restore Tiger Lake display clocks and buffers after DC6 |
| [44fd55553e](https://github.com/b00t0x/WhateverXe/commit/44fd55553e17f8026be04833c9d7a590038711ce) | 2026-11-25 | Register the eDP handoff option in the boot argument inventory |
| [d5812d320a](https://github.com/b00t0x/WhateverXe/commit/d5812d320a3e701b3d02a6955267d0b429d1717c) | 2026-11-25 | Keep native eDP depth selection unless boot handoff is requested |
| [1bfd412111](https://github.com/b00t0x/WhateverXe/commit/1bfd41211100d5f9450797b14ed6f20e87043df2) | 2026-11-25 | Use the selected receiver capability interval for DP link training |
| [b9dc4c3bc4](https://github.com/b00t0x/WhateverXe/commit/b9dc4c3bc40b59a0250f86a705757b3cc8597bb2) | 2026-11-25 | Prepare video IRQ retry delivery before taking over the native interrupt banks |
| [a386ec537b](https://github.com/b00t0x/WhateverXe/commit/a386ec537b2cf5693e9a8334d6de68a8927e99ae) | 2026-11-25 | Retain a validated firmware eDP link during the initial Tiger Lake modeset |
| [0da909e00e](https://github.com/b00t0x/WhateverXe/commit/0da909e00e74438cd68c899c2337cad7c53df3ae) | 2026-11-25 | Keep RGB depth signaling coherent on retained Tiger Lake eDP links |
| [1105512464](https://github.com/b00t0x/WhateverXe/commit/110551246423d45e0d33ee1dc08ac2ce076e9af1) | 2026-11-24 | Reconcile the development baseline with release 0.8.5 |
| [d965747f88](https://github.com/b00t0x/WhateverXe/commit/d965747f8814cd1eed381e1b50b96a6a0e2d074a) | 2026-11-24 | Release WhateverXe 0.8.5 (#205) |
| [4d1ad12446](https://github.com/b00t0x/WhateverXe/commit/4d1ad12446e044a58aeff4b829f6d72c8c01d759) | 2026-11-24 | Clarify which component to update for Safari video decoding |
| [a8779bbd84](https://github.com/b00t0x/WhateverXe/commit/a8779bbd84b029c34da1cc9208fbb34da1c36eb2) | 2026-11-24 | Prepare WhateverXe 0.8.5 |
| [cf20cc64fa](https://github.com/b00t0x/WhateverXe/commit/cf20cc64fa6a96a6a18e0e02fd44f9d900bc38cf) | 2026-11-24 | Preserve qualified firmware CMTG on internal eDP handoff and retraining |
| [bb7fad971a](https://github.com/b00t0x/WhateverXe/commit/bb7fad971a3ff2b9932157586c633e2565912127) | 2026-11-24 | Preserve qualified firmware CMTG on internal eDP handoff and retraining |
| [b103feeec1](https://github.com/b00t0x/WhateverXe/commit/b103feeec1db632d32b7f79a7ea2d608fb024c52) | 2026-11-24 | Allow the packaged VA pixel-transfer dependency in WebKit GPU |
| [24b63479f6](https://github.com/b00t0x/WhateverXe/commit/24b63479f657c9902b7676daec4f07ea46170ce5) | 2026-11-24 | Allow the packaged VA pixel-transfer dependency in WebKit GPU |
| [4939720648](https://github.com/b00t0x/WhateverXe/commit/493972064866030d9442919ee3947c32a23d59a4) | 2026-11-23 | Merge pull request #198: WhateverXe 0.8.4 |
| [be99911fa9](https://github.com/b00t0x/WhateverXe/commit/be99911fa95a55fe9a63f6ed3859bf6eefbc420e) | 2026-11-23 | Pair 0.8.4 with the Graphics update |
| [c9f73b7726](https://github.com/b00t0x/WhateverXe/commit/c9f73b772689308841b43547ad56dee873ea75ca) | 2026-11-23 | Describe the laptop acceleration fix without listing CPU families |
| [68c993e9bc](https://github.com/b00t0x/WhateverXe/commit/68c993e9bc3affae0dd09ffe18cf3e76c9ff9ed1) | 2026-11-23 | Include affected Raptor Lake laptops in 0.8.4 release notes |
| [8775b55590](https://github.com/b00t0x/WhateverXe/commit/8775b55590e741a3dbd102b0c1283e77e10905f6) | 2026-11-23 | Describe the acceleration fix by its visible symptoms |
| [271d8852ba](https://github.com/b00t0x/WhateverXe/commit/271d8852bafbd57326107a69d190c282a6c0258b) | 2026-11-23 | Fix mobile Xe-LP acceleration and display startup for 0.8.4 |
| [6a67e43bad](https://github.com/b00t0x/WhateverXe/commit/6a67e43bad5801ee3ba2a9418bf04060acf38a2b) | 2026-11-23 | Share physical VCS selection across mobile Xe-LP GPUs |
| [3d37e9601a](https://github.com/b00t0x/WhateverXe/commit/3d37e9601ac874c71a212f67c483f38188cbc262) | 2026-11-22 | Keep synchronous user fence waits and accounting in native IOAccel |
| [dc720b69eb](https://github.com/b00t0x/WhateverXe/commit/dc720b69ebb39f889a3b2c5d3d3175c2bcf292e3) | 2026-11-21 | Restore the video IRQ retry timer on rebind and close bank admission on stop |
| [acbeca9bff](https://github.com/b00t0x/WhateverXe/commit/acbeca9bff52f8d1abd35c3a0c5e32e3df2d4e66) | 2026-11-21 | Verify native timeout channel ownership before domain reset |
| [a3f105f993](https://github.com/b00t0x/WhateverXe/commit/a3f105f993428ae7221de1c19374c5afe559b16a) | 2026-11-21 | Exercise native recovery submission before testing fence delivery |
| [6e7b0c71aa](https://github.com/b00t0x/WhateverXe/commit/6e7b0c71aa44ac014ae83f581ae1b8fbddc02ad5) | 2026-11-21 | Drive blocked success control from the native stamp emitter |
| [a76c8e23c0](https://github.com/b00t0x/WhateverXe/commit/a76c8e23c0a10e03415454bbbb095b4795307162) | 2026-11-21 | Preserve native observed cache during successful fence waits |
| [e97c28b3b3](https://github.com/b00t0x/WhateverXe/commit/e97c28b3b3736b66938ed80a18f8791d4ec190b4) | 2026-11-21 | Bound reset domain polling and stalled user fence waits |
| [b01c9ba1a7](https://github.com/b00t0x/WhateverXe/commit/b01c9ba1a785d316a3a2ba22e8e81b1dec06b9d0) | 2026-11-21 | Keep bank0 replay notifications distinct from video CSB events |
| [f7dce37a36](https://github.com/b00t0x/WhateverXe/commit/f7dce37a365aa8e740c969fc8da8c210b61997cd) | 2026-11-21 | Qualify foreign IRQ consumers against native engine enumeration |
| [a888df6090](https://github.com/b00t0x/WhateverXe/commit/a888df6090fc6efbd08f82b7b4949491598d8c22) | 2026-11-21 | Keep IRQ retry lifecycle off the native accelerator workloop gate |
| [3b1f4fe382](https://github.com/b00t0x/WhateverXe/commit/3b1f4fe382d37ccee4030c9ac8665bd4006a9270) | 2026-11-21 | Contain shared video IRQ faults with bounded deferred identity ownership |
| [88557a8fb8](https://github.com/b00t0x/WhateverXe/commit/88557a8fb85171ac98a9fcd2b462affeb5fd1d4e) | 2026-11-21 | Keep non-DSC replay controls consistent with native capabilities |
| [9693b52bc3](https://github.com/b00t0x/WhateverXe/commit/9693b52bc30c634ed239345c2b0e956445ca4a18) | 2026-11-21 | Preserve boot-panel DSC responsibility across link loss |
| [43e0296856](https://github.com/b00t0x/WhateverXe/commit/43e0296856c8b3e39dca3968829eb1eb96531a36) | 2026-11-20 | Exercise the VCS interrupt installer before native event dispatch |
| [714aa57de0](https://github.com/b00t0x/WhateverXe/commit/714aa57de08595398ef772d82eda4d3bccc089ca) | 2026-11-20 | Acknowledge each pending physical VCS identity before selecting another engine |
| [dad5cbd0f3](https://github.com/b00t0x/WhateverXe/commit/dad5cbd0f32630ece283e808a3e77dc02148e830) | 2026-11-20 | Exercise GT forcewake readout and render gate in media submission replay |
| [2c4819401a](https://github.com/b00t0x/WhateverXe/commit/2c4819401a8831489d1f20b8f85bf3d20b78f22d) | 2026-11-20 | Route primary ADL-P media contexts to the fused physical VCS instance |
| [c4356f4520](https://github.com/b00t0x/WhateverXe/commit/c4356f45204de15d9b1af98454630806bb5ee341) | 2026-11-20 | Replay native eDP modeset failure through port and clock release |
| [306a5e599b](https://github.com/b00t0x/WhateverXe/commit/306a5e599b94a4360983507c753bcd3888e51cf9) | 2026-11-20 | Replay Display13 panel light-up after a failed GOP DSC handoff |
| [6c4b931791](https://github.com/b00t0x/WhateverXe/commit/6c4b931791b6a5f3120b14b802db4e8837bcc039) | 2026-11-20 | Resolve inherited eDP sink decompression before retraining |
| [24722bc4d9](https://github.com/b00t0x/WhateverXe/commit/24722bc4d94aaaf35a3c0a97d4b2cfc22521179e) | 2026-11-19 | Exercise native fastset when receiver state cannot be read |
| [d0e88ec44f](https://github.com/b00t0x/WhateverXe/commit/d0e88ec44f75ae8d893b3ac382bd994677c903f3) | 2026-11-19 | Replay stolen slot return with a retained aperture descriptor |
| [79d3244cbb](https://github.com/b00t0x/WhateverXe/commit/79d3244cbb62be8f11cb5a5fadba0c2032279bfa) | 2026-11-19 | Bind GOP link and linear scanout to their live owners |
| [da83b28d30](https://github.com/b00t0x/WhateverXe/commit/da83b28d302545d6f5832cb58af8c2b71d712b88) | 2026-11-19 | Separate Display13 startup from per-port readiness |
| [f26a36880c](https://github.com/b00t0x/WhateverXe/commit/f26a36880c49ea1063393d943527808c0f38feca) | 2026-11-17 | Merge pull request #160: WhateverXe 0.8.3 |
| [d3a1c683cd](https://github.com/b00t0x/WhateverXe/commit/d3a1c683cd34238fc83b91eebdcea32d5b8a6354) | 2026-11-17 | Keep 0.8.3 release notes focused on WEX changes |
| [f8fa2f509f](https://github.com/b00t0x/WhateverXe/commit/f8fa2f509fe9d7346669dd31d42b2b78ffe28a37) | 2026-11-17 | Clarify AMFIAnchor and OCLP installation |
| [942115941c](https://github.com/b00t0x/WhateverXe/commit/942115941ca0ebbbe565c5842e2716afcc04bcc1) | 2026-11-17 | Prepare WhateverXe 0.8.3 and document AMFIAnchor |
| [a760a78b08](https://github.com/b00t0x/WhateverXe/commit/a760a78b0814eea9c0a1f0b62cb629601fc312f6) | 2026-11-16 | Complete successful Blit recovery with one native stamp |
| [61390bdac0](https://github.com/b00t0x/WhateverXe/commit/61390bdac0546c19d8f0e27f18c2127de45f787f) | 2026-11-13 | Verify eDP hooks leave unrelated display paths untouched |
| [e6278744e7](https://github.com/b00t0x/WhateverXe/commit/e6278744e78a45afbc73a4822a52864646144060) | 2026-11-13 | Cover shared resume peers and production panel installation regressions |
| [c41825103a](https://github.com/b00t0x/WhateverXe/commit/c41825103a88bc9ea15bc7d286edb9b34e2e6f2f) | 2026-11-13 | Allow IRQ resume while unused peer wells remain off |
| [aee5f8a9cf](https://github.com/b00t0x/WhateverXe/commit/aee5f8a9cf2d1df6cf33944279fe0fb7438cecad) | 2026-11-13 | Restore Display13 IRQ and GGTT state and add VESA AUX brightness |
| [77be09f5a8](https://github.com/b00t0x/WhateverXe/commit/77be09f5a8c01765feacbcae0977f223ce56b872) | 2026-11-13 | Resolve firmware panel identity and preserve initial panel lifecycle |
| [f49ff77ad3](https://github.com/b00t0x/WhateverXe/commit/f49ff77ad31fa6e522c3da70ca1bac441f1ab2ec) | 2026-11-13 | Fix Display13 eDP boot handoff and cold initialization |
| [2bad71718c](https://github.com/b00t0x/WhateverXe/commit/2bad71718c6b4f9887e2a504a19a24c3593ea1db) | 2026-11-13 | Merge pull request #119: Consolidate WEX 0.8.2 release notes |
| [2b78fca4f8](https://github.com/b00t0x/WhateverXe/commit/2b78fca4f8997a1c37340f846cf3fa88b50a4c62) | 2026-11-13 | Consolidate 0.8.1 changes into 0.8.2 release notes |
| [4512191b96](https://github.com/b00t0x/WhateverXe/commit/4512191b9643e2391431fbd9639305b61568ee32) | 2026-11-12 | Prepare WhateverXe 0.8.2 emergency release |
| [37580ea572](https://github.com/b00t0x/WhateverXe/commit/37580ea572c8858c3a584aea9a58e9c60f102ca9) | 2026-11-12 | Preserve firmware wiring before deferred graphics activation |
| [e4510590b6](https://github.com/b00t0x/WhateverXe/commit/e4510590b604a62be637a500fb7252f227853302) | 2026-11-12 | Merge pull request #108: WhateverXe 0.8.1 |
| [ae14c4657a](https://github.com/b00t0x/WhateverXe/commit/ae14c4657a3f7e59352e779462e3da9710fc5360) | 2026-11-12 | Trim README and update 0.8.1 notes |
| [5e3005d463](https://github.com/b00t0x/WhateverXe/commit/5e3005d4635503f96d5569fec99eb0a451fa3d12) | 2026-11-12 | Prepare WhateverXe 0.8.1 |
| [8c70482435](https://github.com/b00t0x/WhateverXe/commit/8c704824358cd45a467c8325f2f01e50b852eb28) | 2026-11-09 | Allow RGB10 framebuffer depth on MIPI DSI panels |
| [ceb7bae340](https://github.com/b00t0x/WhateverXe/commit/ceb7bae3401979ae189919e6809d0c9117167311) | 2026-11-08 | Preserve firmware graphics when either WEX component is absent |
| [d0afdb6f3f](https://github.com/b00t0x/WhateverXe/commit/d0afdb6f3f0cda5a9c6a6cdcc86da9e6c0c6e21f) | 2026-11-08 | test: enforce Compat operation and producer contracts |
| [a82d9c1991](https://github.com/b00t0x/WhateverXe/commit/a82d9c199129f20c2fa14b773c8be654fbb0f810) | 2026-11-07 | docs: define shared next-release development base |
| [d0fa1da24a](https://github.com/b00t0x/WhateverXe/commit/d0fa1da24abd1a2e6b7b6b82bcdbb1331f3de82d) | 2026-11-07 | docs: require contract-based test maintenance |
| [2976a89f41](https://github.com/b00t0x/WhateverXe/commit/2976a89f41f28a22576cd4f1ae146efc1952d508) | 2026-11-07 | test: enforce independent admission and wake contracts |
| [db438fdf4d](https://github.com/b00t0x/WhateverXe/commit/db438fdf4d5fe903f5dfbc65537ed3884e2ea980) | 2026-11-07 | Merge pull request #45: WEX 0.8.0 |
| [6f4490657c](https://github.com/b00t0x/WhateverXe/commit/6f4490657cc537eef98c5910b1a96e832bf3ac69) | 2026-11-07 | Distinguish sleep implementation from tested DSI configurations |
| [f35953e3b6](https://github.com/b00t0x/WhateverXe/commit/f35953e3b60f65736f3d9159b669d332a3c4b902) | 2026-11-07 | Separate sleep test coverage from support scope in release notes |
| [0a622246e5](https://github.com/b00t0x/WhateverXe/commit/0a622246e57ed363126d7584e60836cdc151e0b8) | 2026-11-07 | Identify regression versions and generalize release notes |
| [e677abddcf](https://github.com/b00t0x/WhateverXe/commit/e677abddcf7429d994306c0cb5671545fa8d48ca) | 2026-11-07 | Document the graphics initialization regressions fixed in 0.8.0 |
| [38bc8b5abd](https://github.com/b00t0x/WhateverXe/commit/38bc8b5abd944fdc7656ecfb2eb6390e117d1519) | 2026-11-07 | Describe the Tiger Lake fix at user-facing release scope |
| [150582948e](https://github.com/b00t0x/WhateverXe/commit/150582948e01cbb70b7bf6e473169767cc9a2643) | 2026-11-07 | fix: remove arbitrary loaded dependency lookup limit |
| [3b83c7898c](https://github.com/b00t0x/WhateverXe/commit/3b83c7898cc0895fae844cc97781712bb0237884) | 2026-11-07 | fix: resolve loaded host dependencies before native donor startup |
| [7d455f1719](https://github.com/b00t0x/WhateverXe/commit/7d455f17195ffabce9fca942caa988be98ddcfce) | 2026-11-07 | fix: scope Compat notification wait to framebuffer |
| [7771c35475](https://github.com/b00t0x/WhateverXe/commit/7771c35475556697e9d7ff8db013b88647aa6e6b) | 2026-11-06 | test: compare released ABI3 field layout and enum values |
| [4bd55b375a](https://github.com/b00t0x/WhateverXe/commit/4bd55b375aff9821ab12093fe3dffad46377b76c) | 2026-11-06 | test: execute production legacy HPD admission in native replay |
| [e7de048180](https://github.com/b00t0x/WhateverXe/commit/e7de0481802b0656c5991c51f6369265debf89c5) | 2026-11-06 | test: replay released topology through current HDMI callers |
| [a11dcabd54](https://github.com/b00t0x/WhateverXe/commit/a11dcabd5479b5c01981f4254e5b183d68fe54f8) | 2026-11-06 | Cover desktop Combo coordinates in released ABI replay |
| [9ba5f8865e](https://github.com/b00t0x/WhateverXe/commit/9ba5f8865eb67159c0219536a44228fdbc7aaa0b) | 2026-11-06 | Preserve released admission and resolve Compat before donor setup |
| [fe9240022d](https://github.com/b00t0x/WhateverXe/commit/fe9240022dc5ca693dcb8d46b5d47132607b2272) | 2026-11-06 | Qualify Tiger Lake EU and L3 capacities independently |
| [d98bf01686](https://github.com/b00t0x/WhateverXe/commit/d98bf016868af7fee11c3521ef7aec061ac49f66) | 2026-11-06 | Keep tested GPU family list consistent |
| [20b8ae5c70](https://github.com/b00t0x/WhateverXe/commit/20b8ae5c705e12a54d418df03d3665efc874dac6) | 2026-11-06 | Prepare WEX 0.8.0 with Raptor Lake-U and experimental sleep support |
| [322b0cc5e7](https://github.com/b00t0x/WhateverXe/commit/322b0cc5e7015cfc9fd49d534550bba637263f8c) | 2026-11-06 | Balance per-framebuffer sleep preparation across partial DarkWake |
| [dec6d5c150](https://github.com/b00t0x/WhateverXe/commit/dec6d5c150882faf92c7f675d7bef47ee693c427) | 2026-11-06 | Accept shared KC imports and scope host checks to their consumers |
| [43a5fb09cf](https://github.com/b00t0x/WhateverXe/commit/43a5fb09cf96d7b71e40649021f9b877251e0892) | 2026-11-05 | Resolve host patch sites independently of build and code placement |
| [5d06b71420](https://github.com/b00t0x/WhateverXe/commit/5d06b71420eacb3a118d2569f0f9143be70d84e2) | 2026-11-04 | Preserve native ownership of system wake notifications |
| [e71a706fa9](https://github.com/b00t0x/WhateverXe/commit/e71a706fa91f404515824bd6a13958c179c42d66) | 2026-11-04 | Pair DSI power-off and power-on subscriber notifications |
| [1c68d52218](https://github.com/b00t0x/WhateverXe/commit/1c68d52218081b88c9965f1453c4d810c70b071e) | 2026-11-04 | Fix native queue observer entry signature |
| [1dac6191e0](https://github.com/b00t0x/WhateverXe/commit/1dac6191e0223116cb2691610a3040014455a793) | 2026-11-04 | Observe per-framebuffer display transaction queue drains |
| [f80842f237](https://github.com/b00t0x/WhateverXe/commit/f80842f237dca495f26dc66dd59950bf33025b3b) | 2026-11-04 | Unify Display13 shared sleep and wake ownership |
| [beab0f722a](https://github.com/b00t0x/WhateverXe/commit/beab0f722a84f9af95b3e46108ed7e2619f990ed) | 2026-11-04 | Restore retained DSI state after native global power wake |
| [01d6031dd2](https://github.com/b00t0x/WhateverXe/commit/01d6031dd24f154328e3621f3719c892dee4901e) | 2026-11-04 | Park idle HPD interrupts before full display power suspend |
| [503e387b23](https://github.com/b00t0x/WhateverXe/commit/503e387b23132f3d3b09bb4f851922a6071d6ce0) | 2026-11-04 | Observe peer framebuffer mode power and bounded flip outcomes |
| [ebe3fd2722](https://github.com/b00t0x/WhateverXe/commit/ebe3fd2722a05ac12bc006205850bdf8d3558386) | 2026-11-04 | Allow gated native SW callback to release its stopped pipe well |
| [44c5abb3dd](https://github.com/b00t0x/WhateverXe/commit/44c5abb3dd97bc010ecb4de09a50a5cfd9a5bc21) | 2026-11-04 | Restore DDB through real MMIO adapter with retained fetch credits |
| [ecd95d423e](https://github.com/b00t0x/WhateverXe/commit/ecd95d423e64981d721ef9b8c144acc671ac9925) | 2026-11-04 | Restore retained peer DDB allocations after display power loss |
| [8a16aae3ca](https://github.com/b00t0x/WhateverXe/commit/8a16aae3ca0f76abcffd6c5fd62a24d080fea9ae) | 2026-11-04 | Restore DSI snapshots and Type-C ownership across shared display power loss |
| [ed00b51b98](https://github.com/b00t0x/WhateverXe/commit/ed00b51b9823ccfb61e27bcfd9253422c157e3d6) | 2026-11-03 | Avoid nesting display suspension on a parked DSI dark wake |
| [f289b1dcac](https://github.com/b00t0x/WhateverXe/commit/f289b1dcacc22f69970168242c320b9b9d809936) | 2026-11-03 | Program DSI video timings after cold panel initialization before scanout |
| [9529866b39](https://github.com/b00t0x/WhateverXe/commit/9529866b397d3719392a044f218d5820e1325aab) | 2026-11-03 | Select MIPI mode before restoring Combo PHY A power on DSI wake |
| [4b6c350f48](https://github.com/b00t0x/WhateverXe/commit/4b6c350f48dc40c0d6f77515c24b3791471554b5) | 2026-11-03 | Report a stalled Raptor-U DSI wake before waiting for display transactions |
| [b5f917f39e](https://github.com/b00t0x/WhateverXe/commit/b5f917f39e5cca61e2956c8e1b9ca2211b58593c) | 2026-11-03 | Restore scanout arbitration and PHY clock fields on DSI wake and retain an unconfirmed first flip |
| [b2c594b30f](https://github.com/b00t0x/WhateverXe/commit/b2c594b30fd1da3d198a9bfb0986498c49d0a751) | 2026-11-03 | Stage internal DSI system-wake restoration and notify parked framebuffer clients |
| [d76d88b308](https://github.com/b00t0x/WhateverXe/commit/d76d88b30860e2b538f4a7d7e13728524f485b84) | 2026-11-03 | Recognize native DSI modes in rotated CoreDisplay timing lists |
| [c403a9262f](https://github.com/b00t0x/WhateverXe/commit/c403a9262fb3ed014d458028d9219dc74af72f07) | 2026-11-03 | Document MiniBook X N100 60 Hz validation on Tahoe |
| [7ca22f9393](https://github.com/b00t0x/WhateverXe/commit/7ca22f9393d2467801c7354de512e39d1dfc5269) | 2026-11-03 | Derive the optional 60 Hz DSI clock for MiniBook X N100 and U300 |
| [b49eb89a76](https://github.com/b00t0x/WhateverXe/commit/b49eb89a76678ae0176871856e15fe3084507440) | 2026-11-03 | Use the bound DSI link count for CoreDisplay presentation modes |
| [ae4c04748c](https://github.com/b00t0x/WhateverXe/commit/ae4c04748c2f8e8702091996fb7c6fda729815a7) | 2026-11-03 | Drive the matching MiniBook X U300 DSI panel at an optional 60 Hz |
| [fef54f8c0e](https://github.com/b00t0x/WhateverXe/commit/fef54f8c0ee299c105562d553ac8e02245289f11) | 2026-11-03 | Adopt mirrored DSI firmware scanout with USB-C displays attached |
| [a14b141d92](https://github.com/b00t0x/WhateverXe/commit/a14b141d9274e01fdb533ed0b666820d65d30561) | 2026-11-03 | Park the adopted DSI panel on system power-off |
| [f8f7026d60](https://github.com/b00t0x/WhateverXe/commit/f8f7026d60a289f448a6e87cff0003adedb0b556) | 2026-11-02 | Park the adopted DSI panel on system restart |
| [f7550feec6](https://github.com/b00t0x/WhateverXe/commit/f7550feec6fd3859e3e1f9200b9a23476c71583a) | 2026-11-02 | Support Raptor Lake-U display clocks and DSI panel initialization |
| [d0b7fb6275](https://github.com/b00t0x/WhateverXe/commit/d0b7fb6275ca51fde088fa7e91595462bd457ec9) | 2026-11-02 | Merge pull request #8: WEX 0.7.0 |
| [59f11ad132](https://github.com/b00t0x/WhateverXe/commit/59f11ad132fe6c00b701d8ca19f060aaf3ad10ed) | 2026-11-02 | Add structured issue form with required environment and baseline boot check |
| [dabaf2e8c6](https://github.com/b00t0x/WhateverXe/commit/dabaf2e8c6bdd80ca16154efdb2d3ab46ea2980f) | 2026-11-02 | Use consistent Twin Lake configuration wording |
| [266fd44f64](https://github.com/b00t0x/WhateverXe/commit/266fd44f643c653be13e37abcf0f3fa0a4b0f3d6) | 2026-11-02 | Identify tested N250 graphics as Twin Lake in both readmes |
| [33cc1014e7](https://github.com/b00t0x/WhateverXe/commit/33cc1014e7d8536d92350be8175e280152ca324e) | 2026-11-02 | Restore concise GPU compatibility categories and explicit section links |
| [0d12275f8b](https://github.com/b00t0x/WhateverXe/commit/0d12275f8b14b9e43b34a41f7c5bd7dfe2e0de16) | 2026-11-02 | Keep GPU compatibility release note focused on user behavior |
| [6fdc6aa917](https://github.com/b00t0x/WhateverXe/commit/6fdc6aa917facf75e241addcec2dd0d09813261a) | 2026-11-02 | Rewrite user guides around setup essentials and tested configurations |
| [2aa06ad013](https://github.com/b00t0x/WhateverXe/commit/2aa06ad013e08f7b79779d446cdd12084b4e3dfd) | 2026-11-02 | Prepare WhateverXe 0.7.0 and clarify tested hardware support |
| [e6494d0ecd](https://github.com/b00t0x/WhateverXe/commit/e6494d0ecdc33b36b1c5ca90442f8b5f4b490c2a) | 2026-11-01 | Merge remote-tracking branch 'origin/main' into codex/integrated-servicing |
| [991f3f44bd](https://github.com/b00t0x/WhateverXe/commit/991f3f44bdf385f263611134de4f5764fb48edd4) | 2026-11-01 | Merge current display and device coverage with servicing compatibility |
| [8e5a7b96d4](https://github.com/b00t0x/WhateverXe/commit/8e5a7b96d49264b003fe9f5efaf38c02f4468e78) | 2026-11-01 | Resolve native pmap verifier and cache-mode calls by instruction contracts |
| [7e318bdd80](https://github.com/b00t0x/WhateverXe/commit/7e318bdd80f440ee0582d788011beae8059f935f) | 2026-11-01 | Validate servicing kernel call targets without layout-distance pins |
| [2a83119b7b](https://github.com/b00t0x/WhateverXe/commit/2a83119b7bc3e9f8f43f0038aa0fc9b9abd8bcc2) | 2026-11-01 | Admit remaining Tiger Lake GT2 IDs with fuse-derived URB capacity |
| [4ec53b6ff5](https://github.com/b00t0x/WhateverXe/commit/4ec53b6ff506dc3c41604916250d49347f68c02e) | 2026-11-01 | Document tested single-DIMM Alder Lake acceleration |
| [65f14e8153](https://github.com/b00t0x/WhateverXe/commit/65f14e8153c728cf8a2728a526bef792b7b22bb7) | 2026-11-01 | Accept omitted Alder and Raptor Lake mobile GPU identities |
| [47fbc27149](https://github.com/b00t0x/WhateverXe/commit/47fbc27149560f97bd04710aee0752a773107984) | 2026-11-01 | Fix DSI VBT strides and qualify compatible profiles by capabilities |
| [09825bf4a6](https://github.com/b00t0x/WhateverXe/commit/09825bf4a6031865833e8d4c70da066f19021b62) | 2026-11-01 | Prepare DSI external display clock without host trial dependency |
| [2fe2f41bd6](https://github.com/b00t0x/WhateverXe/commit/2fe2f41bd6548ef9f2ecea9d23672b7c491a7ee5) | 2026-11-01 | Support compatible DSI panel profiles and extended timings |
| [120b26bcdb](https://github.com/b00t0x/WhateverXe/commit/120b26bcdb67ed9b0180f86e212ebd4f23654fff) | 2026-11-01 | Remove temporary shutdown observers after TC validation |
| [8bc0ce6a2c](https://github.com/b00t0x/WhateverXe/commit/8bc0ce6a2c8db2b38e20e1f2d30f19d2457e7c9a) | 2026-11-01 | Share passive shutdown observation storage across kernel translation units |
| [69f7592a82](https://github.com/b00t0x/WhateverXe/commit/69f7592a8293771f6db081f8ae9013f8313d4543) | 2026-11-01 | Observe Display12 TC state across native shutdown without altering teardown |
| [f0a0fae346](https://github.com/b00t0x/WhateverXe/commit/f0a0fae346260472feaaee5ad6edaf7537dc7fbe) | 2026-11-01 | Document connected USB-C shutdown support |
| [4ffc21d5c6](https://github.com/b00t0x/WhateverXe/commit/4ffc21d5c6cd51cd270e8107133abfcb54af6d5e) | 2026-11-01 | Release idle Display13 TC ownership during system shutdown |
| [a2254a16ed](https://github.com/b00t0x/WhateverXe/commit/a2254a16ed23cc353da21ca60bf07fb37f223094) | 2026-11-01 | Observe Display13 TC state across framebuffer shutdown |
| [82faacd975](https://github.com/b00t0x/WhateverXe/commit/82faacd97529d750b5734a090536b15c3fb8b218) | 2026-10-31 | Name the synthesized DSI display MIPI DSI |
| [5bf1478fd1](https://github.com/b00t0x/WhateverXe/commit/5bf1478fd14ce8637172a67121cbae389ffd36c0) | 2026-10-31 | Remove DSI startup test patterns and initialize scanout to black |
| [73a31261a6](https://github.com/b00t0x/WhateverXe/commit/73a31261a6fc4d1030d109f80be49719b63cf216) | 2026-10-30 | refactor: organize DSI attachment code without changing dispatch |
| [837607ff98](https://github.com/b00t0x/WhateverXe/commit/837607ff98af145056488999112cc91e099ee629) | 2026-10-30 | Preserve RIP-relative sync entry and require explicit sysctl arming |
| [edd4d06fc7](https://github.com/b00t0x/WhateverXe/commit/edd4d06fc7069cc418adc827a5930c474cc4e039) | 2026-10-30 | Resolve shutdown NVRAM endpoint at explicit arm time |
| [94a6b396bd](https://github.com/b00t0x/WhateverXe/commit/94a6b396bdd23342661fb54c6fbf14bed6d804d8) | 2026-10-30 | Add opt-in persistent shutdown milestone observer for qualified Big Sur kernel |
| [0e34f3bb8e](https://github.com/b00t0x/WhateverXe/commit/0e34f3bb8ec4b76bf045549dd8a73c0dba507f66) | 2026-10-30 | Prepare cursor watermarks for the requested size before control update |
| [8e07535e07](https://github.com/b00t0x/WhateverXe/commit/8e07535e07615750cd5a8e13ec6eb59fc4d4f7d3) | 2026-10-30 | Remove arbitrary DSI mode and OS attribute restrictions |
| [509a6cc905](https://github.com/b00t0x/WhateverXe/commit/509a6cc905b4a591e3d12243c4d293cee3cffac5) | 2026-10-30 | Document Big Sur DSI and external display coexistence |
| [4f688dbb21](https://github.com/b00t0x/WhateverXe/commit/4f688dbb21a73553163d7496db75dea638beb206) | 2026-10-30 | Select fixed display pools from available aperture capacity |
| [0c08893b3b](https://github.com/b00t0x/WhateverXe/commit/0c08893b3b62b584105db49162121971b5ee61b3) | 2026-10-30 | Keep stopped peer IRQ banks while rearming display wake |
| [c502f53ddf](https://github.com/b00t0x/WhateverXe/commit/c502f53ddf70cb8d5b13fb77dfafc71b1c0d169f) | 2026-10-30 | Initialize owned empty SysMem windows regardless of residual PTE bits |
| [6bebfff536](https://github.com/b00t0x/WhateverXe/commit/6bebfff53663f1292a99cf2b08fef5998f3778f1) | 2026-10-30 | Enable owned aperture backing for native display transitions |
| [a1854b8f4b](https://github.com/b00t0x/WhateverXe/commit/a1854b8f4b2431e31f7cb416f9240431afb1d519) | 2026-10-30 | Capture DSI wake IRQ admission and bank state |
| [08fb69813c](https://github.com/b00t0x/WhateverXe/commit/08fb69813c8ce08294826be318dbb0e81e535b77) | 2026-10-30 | Preserve parked DSI clock ownership across peer output transactions |
| [b3d0419cdf](https://github.com/b00t0x/WhateverXe/commit/b3d0419cdfa95cbe603379bd1a5c27c4fd5d0b25) | 2026-10-30 | Prepare shared display clock while DSI bootstrap consumers are stopped |
| [aa867693da](https://github.com/b00t0x/WhateverXe/commit/aa867693dad69b3a8d18a295ebd024530ef50764) | 2026-10-30 | Publish consistent RGB8 depth in DSI detailed mode metadata |
| [7ab4e55711](https://github.com/b00t0x/WhateverXe/commit/7ab4e55711f87402cdda4f83ce08f2ff6c8f9a84) | 2026-10-30 | Observe pixel information on the DSI framebuffer route |
| [e8b5f57921](https://github.com/b00t0x/WhateverXe/commit/e8b5f57921bb752aa6ae802e690fde5c5eafd483) | 2026-10-30 | Trace native DSI detailed timing and source validation |
| [79642c0d70](https://github.com/b00t0x/WhateverXe/commit/79642c0d7052696a052d9806f5d1d21a9b70f317) | 2026-10-30 | Accept bounded mode metadata receipts in adapter fixture |
| [6f88501c9d](https://github.com/b00t0x/WhateverXe/commit/6f88501c9da9165978f4965febd605d3514f0f24) | 2026-10-30 | Observe DSI mode and pixel metadata returned to CoreDisplay |
| [05587deee2](https://github.com/b00t0x/WhateverXe/commit/05587deee2983e271a39c3dc221e30b4e664cfe2) | 2026-10-30 | Delegate DSI presentation requests without angle or size allowlists |
| [dad83869d8](https://github.com/b00t0x/WhateverXe/commit/dad83869d84ead1d8eae9bfec988a212fe0f0d7b) | 2026-10-30 | Use native GPU scaling for portrait DSI presentation |
| [b4038835e4](https://github.com/b00t0x/WhateverXe/commit/b4038835e48b0f9759ff3ba69c0742c291f63486) | 2026-10-30 | Expose bounded DSI presentation mode list for diagnostics |
| [c90fbb53dc](https://github.com/b00t0x/WhateverXe/commit/c90fbb53dc39198bb5a29541506ddb7fdf755e2f) | 2026-10-30 | Accept complete scaled DSI mode lists and exact panel clocks |
| [9dc2ea1cc2](https://github.com/b00t0x/WhateverXe/commit/9dc2ea1cc25d03368d87f198714c0e3d03a8c1e3) | 2026-10-30 | Expose DSI GPU presentation support during mode enumeration |
| [fd34399518](https://github.com/b00t0x/WhateverXe/commit/fd343995188ccacd4d24b8f016b14f372dcbb4ae) | 2026-10-30 | Record rejected DSI timing requests for mode admission diagnosis |
| [114f0f80dd](https://github.com/b00t0x/WhateverXe/commit/114f0f80ddf58bc17f5268351021c4c6ec3952c5) | 2026-10-30 | Support scaled GPU presentation with fixed DSI panel timing |
| [a2b3259774](https://github.com/b00t0x/WhateverXe/commit/a2b32597748d67da918dafb16a36532a633a7f93) | 2026-10-30 | Remove speculative DSI flip rectangle rewriting |
| [3447a22843](https://github.com/b00t0x/WhateverXe/commit/3447a22843b68da99cdcad3b5fce13f9890d0f89) | 2026-10-30 | Stop advertising unimplemented DSI framebuffer rotation capability |
| [18e7dcca2a](https://github.com/b00t0x/WhateverXe/commit/18e7dcca2a257981c4a0177040a9badf54530ae4) | 2026-10-30 | Keep compositor orientation separate from requested DSI timing |
| [86bb7c7330](https://github.com/b00t0x/WhateverXe/commit/86bb7c733090e3c6f73db66bdbbb7925d5a76fd9) | 2026-10-30 | Adapt DSI full-frame flip destination to physical rotation space |
| [22adb10981](https://github.com/b00t0x/WhateverXe/commit/22adb10981e5a746335f0c89a65615f7e3a9ffa9) | 2026-10-30 | Observe GPU presentation cache at DSI mode change and first latch failure |
| [832069f8e6](https://github.com/b00t0x/WhateverXe/commit/832069f8e628d489a26bc7f8861601a563c1d3f5) | 2026-10-30 | Separate pre-rotation image dimensions from DSI wire timing |
| [8c7d1c0927](https://github.com/b00t0x/WhateverXe/commit/8c7d1c0927fe8e252db6d536ed3411abc8460955) | 2026-10-30 | Carry retained DSI rotation surface into native path binding |
| [748e743da6](https://github.com/b00t0x/WhateverXe/commit/748e743da6a3674e3de8cac88b99442cba430ba4) | 2026-10-30 | Translate IOGraphics orientation into DSI presentation timing |
| [ea61308ec0](https://github.com/b00t0x/WhateverXe/commit/ea61308ec064c62c05c65103c0252149690dfe8b) | 2026-10-30 | Preserve DSI rotation requests through native GPU presentation |
| [ac23108985](https://github.com/b00t0x/WhateverXe/commit/ac23108985dfc0bd5fb0c094c61ed8820e73d64a) | 2026-10-30 | Capture display geometry on first watermark latch failure |
| [258365af39](https://github.com/b00t0x/WhateverXe/commit/258365af39906cc02fb0972565d25d4e46064e50) | 2026-10-30 | Test DSI quarter-turn geometry and logical buffer ownership |
| [b06317e4fd](https://github.com/b00t0x/WhateverXe/commit/b06317e4fdb0db8ca9ff5879004b89bf4f1e06a5) | 2026-10-30 | Declare DSI descriptor model year for native brightness controls |
| [fd2507cc47](https://github.com/b00t0x/WhateverXe/commit/fd2507cc4737e27046d835473911c6a412d16e8b) | 2026-10-30 | Observe bounded DSI attribute history for brightness UI routing |
| [33bf8e7b88](https://github.com/b00t0x/WhateverXe/commit/33bf8e7b8816bddbf69b4764c6619d97f9949316) | 2026-10-30 | Preserve DSI user backlight preference through the native save attribute |
| [ebe342ce25](https://github.com/b00t0x/WhateverXe/commit/ebe342ce2589a2d1e9605aac26b18ecc6a80331c) | 2026-10-30 | Connect DSI PWM brightness and restore deferred requests before backlight enable |
| [ce8713a522](https://github.com/b00t0x/WhateverXe/commit/ce8713a522be72fd417ab58a780fc227840e6708) | 2026-10-30 | Preserve the active native flip surface across DSI display power |
| [78e73be699](https://github.com/b00t0x/WhateverXe/commit/78e73be6999e6c00fdff54143fa65130e2627e0b) | 2026-10-30 | Add retained DSI display off and resume experiment |
| [568e4d48f0](https://github.com/b00t0x/WhateverXe/commit/568e4d48f061c46958dc28a7c9a75583e2613491) | 2026-10-30 | Route IOGraphics power-state attributes to DSI power handling |
| [b906ce0d2b](https://github.com/b00t0x/WhateverXe/commit/b906ce0d2b3aaeb41d3e080016af675cbd03a1ad) | 2026-10-30 | Connect one-way DSI panel shutdown to native power callback |
| [38ea5bf620](https://github.com/b00t0x/WhateverXe/commit/38ea5bf620ec70c658515f86d55c520572aaee75) | 2026-10-30 | Check only the defined PHY escape divider field |
| [408aa671cc](https://github.com/b00t0x/WhateverXe/commit/408aa671cc79c71ff9dc19649d683a4271e23bc5) | 2026-10-30 | Observe ULPS completion independently of its self-clearing request |
| [c72a0189bf](https://github.com/b00t0x/WhateverXe/commit/c72a0189bf0e78279e175ec75d13c1456efbb5ae) | 2026-10-30 | Rebuild the retained DSI host from the panel profile |
| [f03726ec0a](https://github.com/b00t0x/WhateverXe/commit/f03726ec0a535417aaa758b44607f216903bc4c0) | 2026-10-30 | Connect DSI panel sequences to a bounded bootstrap power cycle |
| [22f7024e56](https://github.com/b00t0x/WhateverXe/commit/22f7024e5622dcaa5975431665257c84520bb216) | 2026-10-30 | Bound active-video DSI command waits by the fixed frame period |
| [8b9d4d66b6](https://github.com/b00t0x/WhateverXe/commit/8b9d4d66b68cd991a874769346b6b4ff2ecf8cbe) | 2026-10-30 | Add an owned DSI command transport and opt-in NOP trial |
| [6a7f6e9865](https://github.com/b00t0x/WhateverXe/commit/6a7f6e9865272812e675c509dc2b842b18d4516b) | 2026-10-30 | Expose memory-only DSI IRQ counters for runtime validation |
| [5288d8516d](https://github.com/b00t0x/WhateverXe/commit/5288d8516dc973e5d190c4cae929ee26d7479075) | 2026-10-30 | Document fixed-mode DSI accelerated desktop support |
| [ec2d7f0e16](https://github.com/b00t0x/WhateverXe/commit/ec2d7f0e16b9a6d53aba21b5ea207f6707cd966e) | 2026-10-30 | Accept qualified DSI aliases across client mode list rebuilds |
| [92f95c609f](https://github.com/b00t0x/WhateverXe/commit/92f95c609fa184bded9abdd1eb6c6066d8d71a0c) | 2026-10-30 | Initialize the retained DSI pixel clock for native watermarks |
| [aebd9d9ec8](https://github.com/b00t0x/WhateverXe/commit/aebd9d9ec8aa75a1560c01e99f2506eda03aba19) | 2026-10-29 | Complete adopted DSI mode with the shared DBUF transaction |
| [9fa739d03a](https://github.com/b00t0x/WhateverXe/commit/9fa739d03aa79451f58c33f0a7fb9115920a6488) | 2026-10-29 | Bind qualified client timing IDs to the retained DSI mode |
| [26ab0f3b71](https://github.com/b00t0x/WhateverXe/commit/26ab0f3b710146725686ca8a519b3dcd6030d6dc) | 2026-10-29 | Supply profile-derived DSI EDID for standard mode enumeration |
| [84337e286f](https://github.com/b00t0x/WhateverXe/commit/84337e286f5dccb83fbe8b744606387ca61baba4) | 2026-10-29 | Publish the adopted DSI backing through the native fixed-mode path |
| [90bf2e49f5](https://github.com/b00t0x/WhateverXe/commit/90bf2e49f5ac843414a15834af7afd691d599ea7) | 2026-10-29 | Qualify native fixed-mode geometry before DSI backing publication |
| [6569b767bd](https://github.com/b00t0x/WhateverXe/commit/6569b767bd1c8a31a040f92a04f88ec19d57d105) | 2026-10-29 | Keep an unpublished DSI aperture unavailable during private scanout |
| [08a0adae0d](https://github.com/b00t0x/WhateverXe/commit/08a0adae0dbe8e48656d14b439ddc6cd45f2d15a) | 2026-10-29 | Switch the adopted DSI stream to a retained identification surface |
| [7ae1b1a304](https://github.com/b00t0x/WhateverXe/commit/7ae1b1a30437bc768c4b3d8502b96a647bb04290) | 2026-10-29 | Prepare DSI identification images under native GPU serialization |
| [d8fab38d8b](https://github.com/b00t0x/WhateverXe/commit/d8fab38d8b0ebd7bfc755e05ec8496d6bc35852d) | 2026-10-29 | Exercise native DSI backing allocation from the first fixed mode request |
| [1f513b934c](https://github.com/b00t0x/WhateverXe/commit/1f513b934c2fe30a5c29b4168d29b8564fb6b388) | 2026-10-29 | Keep unpublished DSI apertures from faulting shared memory |
| [f915265c66](https://github.com/b00t0x/WhateverXe/commit/f915265c66f9212aa20ce4cc6f3f6fbba98b7b6e) | 2026-10-29 | Exclude DSI paths from native AUX transport admission |
| [157af19eb2](https://github.com/b00t0x/WhateverXe/commit/157af19eb2d77fbd4529b85146191803621ea029) | 2026-10-29 | Record the first native DSI AUX power caller |
| [6e325c6ac7](https://github.com/b00t0x/WhateverXe/commit/6e325c6ac7ea652809bd68aada16d5020872a9d5) | 2026-10-29 | Reject DSI DDC requests before native AUX power acquisition |
| [ce1648578f](https://github.com/b00t0x/WhateverXe/commit/ce1648578f07c1678e5ffda8cb896e08cec3d826) | 2026-10-29 | Use adopted DSI identity for online and current mode queries |
| [210576cf22](https://github.com/b00t0x/WhateverXe/commit/210576cf229c23e9708a76d12b0c16892a680289) | 2026-10-29 | Capture bounded DSI mode and client callback state |
| [0eaafa4c6f](https://github.com/b00t0x/WhateverXe/commit/0eaafa4c6f7fcbc95efb9a475ecc1a8fd8ee9e0b) | 2026-10-29 | Select explicit DSI GOP adoption and observe native mode entry |
| [97c0695f81](https://github.com/b00t0x/WhateverXe/commit/97c0695f81753cbd2ab12f03334a80de05fab438) | 2026-10-29 | Connect stopped DSI GOP path to timing and port disposal |
| [ecedbbd63c](https://github.com/b00t0x/WhateverXe/commit/ecedbbd63c5e5e60da9d01f95c197249ac949808) | 2026-10-29 | Audit DSI GOP prerequisites before external handoff |
| [d68b5ab3a2](https://github.com/b00t0x/WhateverXe/commit/d68b5ab3a207fed79ad244ee8e44cc682df4957a) | 2026-10-29 | Connect pending DSI backing to native GPU allocation and discard |
| [07091215e0](https://github.com/b00t0x/WhateverXe/commit/07091215e091bffbd844e5ffe4de16e984ea9bac) | 2026-10-29 | Validate pending DSI scanout backing without replacing GOP ownership |
| [1c4a9f684f](https://github.com/b00t0x/WhateverXe/commit/1c4a9f684f92a185ae49208825a691068ebacd09) | 2026-10-29 | Gate DSI native attributes, power transitions and stream setup for P2 |
| [f38cd76fb8](https://github.com/b00t0x/WhateverXe/commit/f38cd76fb8f50d24dadbda4a2f6d98e703c1ce67) | 2026-10-29 | Count native DSI flip and color transactions through completion |
| [6ec2d6fedc](https://github.com/b00t0x/WhateverXe/commit/6ec2d6fedc8ff311547b0def47dacf1aff356c9f) | 2026-10-29 | Reject late shared writers after DSI retirement without faulting peers |
| [8f30877b31](https://github.com/b00t0x/WhateverXe/commit/8f30877b31351d033f79dd677b5b06913ed9a431) | 2026-10-29 | Guard DSI cursor writers against host and path retirement |
| [63bc525714](https://github.com/b00t0x/WhateverXe/commit/63bc525714d25f5fe6e5bcb2b057af064482074d) | 2026-10-29 | Guard DSI public mode and native update entry points |
| [5be2b18bc2](https://github.com/b00t0x/WhateverXe/commit/5be2b18bc2c09bae674aedc9ca60e667a09e878a) | 2026-10-29 | Add DSI native path disposal after PG release |
| [ba177cf2ff](https://github.com/b00t0x/WhateverXe/commit/ba177cf2ff945184a87defa9094a7a3320da44e7) | 2026-10-29 | Retire native DSI scanout after stopped host proof |
| [1a0a46a4ba](https://github.com/b00t0x/WhateverXe/commit/1a0a46a4ba144a530cab2eb6ef92ab675ca99149) | 2026-10-29 | Retire DSI PLL and native DDI lease after quiesce |
| [f4655293d9](https://github.com/b00t0x/WhateverXe/commit/f4655293d98ed795aea50d73ec1b781c98e9c4fa) | 2026-10-29 | Connect DSI host quiesce to native IRQ ownership |
| [a8e688f562](https://github.com/b00t0x/WhateverXe/commit/a8e688f562514e0bd0bee436ee2ecc1d866316b3) | 2026-10-29 | Add bounded DSI host quiesce before IRQ and resource retirement |
| [54e3c23a20](https://github.com/b00t0x/WhateverXe/commit/54e3c23a209a0f5e30b7f5921d98486c2137a28b) | 2026-10-29 | Add fixed DSI scanout transaction with WM and live-surface proof |
| [3fd90acaf8](https://github.com/b00t0x/WhateverXe/commit/3fd90acaf8097cb628cfef3bb28a4f926a8bb81e) | 2026-10-29 | Prepare shared GGTT scanout mode before DSI resource publication |
| [b2e5ed831e](https://github.com/b00t0x/WhateverXe/commit/b2e5ed831e0d4e38f425b0b211267079431e8775) | 2026-10-29 | Guard DSI mode and disable lifecycle entry points |
| [437aac2d42](https://github.com/b00t0x/WhateverXe/commit/437aac2d42611da09b10b842e70e0c83a986697e) | 2026-10-29 | Connect DSI boot path adoption to retained fixed mode publication |
| [af42f02279](https://github.com/b00t0x/WhateverXe/commit/af42f02279ebdfcd425f958e463b42643f35394e) | 2026-10-29 | Reject invalid pipe identities before native cache fallback |
| [3cdafd2752](https://github.com/b00t0x/WhateverXe/commit/3cdafd27524fa7503848f3c78bfff94c4b60485c) | 2026-10-29 | Read DSI boot state into qualified native display caches |
| [b7b82109dc](https://github.com/b00t0x/WhateverXe/commit/b7b82109dc19b41ed6895616464018ed12a34df3) | 2026-10-29 | Recognize qualified DSI GOP in native boot pipe discovery |
| [bc307e44ec](https://github.com/b00t0x/WhateverXe/commit/bc307e44ecc393005a828ce2cc5f3235c3440cb5) | 2026-10-29 | Bind qualified DSI boot resources and transcoder-aware DBUF |
| [db30ea853e](https://github.com/b00t0x/WhateverXe/commit/db30ea853e059c58055dba74dccb6cf77dae9b0c) | 2026-10-29 | Preserve DSI firmware scanout through bootstrap qualification |
| [351685672e](https://github.com/b00t0x/WhateverXe/commit/351685672ef5c962236522e2f2f97ace6a5e4e4a) | 2026-10-29 | Qualify DSI native port state without AUX probing |
| [6d8333ef28](https://github.com/b00t0x/WhateverXe/commit/6d8333ef28aabd0029f30a8214d60ecf25020058) | 2026-10-29 | Retain and validate DSI native fixed mode publication |
| [26da9fed9b](https://github.com/b00t0x/WhateverXe/commit/26da9fed9b938a14e30a19b80e1319760587826f) | 2026-10-29 | Validate DSI GOP backing and retain its shared PLL |
| [99b048279b](https://github.com/b00t0x/WhateverXe/commit/99b048279baf441cb645b1ece43871fdbab4ec63) | 2026-10-29 | Separate DSI transport and pipe timing consumers |
| [0bb165ec27](https://github.com/b00t0x/WhateverXe/commit/0bb165ec27011c24d3d734aabfc65fc6c0e603cd) | 2026-10-29 | Decode DSI ownership and verify native timing contracts |
| [4dca732b13](https://github.com/b00t0x/WhateverXe/commit/4dca732b13f183316f7248dfc06ffa373d03c8d6) | 2026-10-29 | Add bounded DSI firmware and command preflight |
| [d8b53d8b04](https://github.com/b00t0x/WhateverXe/commit/d8b53d8b04a77544aa4c77daf0226c80f26d0455) | 2026-10-29 | Preserve qualified pending scanout during Display13 DBUF setup |
| [dbfcb5538f](https://github.com/b00t0x/WhateverXe/commit/dbfcb5538f528d68f6c3028a5a3971b69f3a2165) | 2026-10-29 | Keep Display13 AUX disconnects from faulting retained ownership |
| [ecec01d6f2](https://github.com/b00t0x/WhateverXe/commit/ecec01d6f204a3e99a4b70ca73c3830d0ae5806d) | 2026-10-29 | Clarify PHY rate fixture preservation contract |
| [2fdb93bdb4](https://github.com/b00t0x/WhateverXe/commit/2fdb93bdb4c68050b6ecff2e3587f3e189270135) | 2026-10-29 | Program Display13 DDI PHY link rate for DP |
| [554e54a72c](https://github.com/b00t0x/WhateverXe/commit/554e54a72c40d1cbad3cf8e233692dab450e931d) | 2026-10-29 | Remove temporary Display13 hotplug register snapshots |
| [2f31f34167](https://github.com/b00t0x/WhateverXe/commit/2f31f341673b3460647fd6da31335c63f4c3e529) | 2026-10-29 | Release Display13 DP PCS reset before enabling the buffer |
| [1eb795df7f](https://github.com/b00t0x/WhateverXe/commit/1eb795df7f33d0859320de3da062d53124e39936) | 2026-10-29 | Capture held Display13 DP link state after LightUp |
| [87e1e1d2dc](https://github.com/b00t0x/WhateverXe/commit/87e1e1d2dcdd3351ca7737d3ab4d99cab76fbef2) | 2026-10-29 | Keep disabled primary scanout pending with a retained surface |
| [4a57701948](https://github.com/b00t0x/WhateverXe/commit/4a57701948a7b2b1c9e844d53a73961bc3b69a92) | 2026-10-29 | Cover deferred TC release in native lifecycle fixtures |
| [46a63bf14b](https://github.com/b00t0x/WhateverXe/commit/46a63bf14b704096ee4afa935cae6990ab145dc0) | 2026-10-29 | Complete deferred Type-C mode release after native path removal |
| [c09a9d72c2](https://github.com/b00t0x/WhateverXe/commit/c09a9d72c260e4ee83ad479814974b4c55c4aad8) | 2026-10-29 | Drain Display13 USB-C resources after connector state disappears |
| [afd01c2bff](https://github.com/b00t0x/WhateverXe/commit/afd01c2bff19786796a305096756865295a5e67a) | 2026-10-28 | Enable Display13 USB-C DP Alt Mode with detected lane ownership |
| [b5ebea3610](https://github.com/b00t0x/WhateverXe/commit/b5ebea3610a40d87cdd1f7802eb710aa7281e455) | 2026-10-28 | Retain pending watermark resources until the native flip is live |
| [331504193e](https://github.com/b00t0x/WhateverXe/commit/331504193ee6b383ea07e91b908b9ee9b42020b6) | 2026-10-28 | Keep watermark retirement pending when cursor precedes primary scanout |
| [44e076ebb3](https://github.com/b00t0x/WhateverXe/commit/44e076ebb389ab213ea39bd169eeb812bfcdf6c5) | 2026-10-28 | Gate idle Combo B before the opt-in DSI handoff trial |
| [359a8ead37](https://github.com/b00t0x/WhateverXe/commit/359a8ead372fe2738c1d6aa0ae2bb79c4f7e37a4) | 2026-10-28 | Add opt-in Display13 DSI to HDMI bring-up experiment |
| [68a24273ea](https://github.com/b00t0x/WhateverXe/commit/68a24273ea9ba668e7bb029ed60fd775c45b16d1) | 2026-10-27 | Merge pull request #7: WEX 0.6.1 |
| [f12a7400e1](https://github.com/b00t0x/WhateverXe/commit/f12a7400e1ac28d00332cbdba44893e8c5ac48ac) | 2026-10-27 | Describe release changes in concise Added and Fixed sections |
| [2ab88c5652](https://github.com/b00t0x/WhateverXe/commit/2ab88c565297ab761654612ac284f12dc8103b43) | 2026-10-27 | Reuse display scratch and bound diagnostic stack usage |
| [b39af5fc9d](https://github.com/b00t0x/WhateverXe/commit/b39af5fc9d57de5b859ee20c42853652effe34fd) | 2026-10-27 | Describe paired releases for experimental panel support |
| [6427c3eb3a](https://github.com/b00t0x/WhateverXe/commit/6427c3eb3ae9276787d23aa2ebb9ab023ebfef54) | 2026-10-27 | Keep accelerator dispatch outside the framebuffer stack frame |
| [eb3a2e24cd](https://github.com/b00t0x/WhateverXe/commit/eb3a2e24cd55120a0aa3c1c650750bb9c09820c6) | 2026-10-27 | Prepare WEX 0.6.1 patch release |
| [3013a1a0a7](https://github.com/b00t0x/WhateverXe/commit/3013a1a0a74d8976347e7fbcac5d75c4883e71a5) | 2026-10-27 | Bound DEBUG bootstrap stack by reusing display readout storage |
| [4bed42771f](https://github.com/b00t0x/WhateverXe/commit/4bed42771fb6b90043866b6f3578f78d3abbaffc) | 2026-10-27 | Implement guarded Display 13 eDP panel and PWM support |
| [6fcac2acc4](https://github.com/b00t0x/WhateverXe/commit/6fcac2acc4a0bd504ae235b11d5b195397a2f19f) | 2026-10-27 | Share exact donor panel installers across display adapters |
| [712c5d1d3e](https://github.com/b00t0x/WhateverXe/commit/712c5d1d3e116b5be04d2f4d4fa9ef83dd9302ca) | 2026-10-27 | Check built Compat against the shipped framebuffer ABI |
| [70ed3059ed](https://github.com/b00t0x/WhateverXe/commit/70ed3059ed13694dd627cebe983aaf224228dc46) | 2026-10-27 | Fix Compat compatibility version |
| [5ea5f002db](https://github.com/b00t0x/WhateverXe/commit/5ea5f002db9dc53ea72d6ec1f3722d4ed4adbe39) | 2026-10-27 | Preserve the Compat provider ABI compatibility floor |
| [7b6b246dd4](https://github.com/b00t0x/WhateverXe/commit/7b6b246dd425ff4847ba31dd66c89740e9c712c0) | 2026-10-26 | Merge WEX 0.6.0 release preparation |
| [9a6c40a9fd](https://github.com/b00t0x/WhateverXe/commit/9a6c40a9fdcd1d2b21639acb1f780715425d2af3) | 2026-10-26 | Acknowledge XPS13Plus compiler reference work |
| [280c2b245d](https://github.com/b00t0x/WhateverXe/commit/280c2b245df94ec2d92a6c95abcaea4ec28eea4a) | 2026-10-26 | Clarify release scope and keep user documentation current |
| [9337cd772d](https://github.com/b00t0x/WhateverXe/commit/9337cd772d0111aed26b003ee589e2e09f8c97c5) | 2026-10-26 | Update Display13 connector and boot handoff limits |
| [919e9af082](https://github.com/b00t0x/WhateverXe/commit/919e9af08258cfe8ffde1e47b952155381ec30db) | 2026-10-26 | Prepare WEX 0.6.0 release |
| [805f3c354d](https://github.com/b00t0x/WhateverXe/commit/805f3c354d4d0efe58749c6565214453d5ef1265) | 2026-10-26 | Exercise production wiring admission in port wait replay |
| [6094ef9a57](https://github.com/b00t0x/WhateverXe/commit/6094ef9a571f5503944a01c304b855c6d7cb9f6f) | 2026-10-26 | Fix byte addressing of display platform records |
| [68dd7a5657](https://github.com/b00t0x/WhateverXe/commit/68dd7a565749a868bab335a50dc509c27baacf35) | 2026-10-26 | Share bounded GOP waits and buffer stop sequence |
| [9d3ef97a2c](https://github.com/b00t0x/WhateverXe/commit/9d3ef97a2c305e59b7b7f911fa0aa468c6027c3f) | 2026-10-26 | Share Combo PLL ownership and repair DDI requests in the common donor layer |
| [7bf717cdae](https://github.com/b00t0x/WhateverXe/commit/7bf717cdaeffe04d366a73fde0aa9b23ed024650) | 2026-10-26 | Replay ADL-S DDI power correction across supported connector assignments |
| [f9d28a9a32](https://github.com/b00t0x/WhateverXe/commit/f9d28a9a32fc5f1a32845096bb139ccc03429e29) | 2026-10-26 | Avoid absent ADL-S DDI C request during native release |
| [e980280c1e](https://github.com/b00t0x/WhateverXe/commit/e980280c1ed6379ac903856ecd2f3bbdbbe5ade4) | 2026-10-25 | Cover first and inherited AUX references in readiness tests |
| [d5f0f07689](https://github.com/b00t0x/WhateverXe/commit/d5f0f07689322f7f10d96b5f51bda79801edc8cf) | 2026-10-25 | Wait for Combo AUX readiness before enabling fixed DP links |
| [36f405ebc7](https://github.com/b00t0x/WhateverXe/commit/36f405ebc713fa3f7991fda28992a06755317307) | 2026-10-25 | Retire unadopted ADL-S firmware consumers before native startup |
| [c0f16c5dee](https://github.com/b00t0x/WhateverXe/commit/c0f16c5deec813af7727393a52833ae27fc67750) | 2026-10-25 | Preserve active ADL-S PLL owners across Combo hotplug |
| [614abec7d5](https://github.com/b00t0x/WhateverXe/commit/614abec7d5951630eefca7491dc4017370fc0781) | 2026-10-25 | Select external link waits and TC preparation by display and PHY contracts |
| [9f4808734d](https://github.com/b00t0x/WhateverXe/commit/9f4808734df7719ad68668fda177d4776c0dd56a) | 2026-10-25 | Preserve Display13 path ownership when resource retirement fails |
| [616dc2e2b0](https://github.com/b00t0x/WhateverXe/commit/616dc2e2b029537f9625b340b58ee6b5d77df44e) | 2026-10-25 | Document verified multi-output and scaled firmware boot handoff |
| [32db4645d2](https://github.com/b00t0x/WhateverXe/commit/32db4645d20a83ea9c5a476283a3129b55364727) | 2026-10-25 | Pass mutable diagnostic record to IOKit property publication |
| [61fc632a27](https://github.com/b00t0x/WhateverXe/commit/61fc632a279f683f86f2bf2b4ea70b8ba1caafc8) | 2026-10-25 | Release cold unused fixed TC firmware ownership before native startup |
| [b50454c0a4](https://github.com/b00t0x/WhateverXe/commit/b50454c0a4af2c1056f05fabc44f52da20b28fce) | 2026-10-25 | Capture fixed TC firmware ports outside active GOP routes |
| [07cee2b6f7](https://github.com/b00t0x/WhateverXe/commit/07cee2b6f75f667380279c11a7014c6210906307) | 2026-10-25 | Qualify scaled firmware scanout and park secondary fixed TC boot outputs |
| [d9af9ea749](https://github.com/b00t0x/WhateverXe/commit/d9af9ea749937d5fd94a71d5671729a79046b3be) | 2026-10-25 | Extend Display13 native DDI activation wait by physical port |
| [4a5fee738e](https://github.com/b00t0x/WhateverXe/commit/4a5fee738ed8d25fd448e417c8c70f516055502f) | 2026-10-25 | Defer Display13 live latch proof until a scanout surface is attached |
| [17a7145ad7](https://github.com/b00t0x/WhateverXe/commit/17a7145ad7badb91955ede32792b91a3eda3f70e) | 2026-10-25 | Preserve the first Display13 watermark latch rejection details |
| [ab090d0e97](https://github.com/b00t0x/WhateverXe/commit/ab090d0e9779548fb5eafb8e2808773e73faeb77) | 2026-10-25 | Preserve framebuffer ownership across publication and failed teardown |
| [646a8cae85](https://github.com/b00t0x/WhateverXe/commit/646a8cae852ee0c33bff1d4a9451d7533eaa064c) | 2026-10-25 | Own framebuffer donor contracts before hardware backend dispatch |
| [f17e6e5d83](https://github.com/b00t0x/WhateverXe/commit/f17e6e5d83991e0801a28b27e87de1e29e896a61) | 2026-10-25 | Guard shared lane hook argument reads by the exact donor caller |
| [6608a8648d](https://github.com/b00t0x/WhateverXe/commit/6608a8648df99ec73e023a5abea458788e0e3beb) | 2026-10-25 | Classify firmware DP SST by transport mode while preserving payload state |
| [c0b6e6d43b](https://github.com/b00t0x/WhateverXe/commit/c0b6e6d43b8e600d3961931b14b7e93a965c4b90) | 2026-10-25 | Connect fixed TC DP boot handoff to native power and path ownership |
| [ef2e58d703](https://github.com/b00t0x/WhateverXe/commit/ef2e58d703217917b0dff7bd2c7437ab46afe234) | 2026-10-25 | Validate Display13 TC SST sources through boot scanout memory handoff |
| [44fd0086a3](https://github.com/b00t0x/WhateverXe/commit/44fd0086a397396c7966e85736b31012b5914699) | 2026-10-25 | Clarify validated fixed DisplayPort scope on Display13 |
| [4e7606ce07](https://github.com/b00t0x/WhateverXe/commit/4e7606ce07ba02edf5ee5f68b9ea7db87edf3219) | 2026-10-24 | Share required framebuffer donor runtime corrections across display backends |
| [47666de33f](https://github.com/b00t0x/WhateverXe/commit/47666de33fb1156947326f47f3cb653f9704df24) | 2026-10-24 | Connect Display13 DP training reservations and link lifecycle |
| [13f798d4e6](https://github.com/b00t0x/WhateverXe/commit/13f798d4e6849f66bb0d66ca3aa5244c47ad9a2a) | 2026-10-24 | Integrate fixed Display13 TC SST DP after HDMI boot |
| [437603e81a](https://github.com/b00t0x/WhateverXe/commit/437603e81abffa5796c609d26b12be1d94d1c329) | 2026-10-24 | Generalize Tiger Lake fixed DP routing and FIA lifecycle |
| [7ede901cc4](https://github.com/b00t0x/WhateverXe/commit/7ede901cc4c034b31e3248a10b63a6764a61e35d) | 2026-10-24 | Initialize modular FIA lanes before Display 13 TC HDMI clocks |
| [8aedae7a77](https://github.com/b00t0x/WhateverXe/commit/8aedae7a775ebb49474d34622909c9e48b7e61ac) | 2026-10-24 | Acquire fixed TC DDI power after enabling its PLL |
| [4ed65c4134](https://github.com/b00t0x/WhateverXe/commit/4ed65c4134cfb0a6d234c8418bd77a745aaa88f6) | 2026-10-24 | Select fixed Display13 TC routing by physical capabilities |
| [635bae428c](https://github.com/b00t0x/WhateverXe/commit/635bae428c00c46b97b96b9534337f5815abe9e7) | 2026-10-24 | Fix Display13 cold TC ownership and isolate reversible leaf failures |
| [75404d1a3b](https://github.com/b00t0x/WhateverXe/commit/75404d1a3b2e7e98071a3faa685843c8ff054bd5) | 2026-10-24 | Align mobile display configuration and remaining roadmap |
| [69bfa6d399](https://github.com/b00t0x/WhateverXe/commit/69bfa6d399aea0f25be5377f54afb586e07dd2fd) | 2026-10-24 | Scope native graphics policy registration to admitted Display13 clients |
| [9bb5b6389b](https://github.com/b00t0x/WhateverXe/commit/9bb5b6389bd592b5a95842f619aa2bcda4e36ce0) | 2026-10-24 | Select mobile Display13 backends from physical ADL-P and RPL-P identities |
| [db3aa6dca5](https://github.com/b00t0x/WhateverXe/commit/db3aa6dca57da3e06adc0829150c903c58fc73c0) | 2026-10-24 | Name mobile Display13 selection independently of Render enablement |
| [ac8d7d27d0](https://github.com/b00t0x/WhateverXe/commit/ac8d7d27d038fd7f437b160636000c1e9fdb524f) | 2026-10-24 | Share Display13 accelerator reservations across fixed TC outputs |
| [d24059919e](https://github.com/b00t0x/WhateverXe/commit/d24059919e5297151db78a5455879c65d3312825) | 2026-10-24 | Select Display13 fixed HDMI routes from firmware topology |
| [7cfd89df50](https://github.com/b00t0x/WhateverXe/commit/7cfd89df501a7e3d30f35fab6b83b88a5abbac40) | 2026-10-24 | Connect ADL-P fuse resources to the shared Display13 render path |
| [88a77d02fc](https://github.com/b00t0x/WhateverXe/commit/88a77d02fc1a56d72b0ece4e1663f530ba6087a1) | 2026-10-24 | Derive Combo HPD exclusions from validated native connector policy |
| [ec80f87b31](https://github.com/b00t0x/WhateverXe/commit/ec80f87b31a8baa7f51ee8859fa37876957436a3) | 2026-10-24 | Mask excluded Display 13 north HPD sources before IRQ admission |
| [e98d3f7e1e](https://github.com/b00t0x/WhateverXe/commit/e98d3f7e1eba806ce0dbd9e99a2b22458d3efbf5) | 2026-10-24 | Defer Display13 framebuffer opens until AGDC registration |
| [3ed8c7aac5](https://github.com/b00t0x/WhateverXe/commit/3ed8c7aac5f7ad7d2b5ce3a403319a09d2d6dce0) | 2026-10-24 | Prepare Display13 scanout at the native controller boundary |
| [aaa180321b](https://github.com/b00t0x/WhateverXe/commit/aaa180321b442fb475e5dc720f13fdfcebbf671b) | 2026-10-24 | Exercise outer kext dispatch for framebuffer-only profiles |
| [3537f0f171](https://github.com/b00t0x/WhateverXe/commit/3537f0f1713ec22ba0efe01baee09427cfee7117) | 2026-10-24 | Dispatch framebuffer-only profiles through host and firmware setup |
| [66fcab83d8](https://github.com/b00t0x/WhateverXe/commit/66fcab83d88dbe208fe38c3c7e2c87e69e1aefd8) | 2026-10-24 | Isolate Display13 port probing during framebuffer bring-up |
| [1ad6fb0c8c](https://github.com/b00t0x/WhateverXe/commit/1ad6fb0c8c390296edd5e038f7e7dac1c4dd2f75) | 2026-10-24 | Assemble physical ADL-P TC1 framebuffer-only candidate |
| [d32edc1654](https://github.com/b00t0x/WhateverXe/commit/d32edc165432d1a76ab75748951c5b4e6fd8eae3) | 2026-10-24 | Connect Display13 TC mode and guarded native TMDS startup |
| [1f8b0547a0](https://github.com/b00t0x/WhateverXe/commit/1f8b0547a0e99b17a4937d5146f0a83010dc759e) | 2026-10-24 | Connect Display13 TC boot memory, lane power and DDC preparation |
| [fae299f349](https://github.com/b00t0x/WhateverXe/commit/fae299f349cf9063e5837b67a1057a397d7fe8b1) | 2026-10-24 | Separate Display13 framebuffer preflight from render admission |
| [acb9512af6](https://github.com/b00t0x/WhateverXe/commit/acb9512af6186df0a98418670c137b904edcdf84) | 2026-10-24 | Preserve explicit ADL-P load-only recovery boundaries |
| [b419c1ce99](https://github.com/b00t0x/WhateverXe/commit/b419c1ce991587c1ecf90285216dda8c095858e7) | 2026-10-24 | Add Alder Lake-P resource and fixed TC HDMI building blocks |
| [dbdb3c08a0](https://github.com/b00t0x/WhateverXe/commit/dbdb3c08a09f1923df5a0ba944816c3790957708) | 2026-10-24 | Add opt-in Alder Lake-P boot resource readout |
| [c6cd8ec5ec](https://github.com/b00t0x/WhateverXe/commit/c6cd8ec5ec5bd64ad3c8a852a30d1f537d819fb1) | 2026-10-24 | Merge WEX 0.5.0 release preparation |
| [96d537fec6](https://github.com/b00t0x/WhateverXe/commit/96d537fec6e9b30cae9646e533b0a841b9f10f74) | 2026-10-24 | Link Graphics 0.2.0 fixes explicitly in WEX release notes |
| [a815e8180a](https://github.com/b00t0x/WhateverXe/commit/a815e8180a912c8281351c7456c07c684ca045d8) | 2026-10-24 | Distinguish required graphics updates from existing-version compatibility |
| [31826afc83](https://github.com/b00t0x/WhateverXe/commit/31826afc837977e1f09f5109173d5a2b577aff78) | 2026-10-24 | Prepare WEX 0.5.0 and distinguish tested and expected GPU support |
| [e7e29d3a46](https://github.com/b00t0x/WhateverXe/commit/e7e29d3a46dd21d3087fba26d431dfe94fdb198a) | 2026-10-24 | Connect Tiger Lake GT1 to fused small-GT resources and cover HX selection |
| [9e4a772503](https://github.com/b00t0x/WhateverXe/commit/9e4a7725033fcec680b6d493f314b3e2e09a8c10) | 2026-10-24 | Document USB-C reconnection hangs reproduced on Big Sur and Tahoe |
| [c575adcdb8](https://github.com/b00t0x/WhateverXe/commit/c575adcdb82f368b6b0b13f01b675a319f83dda8) | 2026-10-24 | Avoid implying USB-C reconnection hangs are OS-specific |
| [78d37d1c64](https://github.com/b00t0x/WhateverXe/commit/78d37d1c6449e2214b157ce65e896c4024c6f3ab) | 2026-10-24 | Remove unsuccessful hotplug diagnostics and document remaining hang |
| [03597317e0](https://github.com/b00t0x/WhateverXe/commit/03597317e0d59a3840a0325a1df6e7751a5ad8a7) | 2026-10-24 | Retain display interrupt activity across post-training requests |
| [3d3b507255](https://github.com/b00t0x/WhateverXe/commit/3d3b507255d791a85dff815251b7b0cf1076cdc5) | 2026-10-24 | Distinguish AUX native calls from surrounding diagnostic work |
| [6c0ac724c6](https://github.com/b00t0x/WhateverXe/commit/6c0ac724c6da49159635bb08e40c9e8e712f75e6) | 2026-10-24 | Retain concurrent display activity in compact live diagnostics |
| [2cec523f97](https://github.com/b00t0x/WhateverXe/commit/2cec523f97c6b639012d2c141fa1955179c3a15c) | 2026-10-24 | Cover all Display 12 pipe and DDI control registers in traces |
| [5cf64f8b69](https://github.com/b00t0x/WhateverXe/commit/5cf64f8b69bf82ac2078c00ec4dee0d1ae7c15c2) | 2026-10-24 | Add bounded hotplug and training completion diagnostics |
| [33742121d3](https://github.com/b00t0x/WhateverXe/commit/33742121d30930928bb2c5632373b640925ec9d7) | 2026-10-23 | Use a millisecond fuse wait budget for Display 13 |
| [427d61b7c6](https://github.com/b00t0x/WhateverXe/commit/427d61b7c62b46e4ad1a1f75ae19a5ebb754d441) | 2026-10-23 | Wait for PG2 through PG4 power well fuse readiness |
| [e0689ca1ce](https://github.com/b00t0x/WhateverXe/commit/e0689ca1ceb44472a5941e26d4cff29ad77b4850) | 2026-10-23 | Select implemented GPU families independently of revision test coverage |
| [af3194818b](https://github.com/b00t0x/WhateverXe/commit/af3194818b8db24bf216a2d1efdacff8efc06add) | 2026-10-23 | Share desktop D0 GT admission across Alder Lake-S and Raptor Lake-S |
| [54e642d0c9](https://github.com/b00t0x/WhateverXe/commit/54e642d0c994c293793458e59cdd3fc27d01f4ad) | 2026-10-23 | Separate Display boot certificates from Render preflight |
| [65498e5a31](https://github.com/b00t0x/WhateverXe/commit/65498e5a31629cde25d40859c5ebac2fd58b7d4b) | 2026-10-23 | Dispatch existing Display13 backend independently of Render selection |
| [48da4c3a12](https://github.com/b00t0x/WhateverXe/commit/48da4c3a121d72a270b3735b0977924ff02795b8) | 2026-10-23 | Separate Render qualification from Display12 startup and port dispatch |
| [01ac1b5703](https://github.com/b00t0x/WhateverXe/commit/01ac1b570309e65776f8856ad4202bec2b8e93ea) | 2026-10-23 | Separate shared Display adapter selection from product qualification |
| [449c84681b](https://github.com/b00t0x/WhateverXe/commit/449c84681b64b2a5ccbdad76bfa60dc676942a1c) | 2026-10-23 | Hold DP GOP AUX power through native port ownership handoff |
| [2d48d9fdf8](https://github.com/b00t0x/WhateverXe/commit/2d48d9fdf8f7fb51076c2961be9e795aca7a4298) | 2026-10-23 | Reinitialize Display13 DP planes while preserving source and power state |
| [76ccc2cfb9](https://github.com/b00t0x/WhateverXe/commit/76ccc2cfb9fc8d39ca9c745384a85d25398dfcf3) | 2026-10-23 | Share Display13 DP source inspection with plane bootstrap |
| [e14adae00b](https://github.com/b00t0x/WhateverXe/commit/e14adae00bc6704a1d5c3f2dd5270e9d41769ca4) | 2026-10-23 | Preserve DP source state while parking mixed Display13 GOPs |
| [6e98864f8d](https://github.com/b00t0x/WhateverXe/commit/6e98864f8dbdeb3fe721ff57aa36edb611aa5017) | 2026-10-23 | Compose Display13 DP probe capabilities and startup requirements |
| [bbd1890fbd](https://github.com/b00t0x/WhateverXe/commit/bbd1890fbd91b28881b3019dabf068e1aa8e1d9e) | 2026-10-23 | Guard Display13 AUX commands and propagate power failures |
| [21d4c49403](https://github.com/b00t0x/WhateverXe/commit/21d4c49403cdeb2d212e2f6da35630d8212efd77) | 2026-10-23 | feat(display13): retain AUX power across Combo DP link lifetime |
| [84f45fb277](https://github.com/b00t0x/WhateverXe/commit/84f45fb277f6b7a5ebc288132bb43f460ef7a7fc) | 2026-10-23 | feat(display13): bind Combo signal and SST programming to power leases |
| [ad8994b8e8](https://github.com/b00t0x/WhateverXe/commit/ad8994b8e80500b73fc709f0b77c528f974eeed1) | 2026-10-23 | refactor(display): separate SST programming from platform power |
| [83da87454f](https://github.com/b00t0x/WhateverXe/commit/83da87454f5f834b6c0093cca511746d74bdb0b8) | 2026-10-23 | Apply Combo PLL fractional workaround on Display13 |
| [f98b17bdbd](https://github.com/b00t0x/WhateverXe/commit/f98b17bdbdf8e67d6ab8957b253f6596857ff958) | 2026-10-23 | Separate Display13 output protocols from resource selection |
| [b8be5a7f69](https://github.com/b00t0x/WhateverXe/commit/b8be5a7f69c7252cd9c16d3e9988b4bd0add7902) | 2026-10-23 | Separate physical Combo resources from donor clock capacity |
| [2dee88c6b6](https://github.com/b00t0x/WhateverXe/commit/2dee88c6b6c1d0d4d36a6654d776e6a045a40f4a) | 2026-10-23 | Compose ADL-S native eDP with VBT panel and PWM policy |
| [6193904ca6](https://github.com/b00t0x/WhateverXe/commit/6193904ca6e587251343ce8e41f3325bc864ee7f) | 2026-10-23 | Compose VBT panel delays with native PPS sequencing |
| [9a19cab74e](https://github.com/b00t0x/WhateverXe/commit/9a19cab74e1d9fe4150e46971a04a92c467bc934) | 2026-10-23 | Use standard panel coefficients when HOBL retry is unavailable |
| [a5ce33bae1](https://github.com/b00t0x/WhateverXe/commit/a5ce33bae127d848b9877a4c8f69509964e326fc) | 2026-10-23 | Compose firmware-wired TGL Combo DP with shared SST operations |
| [d18283bc65](https://github.com/b00t0x/WhateverXe/commit/d18283bc6576dd1568e87418dffa116cb26cb6f7) | 2026-10-23 | Include native AUX and panel prerequisites in Combo startup closure |
| [9a576e8279](https://github.com/b00t0x/WhateverXe/commit/9a576e82792de3dfc4be9c89c8fe81ed20f09625) | 2026-10-23 | Exercise shared SST lifecycle across transport, pipe and inherited state |
| [4b30a8b412](https://github.com/b00t0x/WhateverXe/commit/4b30a8b4126288fd05047a86fe1524358e2e5788) | 2026-10-23 | Verify Combo loadgen state along with electrical coefficients |
| [85d8ddfa19](https://github.com/b00t0x/WhateverXe/commit/85d8ddfa19995ae6128b8839515c3867a77170cf) | 2026-10-23 | Derive stale AGDC port exclusion from immutable wiring |
| [8b650326e9](https://github.com/b00t0x/WhateverXe/commit/8b650326e9e2bacb046c519e63076887f3a5ea7f) | 2026-10-23 | Close display startup dependencies over qualified output routes |
| [1a9a4d7580](https://github.com/b00t0x/WhateverXe/commit/1a9a4d7580623aa1a876439cbcd1a4ad4cdf2dad) | 2026-10-23 | Select TGL panel signal policy from physical subplatform and link rate |
| [4b97b60aea](https://github.com/b00t0x/WhateverXe/commit/4b97b60aeaa87b067b20cb020ba2f9470587647d) | 2026-10-23 | Clear Combo loadgen at HBR3 link rates |
| [26d4feba43](https://github.com/b00t0x/WhateverXe/commit/26d4feba43e2e9b502efb73cf74b08e084c3ed16) | 2026-10-23 | Separate Combo electrical policy from physical port programming |
| [2f73638a8f](https://github.com/b00t0x/WhateverXe/commit/2f73638a8f45faaa85018cba3a85b4cedacfdce8) | 2026-10-23 | Own lane and pipe power throughout SST training |
| [17a06d208b](https://github.com/b00t0x/WhateverXe/commit/17a06d208b35b9bb802d33ca94681a7615940de0) | 2026-10-23 | Unify Display12 SST transport and power contracts |
| [66743b9872](https://github.com/b00t0x/WhateverXe/commit/66743b9872f7e3f77da8c718592bda35c819ff56) | 2026-10-23 | Identify WebKit GPU by kernel signing identity across supported macOS |
| [85284fe31e](https://github.com/b00t0x/WhateverXe/commit/85284fe31ee54879f15eba66ea557bcc1ac3ea89) | 2026-10-23 | Admit Safari App Cryptex GPU service to fixed Data driver access |
| [10ebd2de7b](https://github.com/b00t0x/WhateverXe/commit/10ebd2de7b1a5300a552fbd924c7c0b217ddb496) | 2026-10-23 | Enable qualified Alder Lake-S on supported host macOS versions |
| [47e533f584](https://github.com/b00t0x/WhateverXe/commit/47e533f5845b9ee53fb730cdd1d0521e17a0e645) | 2026-10-23 | Hold display power for VBT-routed Alder Lake-S AUX A |
| [0ee6bc2912](https://github.com/b00t0x/WhateverXe/commit/0ee6bc29123481aa2a8273d16085d870e0b23d0e) | 2026-10-23 | Derive Alder Lake-S display routes from VBT |
| [b7b9c4a99f](https://github.com/b00t0x/WhateverXe/commit/b7b9c4a99f4312a95d0d296e4ce82601537de663) | 2026-10-23 | Preserve fixed Combo DP mode on Alder Lake-S hotplug |
| [09f5e27b23](https://github.com/b00t0x/WhateverXe/commit/09f5e27b231344c2c0661f14eeab3c43bc693242) | 2026-10-23 | Support qualified Alder Lake-S fixed DisplayPort on Combo C |
| [5e98435b16](https://github.com/b00t0x/WhateverXe/commit/5e98435b16e9b9f8774bcfc30901045185e1ac28) | 2026-10-22 | Preserve ADL-S TC1 lane power alongside native pipe consumers |
| [6abb1de1e1](https://github.com/b00t0x/WhateverXe/commit/6abb1de1e106fcd4f484b44dcb3b44264662de3e) | 2026-10-22 | Qualify ADL-S MMIO mappings and admit the wired GMBUS9 pin |
| [53a211fbc6](https://github.com/b00t0x/WhateverXe/commit/53a211fbc6d868fb3c32ababac97159566f195b0) | 2026-10-22 | Adapt ADL-S HDMI clock indices while preserving native power sequencing |
| [9faee75263](https://github.com/b00t0x/WhateverXe/commit/9faee75263357818fbb0dc5ab38d213c3026cf69) | 2026-10-22 | Wire guarded ADL-S admission, shared probe and Combo PHY initialization |
| [5fd10faae9](https://github.com/b00t0x/WhateverXe/commit/5fd10faae9df087527a066163ee4f611b8f932b6) | 2026-10-22 | Add qualified Alder Lake-S topology and HDMI adapter primitives |
| [59bbe3cf43](https://github.com/b00t0x/WhateverXe/commit/59bbe3cf436272d3a9aa575bdb178afc8fb5cbe0) | 2026-10-22 | Merge pull request #2 from b00t0x/codex/release-0.4.0 |
| [9a23573c34](https://github.com/b00t0x/WhateverXe/commit/9a23573c34126dd0159f01561ecd8d91aa311848) | 2026-10-22 | Simplify release documentation and correct planned support |
| [ca63f366ac](https://github.com/b00t0x/WhateverXe/commit/ca63f366ace0bcb69a4da416056382883a9cc1f0) | 2026-10-22 | Prepare WhateverXe 0.4.0 release documentation |
| [bd86080c6e](https://github.com/b00t0x/WhateverXe/commit/bd86080c6ea6d15dd0fe4258570bdf5d70c5a60b) | 2026-10-21 | Select Y-tiled scanout automatically for Display 13 |
| [d1526e316c](https://github.com/b00t0x/WhateverXe/commit/d1526e316c168ed20b207b4b85f6a320cea36de6) | 2026-10-21 | Remove obsolete panel-disable override and rename shared topology state |
| [fa32b0e403](https://github.com/b00t0x/WhateverXe/commit/fa32b0e403820c1d7460b2ae7825d1c054b33a74) | 2026-10-21 | Keep native AUX command flow and remove diagnostic PHY sampling |
| [9649776a9e](https://github.com/b00t0x/WhateverXe/commit/9649776a9e1d822499f15ad1e750bb905d4620a9) | 2026-10-21 | Serialize PHY readiness with native AUX commands and verify parent power |
| [9ca97adffb](https://github.com/b00t0x/WhateverXe/commit/9ca97adffb268376fe2eafd2cf319da55cd13534) | 2026-10-21 | Gate DP-alt AUX transactions on powered PHY readiness |
| [0722d9b1e4](https://github.com/b00t0x/WhateverXe/commit/0722d9b1e44c9c85e06011c851fe5d25d2ed0d1e) | 2026-10-21 | Clarify TC-cold protection naming and laptop validation scope |
| [9d7e4a61a9](https://github.com/b00t0x/WhateverXe/commit/9d7e4a61a97c4444ffdc87964cda081859ab7078) | 2026-10-21 | Match eDP alternate scrambler mode during link training |
| [db83e5fa78](https://github.com/b00t0x/WhateverXe/commit/db83e5fa78eb0fe2a402e39af0c4be4b0ce5ec0a) | 2026-10-21 | Support firmware-derived Tiger Lake eDP, USB-C output and panel brightness |
| [b4f1c16ec4](https://github.com/b00t0x/WhateverXe/commit/b4f1c16ec488067ae15d0a768ec730e286227af9) | 2026-10-21 | Guard missing panel framebuffer and honor explicit panel suppression |
| [a0e706962d](https://github.com/b00t0x/WhateverXe/commit/a0e706962d53db79686fddc874861baabd266558) | 2026-10-20 | fix: accept structurally valid VBT with stale checksum |
| [eb0f7712a3](https://github.com/b00t0x/WhateverXe/commit/eb0f7712a35c0d5462beacfef028661a09c3f4c5) | 2026-10-19 | Use the Lilu 1.7.2 release tag for CI headers |
| [c4881e36f2](https://github.com/b00t0x/WhateverXe/commit/c4881e36f28789a8103eeadcc7c3462e48acb37e) | 2026-10-19 | Pin CI Lilu headers to the qualified Tahoe-capable source |
| [ad1effe90d](https://github.com/b00t0x/WhateverXe/commit/ad1effe90d717453f4084e5f4f42f4261d86932f) | 2026-10-19 | Keep release archives to kext and symbols and trim changelog boilerplate |
| [8d6563bc06](https://github.com/b00t0x/WhateverXe/commit/8d6563bc06df16bc708b49675267fe558aeec210) | 2026-10-19 | Refine setup documentation and derive release notes from changelog |
| [d7b1565377](https://github.com/b00t0x/WhateverXe/commit/d7b15653776a6edc3e63e68829dee44dcafa3105) | 2026-10-19 | Merge published 0.2.3 history into the 0.3.0 candidate |
| [16e340889d](https://github.com/b00t0x/WhateverXe/commit/16e340889dbbebb395e592692e41c0eb79feb621) | 2026-10-19 | Preserve debug symbols before stripping release build paths |
| [46d1cd745f](https://github.com/b00t0x/WhateverXe/commit/46d1cd745f2321bedb3b00f9ef7512d8c915c0c9) | 2026-10-19 | Prepare WhateverXe 0.3.0 for the standalone graphics package |
| [cfd968e80f](https://github.com/b00t0x/WhateverXe/commit/cfd968e80fb48f5b0943ff4e20c7ade3f6918e63) | 2026-10-18 | Support servicing updates and signed Data graphics packages |
| [b4ce83bc76](https://github.com/b00t0x/WhateverXe/commit/b4ce83bc766420ace287adbdedec6ca34a341c55) | 2026-10-18 | Allow scoped Xe Data bundle access for native GPU services |
| [239c0104a2](https://github.com/b00t0x/WhateverXe/commit/239c0104a2a22e4541e3f46bedab480440e54fbc) | 2026-10-18 | Fix late semaphore mapping invalidation on Xe |
| [9bcebeaffd](https://github.com/b00t0x/WhateverXe/commit/9bcebeaffd4936c6563d5d098dffde8f5d8c9be6) | 2026-10-18 | Capture guarded BCS batch and PPGTT evidence on GPU failure |
| [1d03e07158](https://github.com/b00t0x/WhateverXe/commit/1d03e0715873460df2892beb0979cc9ad5905388) | 2026-10-18 | Allow guarded AuxKC submit thunks on Big Sur and Monterey |
| [c64e894101](https://github.com/b00t0x/WhateverXe/commit/c64e894101e357ed65a5422e6df9d45c56c1ae3f) | 2026-10-18 | Compare MMIO BAR bounds against unmapped physical segments |
| [964549e122](https://github.com/b00t0x/WhateverXe/commit/964549e122d3cfb6bb5f3983a39d6b68460cfaf4) | 2026-10-18 | Keep optional Tahoe GPU overrides disabled in the unified build |
| [ebf24ad0d7](https://github.com/b00t0x/WhateverXe/commit/ebf24ad0d73a4451a04815625c05aaf50e82ac78) | 2026-10-18 | Share exact OS ABI paths across Xe-LP backends |
| [1163642437](https://github.com/b00t0x/WhateverXe/commit/1163642437e81a11c6d32da134398cc49eebf0bc) | 2026-10-17 | Request the full TGL slice in native RCS context initialization |
| [b92492cd06](https://github.com/b00t0x/WhateverXe/commit/b92492cd065104451ef1f2993bc9fb0490cd0da7) | 2026-10-17 | Add guarded zero-CSR restore contrast on Tahoe |
| [0e6d4fe7a0](https://github.com/b00t0x/WhateverXe/commit/0e6d4fe7a0614d4435e055d1196cf740b0ed4337) | 2026-10-17 | Capture Gen12 fault and flush state before native STOP |
| [7062b8f970](https://github.com/b00t0x/WhateverXe/commit/7062b8f970498ca0bf1ed2d34aaec6cece3f2941) | 2026-10-17 | Apply a guarded colored GSYNC workaround before Tahoe startup submission |
| [9e63567fd6](https://github.com/b00t0x/WhateverXe/commit/9e63567fd650b5835373f8116a2a95d0ad966b9b) | 2026-10-17 | Retain bounded submission history through first GPU hang |
| [efa9241282](https://github.com/b00t0x/WhateverXe/commit/efa92412823727b85fd1636ce950403f7d9e0324) | 2026-10-17 | Force native restore for witnessed unchanged active ring tails |
| [aedcbc84a1](https://github.com/b00t0x/WhateverXe/commit/aedcbc84a1ae0fad2614bed9366abee29421d9d8) | 2026-10-17 | Capture the first RCS hang before the native STOP request |
| [5488f8b73c](https://github.com/b00t0x/WhateverXe/commit/5488f8b73cc77d6977af8ef78ed3b523364f564f) | 2026-10-17 | Capture bounded GGTT witnesses at the first Tahoe GPU hang |
| [4a59177dea](https://github.com/b00t0x/WhateverXe/commit/4a59177dea4c3922e1eaf7a743719c7da357c62e) | 2026-10-17 | Qualify Tahoe Gen12 indirect context cache invalidation |
| [0cc6814cb7](https://github.com/b00t0x/WhateverXe/commit/0cc6814cb7401d610f48fcb8692396ff68beb888) | 2026-10-17 | Recognize HDC flush completion stamps in hang capture |
| [6671630d5f](https://github.com/b00t0x/WhateverXe/commit/6671630d5ff030f37c208ab81fa3ad07afe14690) | 2026-10-17 | Qualify Tahoe RCS completion cache alternative with native emitter replay |
| [e899e5f8a9](https://github.com/b00t0x/WhateverXe/commit/e899e5f8a9566ff0222ad35eaae803198f81b30c) | 2026-10-17 | Enable guarded single-pass recovery on the qualified Tahoe kernel |
| [f8312187f6](https://github.com/b00t0x/WhateverXe/commit/f8312187f6cb5f4259837d3104a6ee38f8838e2d) | 2026-10-17 | Extend bounded failure root traversal with versioned capture layout |
| [e0b186ddda](https://github.com/b00t0x/WhateverXe/commit/e0b186ddda984047b725e39095c5f0114ec686ed) | 2026-10-17 | Capture mapped hang root from ring submission provenance |
| [98145da7f3](https://github.com/b00t0x/WhateverXe/commit/98145da7f3b234466f539df76807be9714c7dcbf) | 2026-10-17 | diagnostics: select the owned RCS context for cross-engine hang reports |
| [7d377e5cb6](https://github.com/b00t0x/WhateverXe/commit/7d377e5cb622b1396b617b38b821332ea3d1bde9) | 2026-10-17 | diagnostics: snapshot bounded hang context and separate POSH state |
| [8cf3a2c83c](https://github.com/b00t0x/WhateverXe/commit/8cf3a2c83c3b403978b7677380ac4c75a61f86ff) | 2026-10-17 | diagnostics: capture bounded pending batches on first GPU hang |
| [2446f372e4](https://github.com/b00t0x/WhateverXe/commit/2446f372e4f41652f543f795660250a2ecb1d8c7) | 2026-10-17 | Add exact Tahoe kernel bridges for TGL framebuffer and acceleration |
| [3b76a43ec1](https://github.com/b00t0x/WhateverXe/commit/3b76a43ec18cb1f139c8c57b6255770f2582e95e) | 2026-10-15 | Model native training teardown side effects in lease tests |
| [c0045af646](https://github.com/b00t0x/WhateverXe/commit/c0045af6467a90e823d25e1c621c6b40f5309fc0) | 2026-10-15 | Avoid unowned display MMIO in stream ACK observation |
| [67275828d2](https://github.com/b00t0x/WhateverXe/commit/67275828d2966d2dc322de30578dda464c98e6ec) | 2026-10-15 | Capture display teardown contracts in a bounded live memory trace |
| [63cf37238e](https://github.com/b00t0x/WhateverXe/commit/63cf37238e7e984150d44ee9155e14493a93fefa) | 2026-10-15 | Keep transmitter diagnostics within software state |
| [c2b3ce3256](https://github.com/b00t0x/WhateverXe/commit/c2b3ce3256614952c17e93a5ebe1e3f094ec07b5) | 2026-10-15 | Retain memory-only AUX boundaries during quiet link training |
| [f0ddf2dde4](https://github.com/b00t0x/WhateverXe/commit/f0ddf2dde402d7b87ab691786aa91a4136767df4) | 2026-10-15 | Expose bounded live DPCD memory records during training |
| [65e19b684a](https://github.com/b00t0x/WhateverXe/commit/65e19b684a85147e92a81c2e53887a767a986a2c) | 2026-10-14 | Enable exact Sequoia accelerator after framebuffer qualification |
| [6660d06123](https://github.com/b00t0x/WhateverXe/commit/6660d061239524fd565652302c4d529a0635905c) | 2026-10-14 | Add guarded Sequoia MMIO UC template bridges |
| [4736307613](https://github.com/b00t0x/WhateverXe/commit/4736307613f4ce40e881ce3e7f95fd6c18408a66) | 2026-10-14 | Add exact Sequoia framebuffer-only bring-up |
| [9345d6a29f](https://github.com/b00t0x/WhateverXe/commit/9345d6a29f230cd04244044d7aab3aebeb411eb3) | 2026-10-14 | Adapt exact Sonoma IOSurface inline accesses |
| [24dba110d1](https://github.com/b00t0x/WhateverXe/commit/24dba110d1c85829a58412deebd40b1cadd4db81) | 2026-10-14 | Admit exact Sonoma acceleration after framebuffer qualification |
| [2c21021f14](https://github.com/b00t0x/WhateverXe/commit/2c21021f14bdaed7494f79971a3e03e065cc7300) | 2026-10-14 | Correct Sonoma cache-protection call guard and verify source offsets |
| [943d503633](https://github.com/b00t0x/WhateverXe/commit/943d503633d13c9c6df6907917b6e0c4f9bc1c3a) | 2026-10-14 | Qualify guarded Sonoma BAR cache templates |
| [5adb0e1220](https://github.com/b00t0x/WhateverXe/commit/5adb0e1220c69ddad4b4909dd1d04e3cf2c8f897) | 2026-10-14 | Admit exact Sonoma kernel for framebuffer-only qualification |
| [cc54fecc94](https://github.com/b00t0x/WhateverXe/commit/cc54fecc94a42ef63ec05cd896ba1ef8dc1995b3) | 2026-10-13 | Normalize the detected Management Engine name before Xe initialization |
| [ebe0ba8914](https://github.com/b00t0x/WhateverXe/commit/ebe0ba891472064d1c33831ac2fced1d162dc189) | 2026-10-12 | Admit Ventura acceleration and resolve guarded AuxKC submit thunk |
| [de92b73e4f](https://github.com/b00t0x/WhateverXe/commit/de92b73e4f141f922949bf63de8da56d955ac72c) | 2026-10-12 | Qualify guarded Ventura TGL MMIO strong UC mapping |
| [91132d8900](https://github.com/b00t0x/WhateverXe/commit/91132d890080769facd0fb29a7aa4ad3b1e666ff) | 2026-10-12 | Add exact Ventura kernel support for TGL framebuffer bring-up |
| [f9bd953093](https://github.com/b00t0x/WhateverXe/commit/f9bd9530930296e08cc26a9e0a45c4b2ee660040) | 2026-10-11 | Release WhateverXe 0.2.3 |
| [61a449255d](https://github.com/b00t0x/WhateverXe/commit/61a449255d385aeb468f64e5d5042e126f387b90) | 2026-10-10 | Release WhateverXe 0.2.3 |
| [2326beef69](https://github.com/b00t0x/WhateverXe/commit/2326beef696ec4df2f55bb6cc2e248a357d5cfb1) | 2026-10-10 | Register fixed DP backend from qualified native hotplug mode entry |
| [b7ccc52968](https://github.com/b00t0x/WhateverXe/commit/b7ccc5296839b1e67bab1cf1cbb858893c68adf8) | 2026-10-10 | Guard lane correction before interpreting the native caller argument |
| [4a162300b5](https://github.com/b00t0x/WhateverXe/commit/4a162300b577290a0bc736f3f3f22eda46dd2462) | 2026-10-10 | Register fixed DP backend from qualified native hotplug mode entry |
| [b7666e9a36](https://github.com/b00t0x/WhateverXe/commit/b7666e9a36856969b8dccc3c37e704fe612dbe6d) | 2026-10-10 | Guard lane correction before interpreting the native caller argument |
| [1e6fe2a80c](https://github.com/b00t0x/WhateverXe/commit/1e6fe2a80cdb3085f7420f48849ac0b035387b56) | 2026-10-10 | Admit exact Monterey TGL accelerator after framebuffer qualification |
| [043acb408b](https://github.com/b00t0x/WhateverXe/commit/043acb408bd585a8ce756a77424defbf0a47b1ed) | 2026-10-10 | Port guarded BAR cache templates to exact Monterey kernel |
| [28ad042ed5](https://github.com/b00t0x/WhateverXe/commit/28ad042ed51a6d6764fda9383dc81b3f7555ad8b) | 2026-10-10 | Observe Monterey framebuffer BAR mapping before engine bring-up |
| [b04f9c2a76](https://github.com/b00t0x/WhateverXe/commit/b04f9c2a76ef6b6c52c3379c90c181e951f42b16) | 2026-10-10 | Add exact Monterey framebuffer-only bring-up path |
| [54e32797d3](https://github.com/b00t0x/WhateverXe/commit/54e32797d3b73f5c3e597345cabc993bc2bd10a2) | 2026-10-10 | docs: link released OCLP fork in both READMEs |
| [38d4650ece](https://github.com/b00t0x/WhateverXe/commit/38d4650ece1c89b4a68325c428e87f1797f49551) | 2026-10-10 | ci: use version-only release titles |
| [c3fec934e7](https://github.com/b00t0x/WhateverXe/commit/c3fec934e7ac716d7ae52a70914403d63c802c01) | 2026-10-10 | ci: build and package DEBUG/RELEASE artifacts with tagged draft releases |
| [4e86c65d2c](https://github.com/b00t0x/WhateverXe/commit/4e86c65d2cbab22be89ca776002d9d5666613ce9) | 2026-10-10 | docs: recommend 96MB DVMT and document fixed 60MB configuration |
| [f2ca6385ea](https://github.com/b00t0x/WhateverXe/commit/f2ca6385ea5e1a1c2c46552b4117aae140c533e3) | 2026-10-10 | docs: simplify usage, consolidate boot arguments and add roadmap |
| [bd210ffcd7](https://github.com/b00t0x/WhateverXe/commit/bd210ffcd7ca68f72981682b019dc3257fd3f7c2) | 2026-10-10 | docs: document OCLP requirements, add Japanese README and remove personal attribution |
| [1bbe56c1ec](https://github.com/b00t0x/WhateverXe/commit/1bbe56c1ec6987aeafbddff60affcf74ddcc3834) | 2026-10-10 | docs: separate public usage guides from private development records |
| [caacea36a2](https://github.com/b00t0x/WhateverXe/commit/caacea36a2bce20cd2dd65e3535d90e14553e4fb) | 2026-10-09 | Protect counted forcewake from IRQ reentry on both TGL and Alder-N |
| [52a309ce97](https://github.com/b00t0x/WhateverXe/commit/52a309ce97db01bab10ba7884b2ff3b75e2ee7a6) | 2026-10-09 | docs: refresh current live qualification in README |
| [b663ff418e](https://github.com/b00t0x/WhateverXe/commit/b663ff418e85f64678e4ea3661c104b2795249cf) | 2026-10-09 | docs: note operator-confirmed Tiger Lake hotplug |
| [45cef2c40b](https://github.com/b00t0x/WhateverXe/commit/45cef2c40b2910cbdebcb1e5cef19961dda84670) | 2026-10-09 | docs: record Tiger Lake automatic profile live validation |
| [f1230ce107](https://github.com/b00t0x/WhateverXe/commit/f1230ce107db46243dc3c59cdf2feac27c775e11) | 2026-10-09 | docs: qualify automatic Alder-N defaults on T8 |
| [9234c145e2](https://github.com/b00t0x/WhateverXe/commit/9234c145e220008c23db8258ff5bfa8f4ee3c2d5) | 2026-10-09 | Enable qualified Alder-N native display and RCS paths by default |
| [4ca39c546e](https://github.com/b00t0x/WhateverXe/commit/4ca39c546edfaf59bebd2deb2f4ed7254d1b2c67) | 2026-10-09 | docs: record masked-ID override and fuse independence test |
| [7dac37c486](https://github.com/b00t0x/WhateverXe/commit/7dac37c4868613b02e4f3369b33c15ecf2e0ccf3) | 2026-10-09 | docs: record Alder-N device selection live validation |
| [7a2725b6e0](https://github.com/b00t0x/WhateverXe/commit/7a2725b6e036ace9051c5c64b204718d1e72a0e5) | 2026-10-09 | Clarify physical ID and selected backend comments |
| [eb8757e55c](https://github.com/b00t0x/WhateverXe/commit/eb8757e55c559cfe6080471f1063a59eabfbf4b7) | 2026-10-09 | Select Xe backends through a shared PCI table and explicit device overrides |
| [cc4bbb72c6](https://github.com/b00t0x/WhateverXe/commit/cc4bbb72c6e9256f2a8f9f41ed4a1ef58dd21df8) | 2026-10-09 | Select provider backends from physical identity and validated binding |
| [43535bdbd3](https://github.com/b00t0x/WhateverXe/commit/43535bdbd306208280ad89cabde1d038a0c443b9) | 2026-10-09 | Unify boot options under wex and remove legacy aliases |
| [3b4d583942](https://github.com/b00t0x/WhateverXe/commit/3b4d58394280d2cc04f603b0344483f1ad28e24a) | 2026-10-09 | Record T8 Combo A and B hotplug validation |
| [a6f6e6494a](https://github.com/b00t0x/WhateverXe/commit/a6f6e6494af4dd55c7a480d4ef9f658830f7ff16) | 2026-10-09 | Document T8 split-driver and automatic Combo routing validation |
| [e3cd93f8ec](https://github.com/b00t0x/WhateverXe/commit/e3cd93f8ec8c6dbae239ff02c15a30e77b653080) | 2026-10-09 | Record successful MI646 reconnect after observer fix |
| [ab33128ea0](https://github.com/b00t0x/WhateverXe/commit/ab33128ea05167f982024b738c13b90e5879de66) | 2026-10-09 | Remove unowned display MMIO from scanout and HDCP observers |
| [786aa8501a](https://github.com/b00t0x/WhateverXe/commit/786aa8501ab09cfc1801cda10dd8ad45aa8940c3) | 2026-10-09 | Document hotplug trace and failed TC-cold comparison |
| [29402140d3](https://github.com/b00t0x/WhateverXe/commit/29402140d3232c5b5e7dc8fbd6bdf9c0b6d8f373) | 2026-10-09 | Expose live TC control boundaries for hotplug diagnosis |
| [14ebac5cf4](https://github.com/b00t0x/WhateverXe/commit/14ebac5cf402d6f8d0c6bf8ab6363f942e6d32b2) | 2026-10-09 | Map native TGL FIA transactions and retire fixed-port diagnostics |
| [9a39cf2324](https://github.com/b00t0x/WhateverXe/commit/9a39cf232489b36c89331116fc8862c98ba52da2) | 2026-10-09 | Discover TGL fixed DP through firmware candidates and live mode probes |
| [29125a419b](https://github.com/b00t0x/WhateverXe/commit/29125a419bb32a4872339d743ab9276c54da140a) | 2026-10-09 | Derive fixed Combo HDMI wiring from bounded VBT port data |
| [3465d7460e](https://github.com/b00t0x/WhateverXe/commit/3465d7460e847aedc594e66c3a420ee5d884737d) | 2026-10-08 | Document normal runtime without diagnostic probe kexts |
| [80099ea24a](https://github.com/b00t0x/WhateverXe/commit/80099ea24a338faf64c8d7c3d11707c4cda48b48) | 2026-10-08 | Preserve kernel ABI and wait for PCI publication before Xe admission |
| [673d99f014](https://github.com/b00t0x/WhateverXe/commit/673d99f014020907e2168ae844657da468a6a10e) | 2026-10-08 | Validate Mach-O kext lifecycle symbols before staging |
| [feca7eaa6b](https://github.com/b00t0x/WhateverXe/commit/feca7eaa6b5db079ee32e1d4b6e8bf3bd61437be) | 2026-10-08 | Extract WhateverXe and rename the TGL compatibility provider |

## Pull requests

| PR | Estado | Título |
|---|---|---|
| [#270](https://github.com/b00t0x/WhateverXe/pull/270) | merged | Release 0.8.7: heap depth, queue progress and native video fixes |
| [#231](https://github.com/b00t0x/WhateverXe/pull/231) | merged | Release WhateverXe 0.8.6 |
| [#205](https://github.com/b00t0x/WhateverXe/pull/205) | merged | Fix Safari video decoding and internal eDP handoff in 0.8.5 |
| [#198](https://github.com/b00t0x/WhateverXe/pull/198) | merged | WhateverXe 0.8.4 |
| [#160](https://github.com/b00t0x/WhateverXe/pull/160) | merged | WhateverXe 0.8.3 |
| [#119](https://github.com/b00t0x/WhateverXe/pull/119) | merged | Consolidate WEX 0.8.2 release notes |
| [#108](https://github.com/b00t0x/WhateverXe/pull/108) | merged | WhateverXe 0.8.1 |
| [#107](https://github.com/b00t0x/WhateverXe/pull/107) | closed | WhateverXe 0.9.0 |
| [#45](https://github.com/b00t0x/WhateverXe/pull/45) | merged | WEX 0.8.0 |
| [#8](https://github.com/b00t0x/WhateverXe/pull/8) | merged | WEX 0.7.0: USB-C, experimental DSI and compatibility fixes |
| [#7](https://github.com/b00t0x/WhateverXe/pull/7) | merged | Prepare WEX 0.6.1: DEBUG stack fixes and experimental eDP |
| [#6](https://github.com/b00t0x/WhateverXe/pull/6) | closed | Check generated Compat dependency versions |
| [#5](https://github.com/b00t0x/WhateverXe/pull/5) | merged | Fix Compat compatibility version |
| [#4](https://github.com/b00t0x/WhateverXe/pull/4) | merged | Release 0.6.0: mobile Xe-LP support and display lifecycle fixes |
| [#3](https://github.com/b00t0x/WhateverXe/pull/3) | merged | Prepare 0.5.0: Alder Lake-S support and graphics fixes |
| [#2](https://github.com/b00t0x/WhateverXe/pull/2) | merged | Release WhateverXe 0.4.0 |
| [#1](https://github.com/b00t0x/WhateverXe/pull/1) | merged | Prepare 0.3.0: Big Sur through Tahoe and standalone graphics packages |

## Releases

| Tag | Publicação |
|---|---|
| [0.8.7](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.7) | 2026-12-01T10:34:04Z |
| [0.8.6](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.6) | 2026-11-26T15:41:53Z |
| [0.8.5](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.5) | 2026-11-24T13:36:47Z |
| [0.8.4](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.4) | 2026-11-23T14:28:10Z |
| [0.8.3](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.3) | 2026-11-17T13:55:53Z |
| [0.8.2](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.2) | 2026-11-12T18:22:11Z |
| [0.8.0](https://github.com/b00t0x/WhateverXe/releases/tag/0.8.0) | 2026-11-07T15:25:19Z |
| [0.7.0](https://github.com/b00t0x/WhateverXe/releases/tag/0.7.0) | 2026-11-02T09:41:02Z |
| [0.6.1](https://github.com/b00t0x/WhateverXe/releases/tag/0.6.1) | 2026-10-27T18:21:05Z |
| [0.6.0](https://github.com/b00t0x/WhateverXe/releases/tag/0.6.0) | 2026-10-26T18:05:22Z |
| [0.5.0](https://github.com/b00t0x/WhateverXe/releases/tag/0.5.0) | 2026-10-24T08:03:31Z |
| [0.4.0](https://github.com/b00t0x/WhateverXe/releases/tag/0.4.0) | 2026-10-22T03:17:11Z |
| [0.3.0](https://github.com/b00t0x/WhateverXe/releases/tag/0.3.0) | 2026-10-19T16:57:44Z |
| [0.2.3](https://github.com/b00t0x/WhateverXe/releases/tag/0.2.3) | 2026-10-10T14:15:47Z |
| [0.2.2](https://github.com/b00t0x/WhateverXe/releases/tag/0.2.2) | 2026-10-10T04:08:47Z |
