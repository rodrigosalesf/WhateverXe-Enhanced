# IntelMediaBridge — delivery roadmap

**One objective:** new Intel Xe-LP hardware video decoding on the Acer Aspire 5 A515-57 (i5-12450H, Alder Lake-P 8086:46A3, macOS Tahoe x86_64), cooperating with WhateverXe and the existing GPU owner. No numbered phases, new experimental player or unnecessary subsystem rewrites.

## Baseline — keep what works

0.3.0 at [246aea1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/246aea1691907cfdbc72553f5fcdc58663d7d94e) passed [IntelMediaBridge CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48725540689). Preserve DriverKit/host/client, Core/HAL/Surface, transactional transport, CPU DarwinMediaKPI, selected iHD resource sizing, VP9 header/probability preparation, AV1 video subset and existing CI. Historical qualification and limitations remain in [PROGRESS](Documentation/PROGRESS.md), [QUALITY](Documentation/QUALITY.md) and [LIMITATIONS](Documentation/LIMITATIONS.md). The current product is unsigned SDK_ONLY: no custom GPU executor, activated dext or physical decode is qualified.

## Three deliverables, in dependency order

| Deliverable | Done when |
| --- | --- |
| **Connect WhateverXe + IntelMediaBridge** | Identify a genuine cooperative GPU-owner route and integrate it with the existing HAL/KPI; prove that the authorized service and client can exchange an actual owner-managed media operation. Preserve the graphics owner. If no such route exists, report the precise missing dependency and stop expanding unrelated infrastructure. |
| **Decode one real VP9 P0/NV12 frame** | Complete only codec/resource work needed for the first frame, using the iHD-derived implementation and a real owner executor; obtain legitimate signing/activation and validate on 8086:46A3. Correlate operation, completion, accelerator identity, engine evidence and independently compared output. NativeVideoToolbox is a separate control, not a substitute for a new iHD decoder. |
| **Make it useful** | After the first verified frame, extend to continuous VP9, P2/P010 and AV1 Main 8/10-bit, then 1080p/4K30/4K60. Measure dropped frames, CPU, latency, power, surface copies and ten-minute stability. Verify H.264/HEVC, WindowServer, display and sleep/wake regressions. Integrate existing clients and public MediaExtension where viable; document actual application support and installation/removal. |

## Immediate work

The current owner review is recorded in [COOPERATIVE-BACKEND](Documentation/COOPERATIVE-BACKEND.md).
WTL/IrisXe require their own i915 owner; no AppleIntel media submission contract
was demonstrated. Version 0.3.1 corrects native target identity and makes the
existing products ready for legitimate local signing when credentials exist.
These corrections do not complete the first deliverable. The next prerequisite
is the exact native owner's context/import/bind/submit/retire contract; do not
add a discovery-only broker or expand codec preparation to mask its absence.

Use the reviewed WTLIntelGfx, IrisXe and AMD source paths to assess the missing owner services: media context, validated resource import, GPU address space, codec-specific submission, completion, coherency, safe retirement and reset/power. WTLIntelGfx's independent ownership is not evidence of coexistence with AppleIntelTGL. A WhateverXe complement is conditional on a demonstrated, authorized owner contract, not a generic privileged interface. Keep changes isolated from main and the stable kext/EFI.

Complete VP9 persistent context banks and entropy-feedback semantics only as needed by the selected route; AV1 global motion/default CDF and Gen12 Full-Feature/Free-Kernel dependencies are remaining codec work, not substitutes for the owner integration. Reuse the existing parser, transport, surfaces, KPI, comparator and test infrastructure. Signing/provisioning can proceed independently with genuine Apple authorization.

## Essential references

- [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [architecture](https://github.com/watchthelight-labs/WTLIntelGfx/blob/main/docs/HOW-IT-WORKS.md) · [46A3 report](https://github.com/watchthelight-labs/WTLIntelGfx/issues/3)
- [IrisXe-macos-driver](https://github.com/zep245/IrisXe-macos-driver)
- [VCN Video Decoders](https://github.com/wh0ami7/vcn-video-decoders) · [RyzenStatus Utils](https://github.com/DrogaBox/ryzenstatus-utils) · [user-supplied Reddit discussion](https://www.reddit.com/r/hackintosh/s/PpyJ9xf7zc) (short link not independently resolved in prior review)
- [FreeBSD DRM-KMOD](https://github.com/freebsd/drm-kmod) · [LinuxKPI](https://github.com/freebsd/freebsd-src/tree/main/sys/compat/linuxkpi)
- [Intel iHD](https://github.com/intel/media-driver/tree/1b5e6626308a50878b2cd593f7fddc63902597bd) · [GmmLib](https://github.com/intel/gmmlib) · [i915](https://github.com/torvalds/linux/tree/master/drivers/gpu/drm/i915)
- [WhateverXe](https://github.com/b00t0x/WhateverXe) · [WhateverXe-Graphics](https://github.com/b00t0x/WhateverXe-Graphics) · [DriverKit](https://developer.apple.com/documentation/driverkit) · [MediaExtension](https://developer.apple.com/documentation/mediaextension)

Verify exact revisions and per-file licenses; do not copy incompatible or proprietary payloads.

## Non-negotiable release criteria

No second GPU owner, arbitrary privileged access, protection bypass, fabricated completion or silent CPU fallback. No automatic installation or modification of stable EFI/main. Preserve existing DEBUG/RELEASE, sanitizers, static analysis and license gates; add only tests required for new code and regressions. A green CI, parser output, allocation or native decoder property is not physical acceleration. Publish exact source, artifacts and evidence; classify unavailable hardware/signing explicitly. If cloud execution cannot reach the Acer, deliver a reproducible authorized validation procedure, not a claim of success. No Metal/Vulkan, DRM or HDMI audio scope expansion.
