# Display native replay fixture boundary

**Status:** the correction passed all 13 selected native display replays in
[CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153),
commit `dc5825b6af74cbba98bd9956e4feedb929987208`. The two former failures passed;
the eleven retained test logs match CI840 byte for byte. Later production fixes
require their own exact-SHA qualification. CPU replay does not establish
physical display operation.

## Cause and retained contract

[CI840](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49465127570)
reported `-11` for `tgl_combo_aux_firmware_native` and
`dp_channel_equalization_native`, before either printed its first case result.
The other eleven selected display modes passed. Both failing modes construct
`FirmwareReplay`, which invokes the compiled production framebuffer installer
before firmware capture or donor port/training execution.

The fixture supplied the object, binary, Boolean and numeric `setProperty`
overloads, but omitted `IORegistryEntry::setProperty(const char *, const char *)`.
The Enhanced installer uses that overload to publish
`WEXEnhancedFramebufferGate`. Its call therefore reached an empty fixture vtable
slot. The [pinned SDK header](https://github.com/acidanthera/MacKernelSDK/blob/05094e5e88cec7caedbfb35e8449ed0db94bf95b/Headers/IOKit/IORegistryEntry.h)
declares this overload.

The CI840 product independently confirms the compiler-selected ABI:
`__ZTV10WhateverXe` starts at `0x1a8e08`; its string-property relocation is at
`0x1a9088`. Subtracting the 16-byte vtable prefix gives byte slot `0x270`, also
used by the registration call at product offset `0x2c53d`.

The correction derives the slot from the SDK pointer-to-member representation,
as the existing fixture does for other methods, and records the published text.
The shared initializer now requires `WEXEnhancedFramebufferGate=common-failed`:
this focused model deliberately omits common native-start prerequisites while
exercising AUX and training hook installation. It must retain that refusal in
the report. This diagnostic assertion applies to the Enhanced product contract;
historical upstream products without the Enhanced diagnostic require their own
matching fixture.

This fixture repair left the driver, donor admission hashes, AUX lifetime cases,
training responses, poll limits, native guard mutations and existing assertions
unchanged. Later review corrections are described in [REVIEW-CORRECTIONS](REVIEW-CORRECTIONS.md).

## Fixed inputs and comparison

| Input | Identity |
| --- | --- |
| CI840 source | `46a3dd929e02a2b98e6b84e18318400933377cf7` |
| CI840 RELEASE WhateverXe SHA-256 | `b6091240d5b39e083ccd6647d064ef21a1c70db136db798aac779c87a8602fa5` |
| Tahoe framebuffer SHA-256 | `115a4616e862228a8c82df6e52ba41ac02b9750f116352ff3575aadcc950888e` |
| Graphics input revision | `b00t0x/WhateverXe-Graphics@85767abfcebaa200b4fee22a1a198d08c9bdb1b0` |
| MacKernelSDK revision | `acidanthera/MacKernelSDK@05094e5e88cec7caedbfb35e8449ed0db94bf95b` |
| Lilu revision | `acidanthera/Lilu@e4748cc081bf060302c7d3c44a643ce1d11b7e1d` |

A focused Linux diagnostic loaded the exact CI840 product and donor, executing
the production installer's entry-refusal and route-refusal paths with modeled
symbol lookup, routing and registry leaves. The same binary inputs produced:

| Registry boundary | Entry refusal | Route refusal |
| --- | --- | --- |
| Original missing string slot | `-11` | `-11` |
| Recording string callback | `false`, `entry-mismatch` | `false`, `route-failed` |
| Callback discards the text | Diagnostic assertion fails | Diagnostic assertion fails |
| Callback substitutes `hooks-installed` | Diagnostic assertion fails | Diagnostic assertion fails |

These controls isolate the fixture API failure and verify diagnostic retention.
They do not run the complete firmware, AUX or equalization replay. Diagnostic
scripts and per-run evidence remain outside the repository. CI844 subsequently
ran the complete corrected macOS modes: ten AUX cases, ten equalization cases
and three native guard mutations passed. The replay product SHA-256
`40971e1acbcedf72d79bb4509dddc2db0d9bd685db2ded3cc63a7d14693e1f14`
matches the RELEASE manifest and native-job receipt. The source, toolchain and
13 logs are retained in the run
[display artifact](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16849346206).

## Reproduce the complete modes on macOS

Use an x86_64 macOS process, the pinned SDK/Lilu dependencies and the exact
framebuffer above. CI840 used macOS 26.7.3, Xcode 26.6 and Apple Clang 21.
From the repository root, build the RELEASE product from the same source and
headers as the fixtures, then run both required modes:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install --only-binary=:all: --no-deps -r requirements-diagnostics.txt
.venv/bin/python tools/build.py --release --output build/RELEASE
.venv/bin/python tools/test.py \
  --donor /absolute/path/to/AppleIntelTGLGraphicsFramebuffer \
  --wex-release "$PWD/build/RELEASE/WhateverXe.kext/Contents/MacOS/WhateverXe" \
  --only tgl_combo_aux_firmware_native --require tgl_combo_aux_firmware_native \
  --only dp_channel_equalization_native --require dp_channel_equalization_native \
  --output build/tests/display-replay-fixture-check
```

Use a new output directory for each run. Preserve its `results.json` and both
`test.log` files, and verify the RELEASE manifest against the selected source.
The integration CI additionally reruns the eleven previously passing display
modes. Kernel/IOKit services and physical MMIO responses remain modeled in these
CPU replays; link and panel behavior require separate hardware evidence.
