# NGA-01–19 — Next Generation Graphics Architecture
Consolidated research, 2026-12-20. Target Acer A515-57, i5-12450H, Xe-LP 8086:46A3, subsystem 1025:1616, Tahoe 26.7.3 25G342. Goal: modernize actual graphics architecture, not merely advertise Metal 3.

## Reproducibility
GitHub branch lab/nga-tahoe-inventory; GitLab branch lab/nga-cross-platform. Stable v0.9.0-enhanced-acer.1, Graphics 0.4.6 pinned 85767abfcebaa200b4fee22a1a198d08c9bdb1b0, Compat 0.8.1 pinned 5e3005d4635503f96d5569fec99eb0a451fa3d12. Build python3 tools/build.py --release; tests python3 tools/test.py. Review current source and release before changes. All VM GPU results concern virtual devices, not physical Xe-LP.

## Research ledger
GitHub run links use https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/<ID>; GitLab links use https://gitlab.com/whateverxe-enhanced/whateverxe-enhanced/-/pipelines/<ID>.
| Stage | GitHub run | GitLab pipeline | Result |
|---|---|---|---|
|01|50565063401|—|39 matching bundles; Intel VM Metal3 false, AB Tier1, heap/ICB false, empty archive creation true|
|02|50565312762|—|Standalone ICL/KBL graphics, framebuffer, Metal, IOAcceleratorFamily2 and IOSurface executables absent; dyld_shared_cache_util unavailable|
|03|50565483063|—|Boot/System KC and x86_64h dyld cache plus subcaches located in Preboot Cryptex; VA/VAME standalone present|
|04|50565622321|3223609644|Intel VM HW H264/HEVC/VP9/AV1 false; ARM H264/HEVC/AV1 true, VP9 false; ARM AB Tier2; GL27 inventory no Intel bundles|
|05 R1/R2|50568889968|3223676531|R1 missing path; R2 actual compute a[i]=i*3+7 verified for 1024 uints across four environments|
|06|50569394251|3223685176|Intel heap unavailable; archive serialize abort; other three heap and archive roundtrip|
|06 R2|50570810748|3223707480|GH ARM heap true, archive empty/populated exit133, add exit0; Intel heap false empty132 populated134; GL heap true empty133 populated0; no pipeline reuse verified|
|07|50571301809|3223717769|187 common symbol references; modern-only108 Intel/109 ARM; GL27 pair unavailable|
|07 R2|50571570902|3223721640|Pinned Graphics payload comparison across six OS directories|
|07 R3|50571840924|3223725414|Mach-O section hashes; only three differing executable bytes Big Sur vs Tahoe across accelerator/framebuffer/MTL|
|07 R4|50572050332|3223728930|Disassembly of compiler-related differences; semantics not fully proven|
|08|50572216304|3223731156|Five inventories, manifests, symbols, signing and cache paths; no full binaries published|
|09|50572368129|3223733673|4327 kext occurrences, 964 candidates; DEXT count zero due parser bug|
|10|50572674671|3223738194|22 DEXT names per environment; none identified as graphics|
|11|50572869464|3223741409|88 DEXT executable occurrences; installed blacktop ipsw; size differences not proof of ABI|
|12|50573191438|3223745798|Actual Intel ICL Metal extraction from x86_64h cache; ARM/paravirt extraction unsuccessful|
|13|50573768939|3223758459|ICL/KBL Metal extracted on Intel Tahoe and Sequoia; initial import parser faulty|
|14|50574212658|3223774454|Corrected nm parser; Tahoe TGL372, ICL424, KBL406 imports|
|15|50574441330|3223778522|61 shared additional imports Tahoe, 64 Sequoia; TGL-only9|
|16|50574736087|3223784257|Symbol/disassembly context; compute verified; GH ARM ICB creation only, no ICB execution|
|17|50575367551|3223795362|55 isolated C++ checks pass; baseline failed; no driver integration|
|18|50576202213|3223808015|60 isolated checks pass; baseline 1490 approvals across five environments, all pipelines failed; logs incomplete|
|19|50578941789|3223856906|132 graphics fileset occurrences, 33 each in four environments; GL27 zero; 40 extraction attempts failed; inventory pipelines green|

## Donor provenance and executable evidence
kern_donor.cpp explicitly references internal 20A2314a donor for DP1 bring-up only; not proof of provenance of every binary. Six OS payload directories are adapted distributions, not independent historical Apple binaries.
Accelerator __TEXT,__text 578517 bytes SHA256 aceaca52797619318be8e439300b26193b1f4d20fbad71d0c5fdc1e3b32fe777.
Framebuffer 617888 bytes SHA256 793cb342b0c7d31c6f1a6fd3d4afee33a32a4dc80472b1edfc893c589354e99c.
MTL 640302 bytes: BigSur c4bc1d7cf09ca38c18f8495f07744874adf04999e9bf46a18414a56a5c08dad0; Monterey/Ventura 4842ee13b0157e4569b6b4393ad363b33a38132914857c2666ac306cf23a643d; Sonoma/Sequoia/Tahoe 651071f050f76bfec1e8a4f3fb61e84610f11d9cb25fb45671e84499f2b3c647.
Disassembly 0x221ed movq $0x18,(%rsp) changes to $0x118 near initWithTargetData:cacheUUID:pluginPath:device:compilerFlags:. 0x261d9 movl $0xf3e,%eax changes 3902→31001→32023; likely compiler version, exact function unknown. Section offsets 131362,147722,147723.
Preserve native GPUCompiler AIR-v4 serialization, exact symbol/byte guards, compiler adapter, OS-specific impostor/TGLVA, POSH ownership, depth/stencil layout, MPS vector conversion, VA shader translation, Gen12 AVC VDEnc and VPHAL fallback. Read upstream docs/SOURCES.md and compatibility docs.

