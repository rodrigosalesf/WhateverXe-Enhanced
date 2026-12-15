# Display native replay fixture boundary

**Status:** the correction passed all 13 selected native display replays in
[CI843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044)
and [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153),
commit `dc5825b6af74cbba98bd9956e4feedb929987208`. The two former failures passed;
the eleven retained CI844 test logs match CI840 byte for byte. These completed
results remain tied to this source and each run's compiled input. CPU replay
does not establish physical display operation.

The subsequent source `ce93817a1cebeaf2edb623c8df6b4c81efffa454` contains further
review corrections and has separate qualification in CI845/CI846. The CI843/CI844
results below are historical evidence for `dc5825b6…`; later production fixes
require their own source, artifacts and completed results.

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

## Completed CI843 and CI844 qualification

The runs completed on 2026-12-15, attempt 1, with source revision
`dc5825b6af74cbba98bd9956e4feedb929987208`. Both replay jobs first checked the
RELEASE receipt, source/header hashes, binary digest and pinned Graphics 0.4.6
inputs, then executed the unchanged required selection. Their environment was
macOS 26.7.3 (`25G342`), x86_64, Xcode 26.6 (`17F113`), Apple Clang 21.0.0 and
macOS SDK 26.5.

| Official run | Display job | Result | RELEASE input SHA-256 |
| --- | --- | --- | --- |
| [CI843, push](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044) | [152305310185](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044/job/152305310185) | 13 passed; no failures or required skips | `2b35967f530ce9011f0c639345f05a18abcd9c15b6279786008427fec70469da` |
| [CI844, PR](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153) | [152304366772](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/job/152304366772) | 13 passed; no failures or required skips | `40971e1acbcedf72d79bb4509dddc2db0d9bd685db2ded3cc63a7d14693e1f14` |

The independent builds have separate binary identities; evidence from one is
not relabeled as the other. Both `candidate.json` files identify the source above,
RELEASE configuration and `hardware_execution=false`.

| Selected mode | CI843 | CI844 |
| --- | --- | --- |
| `tgl_combo_aux_firmware_native` | PASS | PASS |
| `dp_channel_equalization_native` | PASS | PASS |
| `display13_shutdown_native` | PASS | PASS |
| `dp_training_interval_native` | PASS | PASS |
| `framebuffer_common_native` | PASS | PASS |
| `framebuffer_donor_runtime_native` | PASS | PASS |
| `framebuffer_training_registration_native` | PASS | PASS |
| `tgl_boot_depth_native` | PASS | PASS |
| `tgl_display_retention_native` | PASS | PASS |
| `tgl_edp_training_rate_native` | PASS | PASS |
| `tgl_panel_depth_route_native` | PASS | PASS |
| `tgl_panel_timing_native` | PASS | PASS |
| `tgl_retained_depth_native` | PASS | PASS |

The complete logs retain the negative controls. AUX refuses a hold for
`same-DDI`, `same-AUX`, `wrong-AUX`, `wrong-port` and `wrong-register`, while normal,
original, reordered, other-index and snapshot-upgrade cases retain the expected
get/enable/ACK/disable/put sequence. Equalization preserves successful one-lane,
external, wait-align and AUX-recovery cases; lane-3, missing-align,
missing-symbol, failed-AUX and mixed-budget failures retain the six-poll bound
and their expected error/AGDC behavior. The `skip_wait`, `drop_poll_increment`
and `swap_wait_callee` native mutations are all rejected. The diagnostic text
assertion and the original fixed-input gates remain active.

The original evidence ZIPs were downloaded, their SHA-256 values matched the
GitHub digests and every member passed the ZIP CRC check:

| Evidence artifact | SHA-256 |
| --- | --- |
| [CI843 display — 16849166552](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044/artifacts/16849166552) | `1c38c59a41f3edf84b6d6d9542217b4fb1c8f451f089060bac46e3c81b9d1bc0` |
| [CI844 display — 16849346206](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16849346206) | `3d186d28300b6a1889174a16035ddee5d8c10a25f8b02e5db29dcbfd7d06e96d` |

These artifacts retain `candidate.json`, the toolchain and input hashes,
`replays/results.json` and every selected mode's `test.log`. Each report also
records 367 modes not selected and `fully_executed=false`: 13/13 describes this
selection, not every optional repository replay. The separate
`display13_scanout_native` remains blocked by unavailable original inputs
`c004fc1a…`/`bd1a21f5…`, with admission hashes unchanged. Physical panel/link
qualification remains pending.

## Reproduce the complete modes on macOS when a relevant input changes

CI843 and CI844 are already complete. For a later source, fixture or dependency
change, use an x86_64 macOS process, the pinned SDK/Lilu dependencies and the exact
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
