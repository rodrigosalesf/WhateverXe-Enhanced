# Native applications: WEX Motion and XePlayer

These optional application sources are preserved from the local GPE hand-authored
baseline (`work/recovery/gpe-52690b8`, native-experience snapshot provenance).
They are not a WEXGraphics driver or an engine implementation. No installed app
is replaced. Original child source licence notices are retained; see
[Licenses](Licenses). Motion's EASU/RCAS Metal adaptation is derived from AMD
FidelityFX FSR 1, with the MIT notice in [LICENSE-FidelityFX.txt](Licenses/LICENSE-FidelityFX.txt).
The pacer, persisting and capture host are project-authored macOS sources.
The app is screen-capture software: it is **not** run in unattended validation.
The existing permissions, UI, defaults and user installs are untouched.

## Build locally

Requires macOS, the Xcode SDK, `swiftc`, Metal command-line tools and
`codesign`. There are no Homebrew dependencies. From the workspace directory:

```sh
bash work/WhateverXe-Enhanced/native/scripts/build-apps.sh baseline
bash work/WhateverXe-Enhanced/native/scripts/build-apps.sh wex
```

Artifacts and logs are written under `work/build/apps/{baseline,wex}`. The
baseline build needs no WEXGraphics module. `wex` links the real, separately
built dynamic `WEXGraphics` library (`WEX_GRAPHICS_BUILD_DIR` optionally points
to its release directory containing `libWEXGraphics.dylib` and `Modules`). The
application code binds only public pool APIs; no fake engine is compiled here.
The `-D WEX_GRAPHICS` guard preserves builds without the optional dependency.
The opt-in executables use `@loader_path` with the dylib beside them and ad hoc
signing. Check `otool -L` and `codesign -dv` on the local output. These checks
confirm linkage, not pixel correctness. An independent GPE shader-only host
passed the original BGRA/P010/pacing fixtures; the 16:34 local opt-in A/B host
did execute and retire the pool but did not establish equal output against the
direct graph (early host observations even differed between direct passes).
The pooled path therefore must not be described as output-qualified. This
build and early pool exercise do not qualify an engine or rendering output.

## MotionCore opt-in

Existing `MotionCore(device:library:)`, `encode(first:second:in:scale:convert:)`
and on-demand direct-Metal workspaces remain intact. An explicit, additional
initializer:

```swift
import Metal
import WEXGraphics
import WEXMotionCore

let engine = try GraphicsEngine(device: device)
let motion = try MotionCore(device: device, library: library, graphics: engine)
// Encode and commit on engine.queue. Submit a new pair after retirement if
// the earlier graph is still in flight. Hold the result until its drawable
// presentation completes; do not resolve-and-reuse the cut while readback is pending.
```

The pooled texture graph has luma A/B, color A/B and output (five engine
leases); flow pyramid fields are still direct Metal allocations. The four-byte
scene-cut buffer is a shared engine slab lease at its nonzero suballocation
offset. Resource retirement happens after command completion; the next graph
is refused synchronously while that lease set is pending. The default owns
the legacy Metal objects without a pool. `WEX_GRAPHICS` compile guard has no
effect on default deployment. Compute PSOs remain direct Metal because the
engine public PSO cache is for render pipelines.

Motion capture host must be launched explicitly; it never starts from build or
tests. Use the original filters and source selection syntax on a local build.
`SCStream`, CoreVideo source textures, MetalFX/SpatialScaler and the preview
UI are unchanged. No Screen Recording permission is requested or granted by
the project. The opt-in is currently the MotionCore engine library rather
than a capture-host screen-capture mode.

## XePlayer opt-in and preserved path

```sh
work/build/apps/wex/XePlayer --help
work/build/apps/wex/XePlayer --wex-graphics --frame-gen /path/to/Motion.metallib video.mp4
```

`--frame-gen`, `--p010-fg` need the compile option `WEX_MOTION`. `--wex-graphics`
uses `GraphicsEngine` for the final midpoint render target (engine texture pool,
layout `[.shaderWrite, .shaderRead]`, copy only inside the same command buffer,
release after completion and after presentation), and the MotionCore cut-buffer
path. It does not replace AVFoundation/AVPlayer software/video decoding. AVPlayer
retains decoding and audio clock. Local MP4/WebM may use the optional PyAV CPU
decode stream (`--stream`), and the baseline `direct.sh` launcher preserves that
route. The default does not encode H.264/HEVC or provide a hardware encoder.
The real engine library currently accumulates reused pooled allocations but
has unresolved rendering issues reported by the engine work; it is an active
development dependency. Do not use this opt-in as production playback until
both its headless output comparison and the engine qualify it.

The ordinary `options` switches (`--gpu`, `--smoke`, `--ten`, `--metalfx-spatial`,
`--trace`, etc.) preserve defaults and the original fallback path. Existing
NV12/P010 IOSurface creation, `CVPixelBufferPool`, `CVMetalTextureCache` zero-copy
sampling and `MTLFXSpatialScaler` remain when the opt-in is absent. The engine
does not control AVPlayer's frame scheduler; submission remains asynchronous
and resources are retained until GPU completion. The original nominal-Motion
rate gate, duplicate/cut handling, MetalFX display path and on-error native
fallback remain present.

Instrumentation: optional engine texture `stats.{allocations,reused,inUse}`
and final-output retained counts supplement the existing `--trace` output.
The direct decode pipelines and original counters remain; this is not a
whole-player allocation or latency improvement claim.

## Attribution and validation boundary

See [Licenses](Licenses) and the original copyright notices in `Motion/`,
`MotionCore/`, `Motion/CapturePreview.swift`, and `MotionCore/Sources/WEXMotionCore/VideoLuma.swift`.
They describe the historical work on which these application fixtures are
based, not external Windows desktop/game binaries or a diagnostic replay.
Original shaders and public interfaces are exercised by real headless host
fixtures; the opt-in A/B run is **unqualified** (not a pixel-equality pass).
A compiled host is not evidence of a window, display presentation, decoder
selection, correctness under capture, or A/B performance in an app session.
No screen capture, UI playback, user installation or long-running test was
initiated for this integration. The `--help` path is used without opening a window.