## Modern Intel user-space references
Tahoe ICL extracted 8092256 bytes SHA256 8c3ce37d8cbe6986faa62b95709629bedef5fb6793baaea7967ddc27e97d4799; KBL 7473472 bytes 886c7d7009f9585110110ea785ec8866bae9bdaf95f30c05e67e92ca3786ec2e.
Sequoia ICL 8083296 bytes 4b67013b027d460be3b35c968b34dc46bdf1eb8059c0e3ec2e2e1a4cd1231bcf; KBL 7470040 bytes 76bbd506d76003a4fef5020616d971610c6b69b6ab696c4ed655aa844c4d0d4b.
Tahoe text sizes TGL640302 ICL788050 KBL767886. Imports 372/424/406; 61 shared additional imports, not evidence of functional support. Sequoia ICL427 KBL409, 64 additional.
Candidates: MTLBufferRelocation, MTLIOAccelVisibleFunctionTable, MTLTargetDeviceArchitecture, _MTLFunctionHandle, _MTLIndirectDispatchThreadgroupsArguments, _MTLIndirectDispatchThreadsArguments, _MTLIndirectRenderCommand, MTLIOAccelIndirectCommandBuffer, IOSurfaceGetBaseAddressOfPlane, IOConnectCallScalarMethod, MTLCopyAllDevices, GPU raw counters, __MTLInvalidResourceIndex. Modern paravirt references IOGPUCommandQueueGetID, IOGPUMetalCommandBuffer/Queue/Heap/IndirectCommandBuffer, MTLCommandQueueDescriptor, PGSerializerIndirectComputeCommand/RenderCommand. Verify ownership, signature, layout, lifecycle and execution before adapting. Do not transplant incompatible hardware instructions.

## Kernel collections
Tahoe Intel SystemKernelExtensions.kc offsets: ICL336052224, ICLLPFramebuffer337338368, KBL340492288, KBLFramebuffer341516288, CFLFramebuffer333344768, ParavirtGPU344555520, IOAcceleratorFamily2 347492352, IOGPUFamily348721152. Mach-O magic cffaedfe. Offsets specific to analyzed file. LC_FILESET_ENTRY parser succeeded; extraction failed. ARM-labelled Tahoe runners exposed identical Intel collection inventory in GH, so verify actual slice and architecture before inference. GL27 zero may be path/parser/layout limitation, not proof of absence.
Next: inspect ipsw help/source, parse segments/sections/fixups/symbol tables with bounds checks and fixtures, extract derived evidence locally. Do not redistribute proprietary binaries.

## NGA18 baseline
Intel 307 passed/63 failed each; GH ARM 292 passed/69 failed; GL ARM 292 passed each. Fully_executed false. Preserve per-job logs next time; distinguish fixture/architecture/dependency failures from regressions. Existing NGA core only boolean admission and range checks; no actual ABI resolver. Do not claim driver modernization yet.

## NGA20 implementation mandate
Parallel implementation and research, not another diagnostics-only cycle. Branch from verified current source, preserve stable EFI and existing functionality. Implement real opt-in ABI resolver using verified Lilu contracts; compiler integration in user space where appropriate; resource lifetime, IOSurface, DMA, GGTT/PPGTT, coherency, heaps and zero-copy; queues, fences, barriers, completion, scheduling, reset recovery; display/WindowServer frame pacing and power management. Prioritize a small complete vertical integration with real execution before expanding. No fake capabilities. Metal3 secondary. Preserve H264/HEVC, display13, HDMI, sleep, RPS, dithering; VP9 companion requirements remain. Test compute/render outputs, ICB execution not creation, archive reuse not serialization alone, memory integrity, frame pacing and energy. Baseline package power historical Ubuntu ~3W, macOS ~5–6W; remeasure matched conditions. Use local hardware, GitHub/GitLab only for CI. TDD, sanitizers, per-test logs, N0 hypothesis/N1 docs/N2 binary/N3 compiled/N4 controlled execution/N5 integration/N6 measurable benefit/N7 sustained stability. No automatic stable EFI overwrite or reboot; backup and rollback before experimental boot. Preserve user changes. Commit original code and derived reports, not Apple binaries.

## Sources
https://github.com/b00t0x/WhateverXe-Graphics
https://github.com/apple-oss-distributions/xnu
https://developer.apple.com/documentation/metal
https://developer.apple.com/documentation/driverkit
https://github.com/acidanthera/Lilu
https://github.com/acidanthera/MacKernelSDK
https://github.com/acidanthera/WhateverGreen
https://github.com/acidanthera/OpenCorePkg
https://github.com/intel/intel-graphics-compiler
https://github.com/intel/compute-runtime
https://github.com/intel/media-driver
https://github.com/torvalds/linux/tree/master/drivers/gpu/drm/i915
https://github.com/torvalds/linux/tree/master/drivers/gpu/drm/xe
https://gitlab.freedesktop.org/mesa/mesa
https://github.com/llvm/llvm-project
https://github.com/blacktop/ipsw
https://github.com/tsuchinaka/XePlus
https://github.com/AbyanDimas/XeAV1
https://github.com/AbyanDimas/XeVPx
https://github.com/medkintos/VPXFixUp
https://github.com/medkintos/VP8MetalDecoder
