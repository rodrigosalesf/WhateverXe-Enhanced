# XeGfx — macOS integration reference study

2026-12-06. Owner-directed change in strategy: develop and qualify the macOS-facing contracts early, in parallel with the backend foundation. No hardware activation, copied donor offsets, changes to the production stack or expansion of the current stage ceiling.

## Exact source references and limitations

Reference WhateverXe main: 5d17a1b76b4644ecba92ea3f9372185845db8413 (repository snapshot, not proof of the exact installed binary). Reconcile the owner's selected working artifact with its source SHA before attributing its physical behavior to any implementation.
Reference XeGfx upstream: watchthelight-labs/WTLIntelGfx 972d75a30c1bc95c6b68987190072840de1d6b02. Experimental branch before this document: 192fabfd4d91c473076da7fa4d9e6a58d1e933a7.

Reviewed WhateverXe/kern_start.cpp, kern_host.cpp, kern_host.hpp, kern_graphics_activation.hpp, kern_tgl_fb_binding.hpp, AppleIntelTGLCompat/AppleIntelTGLCompat.cpp and GraphicsPolicy.plist, technical guide. Reviewed upstream shim/src/xnu/xg_kext.cpp, docs/HOW-IT-WORKS.md, kexts/XeGfxIntelFB/Info.plist and intelfb.cpp; listed accelerator, AGDC and NMIntelFB source directories. Full accelerator/plugin/transport source audit remains pending.

## Integration matrix

| Contract | WhateverXe evidence | XeGfx evidence and next step |
| --- | --- | --- |
| Activation | kern_start.cpp Lilu pluginStart calls host.init then publishes WhateverXeGraphicsABI | XeGfxResident matches IOResources via XeGfxArm; separate loaded, ready, authorized and failed states; qualify publication/lifetime without GPU access. Never reuse the WhateverXe activation token. |
| Hardware identity | kern_host.cpp waits for published IOPCIDevice, reads physical profile, rejects unsupported routes | Restricted candidate stage 0/2 snapshot; align exact ADLP identity and completeness, bounded enumeration and invalid reads; observation never establishes exclusive ownership. |
| Dependencies | XeHost::processKext waits for graphic stack; provider and IOSurface/graphics/accelerator prerequisites; resolves already-loaded dependencies | Define explicit typed dependency graph for backend and independent macOS adapter; no static dependency on WhateverXe or premature IOKit matching. |
| Memory sharing | kern_host.cpp probes IOSurface pixel-format, plane, ID and color-matrix ABI; kern_tgl_fb_binding.hpp checks donor object associations under owner lock | Upstream GEM maps through IOMemoryDescriptor and DRM mapping ioctls. Process-local dma-buf/sync_file stand-ins cannot be assumed to satisfy IOSurface cross-process sharing. Audit lifetime, fence ownership, mapping bounds and teardown. |
| Framebuffer and presentation | native AppleIntelFramebufferController, IOFramebuffer/IOGraphicsFamily; validated path/plane/port ownership | Upstream XeGfxIntelFB personality is explicitly 0x7d678086, not 46A3; inspect NMIntelFB separately. Preserve existing console; no ID substitution, probe score takeover or donor offsets. Establish display ownership and vblank/flip contracts separately. |
| Acceleration | host observes IOAcceleratorFamily2; AppleIntelTGLCompat participates in native driver path | upstream stage 7 sets nmxgpu-claimed and rematches GPU; XeGfxAccel uses platform DRM transport. No stage 7 activation; inspect exact ABI, matching, user-client authorization, plugin and capabilities. |
| Backlight and power | kern_host.cpp uses AppleBacklight hooks and framebuffer/accelerator sleep notifications | define single ownership of each engine, power transition, interrupt and display resource. Do not port private donor hooks to i915 blindly. |
| Policy | GraphicsPolicy.plist matches IntelFBClientControl only under N97FramebufferBackendReady | upstream XeGfxAGDC separate module; qualify AGDC need, match scope, service lifecycle; no fabricated readiness or family capabilities. |

## Implementation plan, parallel with Foundation

1. Read-only static inventory at exact SHAs: entry points, personalities, dependencies, callback timing, user clients and ownership boundaries. Compare exact working artifact once identified. Map IORegistry service topology with existing evidence; request a small read-only baseline only if required and not already available.
2. Define an independent, versioned macOS-facing activation and dependency contract. Host tests first: wrong/missing ABI, unknown/duplicate PCI, dependency order permutations, concurrent publication, partial failure, absent resources and stale generation. No publication that implies operational hardware. Stage 0/2 only.
3. Map framebuffer, IOSurface and accelerator interfaces before deep hardware implementation. For every interface identify producer/consumer, supported OS/ABI, object lifetime, synchronization, memory visibility, failure path and measurable acceptance criteria. No private offsets transferred from native TGL objects.
4. Prototype the smallest non-hardware adapter contract in host tests. Keep one owner for GT, display, GGTT mappings and power unless a verified explicit ownership partition exists. Unknown means blocked. Do not load both active render drivers.
5. Only after the existing hardware gates: prove offscreen GPU completion and guarded readback, then process-sharing and presentation. Establish a working integration path before claiming feature or performance improvement.

## Qualification

Prebuild host gate plus targeted negative controls; later target collection symbol/KPI checks, signatures and artifact manifest; isolated bootable test system; no global installer on production system. A service registration, successful link, Metal family string or native driver's presence is not a rendering result. No changes to runtime or stage limit in this documentation commit.
