# v1.0.09 — Metal 2 and video qualification

The previous VideoToolbox support query alone does not establish that actual frames are decoded using hardware. This user-space diagnostic feeds original compressed samples from a single local H.264/HEVC track to a VideoToolbox session. Required mode rejects software fallback; automatic mode enables hardware and reports the observed decoder choice. Check actual callback outputs, nonzero equal submission/output counts, no callback error or dropped frame, unchanged format and decoder property after the first and final samples. Unknown or changing hardware property cannot pass. This is not a GPU-engine identification test or pixel-content correctness test. No new codecs or runtime kernel changes, no capability override, no claim of better video throughput or battery life.

The bounded fixture accepts one regular local file up to 512 MiB, a single video track, up to 4096x2160, at most 600 submitted frames and a 90-second user-space watchdog. It reads compressed samples without unnecessary copies, uses synchronous decode and checks drain results. No network input, transcoding or persistent output. A timeout cannot recover a kernel hang. Filenames and asset metadata are not exported. Use a known-good short, unprotected clip with stable format and no edit-list preroll; a rejected clip is not necessarily a driver defect.

Build on macOS:
```sh
xcrun swiftc -swift-version 5 tools/video_decode_probe.swift -o /tmp/video_decode_probe
/tmp/video_decode_probe --file /path/to/local-clip.mp4 --mode required --frames 180
/tmp/video_decode_probe --file /path/to/local-clip.mp4 --mode automatic --frames 180
```
Use matching local 1080p and 4K60 H.264/HEVC clips on the same boot and build. Collect existing scheduler and GT telemetry outside the timed decode, compare with prior build at identical resolution and workload. Record real playback dropped-frame metrics separately; elapsed decode throughput is not FPS at presentation, and hardware decode alone does not quantify power. Keep VP8/VP9/AV1 as unsupported/unqualified until proven by a separate test. Do not change EFI. Existing Metal compute/render verification remains unchanged.

GitHub CI #447 completed the build and host-only diagnostic checks. The earlier statement of a local Swift run was not independently verified and is withdrawn. GitLab #102 failed during test selection: xelp_video_irq and adlp_video_route are registered as native binary replays requiring an exact accelerator donor, not portable CPU jobs. Keep those native replays visible as missing-input checks when the donor is absent; require the new xelp_video_irq_host CPU fixture (production header dispatch, quarantine, retry, retirement), adlp_resources, accelerator_resources and frame_pacing_probe on the Linux runner instead. The portable tests do not replace native donor replay or physical decoding. The corrected candidate requires fresh CI validation.

Apple references:
- https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requirehardwareacceleratedvideodecoder
- https://developer.apple.com/documentation/videotoolbox/kvtdecompressionpropertykey_usinghardwareacceleratedvideodecoder
- https://developer.apple.com/documentation/avfoundation/avassetreadertrackoutput/init(track:outputsettings:)
- https://developer.apple.com/documentation/videotoolbox/vtdecompressionsessiondecodeframe(_:samplebuffer:flags:infoflagsout:outputhandler:)

## Static analysis correction
Codacy reported a Flawfinder CWE-120/CWE-20 warning at the portable fixture's scalar register accessor declaration. The fixture performs no POSIX byte-buffer read. Keep the production callable interface using a noncopyable fixture and a scalar RegisterReader adapter to the bounded loadRegister method. Unknown registers abort; mask indexing remains checked; production driver and all test cases are unchanged. See the documented lexical-analysis limitation: https://sourceforge.net/p/flawfinder/bugs/25/ . No rule suppression; Codacy and CI revalidation required.
