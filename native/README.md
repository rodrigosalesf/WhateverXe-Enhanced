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
signing. Check `otool -L` and `codesign -dv` on the local output. Run the following checks from the wex build directory. The image test
compares the complete active rows of a 49×41 translation, cut and unchanged
fixture, including a direct repeat, two pooled renders and a drained main
queue. The independent translation oracle covers the interior of the synthetic
luma fixture. The P010 test measures a known RGBA16Float midpoint from
synthetic 16-bit luma and supplied colors, excluding Core Video conversion.

```sh
./PipelineIdentity
./FramePacerTests
./ColorMotionTests Motion.metallib
MTL_DEBUG_LAYER=1 ./ColorMotionTests Motion.metallib
```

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
// Serialize encoding and commit in order on engine.queue. Consume the
// output in this command. Read the per-result cut only after completion.
```

The workspace owns its five texture leases until replacement or teardown.
Every GPU command using it also retains the leases through completion.
Flow fields remain direct Metal allocations. Each result owns a dedicated
shared cut buffer because presentation may read it after the GPU callback.
The direct path remains the default. Set `WEX_MOTION_POOL=1` to opt in when
launching the wex build of WEXMotion with generation enabled. No test starts
screen capture. The existing source selection and permissions still apply.

## XePlayer opt-in and preserved path

```sh
work/build/apps/wex/XePlayer --help
work/build/apps/wex/XePlayer --wex-graphics --frame-gen /path/to/Motion.metallib video.mp4
```

`--frame-gen`, `--p010-fg` need the compile option `WEX_MOTION`. `--wex-graphics`
runs MotionCore on the engine queue using pooled textures and samples the
midpoint directly in the display pass. This removes the redundant render
into a shader-only texture and avoids the BGRA-only copy pipeline for float
output. AVPlayer controls decoding and audio. Run the optional visible test
with synthetic SDR clips from the wex build directory. The test requires
FFmpeg with libx264 and libx265 and writes to a new temporary directory.

```sh
bash /path/to/native/scripts/player-smoke.sh
```

The ordinary `options` switches (`--gpu`, `--smoke`, `--ten`, `--metalfx-spatial`,
`--trace`, etc.) preserve defaults and the original fallback path. Existing
NV12/P010 IOSurface creation, `CVPixelBufferPool`, `CVMetalTextureCache` zero-copy
sampling and `MTLFXSpatialScaler` remain when the opt-in is absent. The engine
does not control AVPlayer's frame scheduler; submission remains asynchronous
and resources are retained until GPU completion. The original nominal-Motion
rate gate, duplicate/cut handling, MetalFX display path and on-error native
fallback remain present.

## Attribution and validation boundary

See [Licenses](Licenses) and the original copyright notices in `Motion/`,
`MotionCore/`, `Motion/CapturePreview.swift`, and `MotionCore/Sources/WEXMotionCore/VideoLuma.swift`.
They describe the historical work on which these application fixtures are
based, not external Windows desktop/game binaries or a diagnostic replay.
The headless fixtures cannot establish the cause of the historical BGRA
mismatch, desktop capture correctness, decoder hardware selection or
performance. The smoke log counts presented frames separately from
successful midpoint generation. Keep both application integrations opt-in.
