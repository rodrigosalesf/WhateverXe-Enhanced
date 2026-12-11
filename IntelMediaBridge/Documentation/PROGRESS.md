# Implementation and evidence status

Phase II starts exactly at `ae26bc1aee3c27436d23c180840dbe2ce68c1e46`.
The production branch was checked before editing and had no later commit.
Its [CI 48711111495](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48711111495)
completed successfully. Work is isolated on
`codex/intel-media-bridge-cooperative-backend`; main, the production branch,
WhateverXe, AppleIntelTGLCompat and EFI are unchanged.

**No physical VP9/AV1 frame has been observed on the Acer.** Phase II implements
a conditional public native backend; it does not provide a new iHD GPU backend
or add VP9 support to a native decoder that does not already expose it.

| Work | Implemented | Software verification | Physical status |
| --- | --- | --- | --- |
| VP9 P0/P2 picture preparation | Complete uncompressed header, segmentation, quantization, filter parameters, tiles, reference syntax, resolution changes, show-existing, transactional commit/cancel, flush/seek/EOS | GCC C++17, ASan/UBSan, independent libvpx/FFmpeg fixtures and iHD probability-plan oracle passed locally | No entropy decoding or GPU output by this front-end |
| iHD portable state | DetermineInternalBufferUpdate decision port; preserved probability initializer; four normative WebM dequantization tables | Original iHD method compiled independently for ten state transitions; source hashes/notices audited | GPU probability writes/save/restore and entropy feedback remain absent |
| DriverKit frame transport | Additive ABI-1 selectors; 32 MiB frames in 2 KiB chunks; 64 MiB/client and 128 MiB/process limits; isolated transactions and syntax state | Actual Service::dispatch tested with 76 KiB VP9, replay/stale/cross-client rejection, quotas, cancel, flush and EOS | Activated dext transport not executed |
| NativeVideoToolbox VP9 P0 backend | Required hardware selection, observed registry identity 8086:46A3, required accelerator ID, synchronous native callback, retained completed NV12 IOSurface, bounded export leases | Debug/Release x86_64 SDK build and native admission tests passed in CI48719104317; no decode test | Conditional native decoder support; no target execution |
| Product client path | Authorized dext prepare -> native backend -> actual callback -> syntax commit -> locked raw NV12 export | DriverKit, host and client Debug/Release compiled; 21 Xcode analysis invocations passed | First visible key frame command not run on Acer |
| AV1 Main 8/10-bit portable work | Full retained sequence state; complete reduced-still picture header, tile groups, segmentation/filter/restoration and film-grain parameters | Six real libaom streams, FFmpeg header traces, malformed/truncated inputs and ASan/UBSan passed locally | Video/inter references, entropy decode and grain synthesis absent |
| Independent VP9 reference | Shipped 1080p encoded test pattern, reproducible software reference helper and fixed NV12 SHA/CRC | FFmpeg native software decoder produced 3,110,400 bytes with recorded SHA and CRC32C | Reference only, never reported as product or hardware output |
| Native surfaces | Existing pools preserved; retain/validate an externally completed native buffer through public CoreVideo/IOSurface APIs | Native allocation/retention tests passed in both macOS configurations | No generic GPU import, private mapping or zero-copy claim |
| Signing/install | Existing authorized host/client lifecycle retained; build version raised to 2 | Unsigned SDK_ONLY packaging remains explicit | Apple certificates/profiles absent; not installed |
| Custom iHD/MOS cooperative owner | Alternatives and missing operations traced in native code and Lote 6 | See cooperative analysis | Blocked: no authorized owner context/resource/submit/fence ABI found |

The complete local CMake build and all **7 portable CTest suites** passed with
GCC 14.2 and ASan/UBSan (`detect_leaks=0`, executor ptrace limitation). Clang and
Apple SDKs are absent locally. The implementation at
`c0dbc2c33b1691694d008208da68bfc5a503d57c` then passed
[CI48719104317](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317):
7/7 portable CTests and 8/8 native/software CTests in each Darwin configuration,
Debug Xcode analysis (21 gated invocations), 10 standalone Darwin production
units, license audit and Debug/Release SDK_ONLY packaging. These are actual CI
results; they do not qualify activation or physical decoding. Artifact manifests
retain each subsequent build's exact source identity. Failed/cancelled attempts
and their corrections are recorded in [QUALITY.md](QUALITY.md).

The public native backend is a useful owner-managed execution route, with a
strict first-frame admission path. It preserves native resource allocation,
scheduling, cache management and reference ownership. Hidden frames and native
configuration changes reject explicitly. The synchronous native call has no
application-enforced deadline; it is not an asynchronous recovery scheduler.

No FPS, 4K30/4K60 stability, energy, thermals, WindowServer regression, physical
engine activity or target H.264/HEVC regression result has been measured.
Historical Phase I CI evidence remains in [QUALITY.md](QUALITY.md).
