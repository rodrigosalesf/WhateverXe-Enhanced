# Functional graphics interop
Separate workflow; does not repeat baseline observatory.
- Offscreen triangle rendering and exact red/green channel readback in BGRA/RGBA.
- IOSurface-backed render target and direct CPU readback after GPU completion; actual row stride.
- CoreVideo BGRA and NV12 plane texture cache mapping. Mapping is not decoding or GPU processing.
- Two queues with shared event and bounded completion; sequential, not concurrency or performance measurement.
- WKWebView on local HTTP loopback; same EME configuration checks as Safari study. No licenses, keys, protected assets or browser security changes. WKWebView result is not a Safari playback result.
Unsupported features and mismatched bytes are explicit observations, not implicitly passes. The VM does not expose the physical Intel display engine or power states; the logo, color LUT, physical HDMI and hardware acceleration on Xe-LP need separate tests. No production kext changes. Public APIs only.
References: https://developer.apple.com/documentation/metal/mtltexture ; https://developer.apple.com/documentation/corevideo/cvmetaltexturecache ; https://developer.apple.com/documentation/metal/mtlsharedevent ; https://developer.apple.com/documentation/webkit/wkwebview .
