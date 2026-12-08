# H.264 hardware encoding on Tahoe

The experimental correction addresses duplicate SurfacePitch in Graphics
0.4.6 for regular H.264 hardware encoding. It is based on
[moliyu's diagnosis and hardware verification](https://github.com/b00t0x/WhateverXe/issues/235#issuecomment-7506029912).
The original report includes a [VideoToolbox reproducer](https://github.com/b00t0x/WhateverXe/issues/235).
The author's results were obtained on Alder Lake-S UHD 770. The
WhateverXe-Enhanced port requires separate validation on its target hardware.

## Compatibility and activation

The correction is off by default. For an experimental validation boot, add
`-wex-h264-pitch-fix` after confirming the installed Graphics 0.4.6 Tahoe VA
driver matches the reference SHA-256 below. Remove that argument and reboot
to disable it. The correction only attempts to install on macOS Tahoe with
physical Intel device ID `46A3` or `4680`, an admitted accelerator and the
expected native command decoder. It does not enable hardware encoding on an
otherwise unsupported VideoToolbox configuration.

```sh
shasum -a 256 /Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver
```

The reference SHA-256 is
`3eb19591d8b00c84771f3055f33c4765c33916bf56ea203283de9e6fe2a1cffd`.
Input verification of the userspace VA driver is a prerequisite for the
validation boot. The kernel checks its own native consumer ABI at load time.
Use the original signed Graphics package with this experiment.

`TGLH264SurfacePitchReady=Yes` reports installation of the route. Hardware
encoder use must be confirmed independently by VideoToolbox. The
workaround applies the same mask to the native addition's base operand
after native bounds and resource checks. An already-cleared pitch base
takes the same native store result, including the decode and PAK bases
described in the issue.
