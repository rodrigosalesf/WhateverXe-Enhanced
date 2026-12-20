# WexRenderRuntime

WexRenderRuntime records bounded, CPU-authored RGBA8 draws with a prepared
Ascension pipeline, a retained tint buffer and a scissor rectangle. It replays
live slots in ascending index order through one Metal render encoder and
returns the uncommitted command buffer. Each replay clears its target before
drawing. Changes to the list after encoding do not change an encoded replay.
The tint buffer contents remain live and the caller must synchronize writes
with GPU completion. The runtime uses conventional Metal command buffers.

The pipeline contract is resource-free vertices, a three-vertex triangle and
one read-only fragment float4 tint. The target is a single-sample 2D RGBA8
render target. Tint offsets use the 32-byte Mac2 constant-buffer alignment.
Buffers and textures with untracked hazards are excluded from this entry point.

Build and run the independent static-library consumer from the repository root.

```sh
tools/physical/nga237-render-runtime/build.sh /tmp/wex-render-runtime
/tmp/wex-render-runtime/bin/wex_render_list 0x1000005fe /tmp/wex-render-runtime/shaders/Ascension.metallib
```

The physical fixture checks two separate replay targets and a reset target,
including ordered overlap, an empty range, a misaligned binding and a scissor
that does not fit the target. The native ICB API is outside this runtime.
