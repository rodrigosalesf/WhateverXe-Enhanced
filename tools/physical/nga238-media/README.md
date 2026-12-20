# WexVideoEffects

WexVideoEffects supplies a shared Core Image compositor for AVFoundation. It
selects one renderer and reuses its CIContext across frame requests. Preview
and export use the same implementation. The filter preserves the source
extent and applies color-managed Core Image exposure and saturation.

This version supports a single SDR video track. The AVFoundation export
preset chooses the output encoding, including the output bit depth.

Run the Intel release or build using build.sh and a new output directory.
The wex_video_effect tool accepts saturation, exposure, input and a new
MP4 destination. Use --metal followed by the registry ID for exact device
selection. Use --cpu for the software reference. WexVideoPreview.app
opens a file picker from Finder or accepts a local video path on its command line.
The --smoke option checks composed AVPlayer frames by readback.
