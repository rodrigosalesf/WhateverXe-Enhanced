# WexVideoEffects

WexVideoEffects supplies a shared Core Image compositor for AVFoundation. It
selects one renderer and reuses its CIContext across frame requests. Preview
and export use the same implementation. The filter preserves the source
extent and applies color-managed Core Image exposure and saturation.

This version supports a single SDR video track. The default export uses
AVFoundation's Highest Quality preset. Pass `--main10` before the effect
parameters for 10-bit HEVC export with half-float Core Image processing.
This mode requires a 10-bit HEVC input tagged BT.709 with video range and left
chroma siting. The exporter checks those properties on the completed output
before publishing it.

Run the Intel release or build using build.sh and a new output directory.
The wex_video_effect tool accepts saturation, exposure, input and a new
MP4 destination. Use --metal followed by the registry ID for exact device
selection. Use --cpu for the software reference. WexVideoPreview.app
opens a file picker from Finder or accepts a local video path on its command line.
The --smoke option checks composed AVPlayer frames by readback.

Run the physical precision check using Python 3, FFmpeg with libx265, ffprobe
and the GPU's Metal registry ID. It generates a ramp with adjacent 10-bit
luma codes, uses the legacy export as an 8-bit control and checks the decoded
output, color tags, cadence, audio and monochrome effect.

```sh
python3 qualify_main10.py ./build/bin/wex_video_effect 0xYOUR_GPU_ID ./new-evidence
```
