# XeGfx video backend origin (experimental checkpoint)

This directory preserves the license-compatible XeGfx v0.1.5 video sources for
the cooperative backend research branch `research/whateverxe-xegfx-native-backend`.
The files are vendored byte-for-byte from the pinned upstream source; no WEX
integration or runtime binding is claimed by their presence here.

- Repository: `https://github.com/rodgod-rr/XeGfx-intel-drivers`
- Tag: `v0.1.5`
- Peeled commit: `ff43e26ab6442dd3bc33af823a4445c8b834def0`
- Upstream paths: `video/src/`, `video/vt/`, `video/third_party/`

## License boundary

- XeGfx's own video code is covered by the root BSD-2-Clause `LICENSE`
  (`WhateverXeBridge/License/XeGfx-BSD-2-Clause.txt`).
- The picture-management portions of `xeh264dec.c`, `xehevcdec.c`, `xeav1dec.c`
  and the VideoToolbox object glue in `vt/xevt.c`/`vt/xevtenc.c` include
  MIT-licensed material from `mickys/nvenc`; the upstream notice and license are
  preserved in `XeGfxVideo/third_party/SOURCE.nvenc` and
  `XeGfxVideo/third_party/LICENSE.nvenc`.
- `XeGfxVideo/third_party/webkit-spi/CMBaseObjectSPI.h` is WebKit's Apple
  BSD-2-Clause SPI header and retains its license text.
- The Vulkan headers under `WhateverXeBridge/XeGfxAdapter/Compatibility/Vulkan/`
  are the Khronos Vulkan-Headers `v1.4.328` subset (Apache-2.0/MIT), with the
  upstream license notice at `Compatibility/Vulkan/Licenses/Khronos-LICENSE.md`.

No PolyForm Noncommercial or LGPL-3.0 XeGfx component is included in this
directory. The XeGfx kernel stack, accelerator, display, plugin, translator and
libdrm/Mesa patches are deliberately absent.

## Vendored files and SHA-256

The same hashes are checked by `tests/wexbridge_assets.py`.

| Local file (under `WhateverXeBridge/XeGfxAdapter/`) | Upstream path | SHA-256 |
| --- | --- | --- |
| `Backend/XeGfxVideo/src/xeav1dec.c` | `video/src/xeav1dec.c` | `faac2b99fe9996817e37b0911fa9c336448e3c39822a2ec2507a22846023832d` |
| `Backend/XeGfxVideo/src/xeav1dec.h` | `video/src/xeav1dec.h` | `161687b1b1ebfb9978d2d23aa6f69d207fbfe5935e8af3d7fb777aae3addced4` |
| `Backend/XeGfxVideo/src/xeenc.c` | `video/src/xeenc.c` | `d0817578e566253b23ebc4b1ba5191868cf38c45e4f10b8e972369c176ec6640` |
| `Backend/XeGfxVideo/src/xeenc.h` | `video/src/xeenc.h` | `eed372491bfe6e8fad267a3dc1a4141d5f1944c9051777a90fe4ae1a9a4b75b8` |
| `Backend/XeGfxVideo/src/xeh264dec.c` | `video/src/xeh264dec.c` | `074ac0eba0ff5e968d9d8b2fcc2e3109c4b1faf36fc8eb64d6d3f14f3e9071d8` |
| `Backend/XeGfxVideo/src/xeh264dec.h` | `video/src/xeh264dec.h` | `516ca509a4a27eac9e9f295067c22fedebf5ff5a44a41f7f5e6481881a570329` |
| `Backend/XeGfxVideo/src/xehevcdec.c` | `video/src/xehevcdec.c` | `c8ffa66268a558886fedc090e841b81f34f18ba8ac300726e6f5ee7e91640fe5` |
| `Backend/XeGfxVideo/src/xehevcdec.h` | `video/src/xehevcdec.h` | `67df21f6cc9c12b210096c1ed317cbf60e843b52d20a4b6a950169f01f86356b` |
| `Backend/XeGfxVideo/src/xevk.c` | `video/src/xevk.c` | `a4a436c97de1a1d220f2cfdb36d2c1579d42cb3c480d92211d31bf9e30bdbb0c` |
| `Backend/XeGfxVideo/src/xevk.h` | `video/src/xevk.h` | `0c65aa3f39c5be1724332d468368cc756af2b79d238903869aa630fb0d6359f0` |
| `Backend/XeGfxVideo/src/xevp9dec.c` | `video/src/xevp9dec.c` | `ceb6212acfb50b070cea28740e2aac2d21ba5b5494d03583826158b5bbac1cc2` |
| `Backend/XeGfxVideo/src/xevp9dec.h` | `video/src/xevp9dec.h` | `369520a730f998280448599de20e6745ed0a69e0113a087876a4d7a9cdcde6a8` |
| `Backend/XeGfxVideo/vt/xevt.c` | `video/vt/xevt.c` | `c08527c4bc6891566300ffa37a214c10c63421e668ab6144e1e54b74779f07d3` |
| `Backend/XeGfxVideo/vt/xevtenc.c` | `video/vt/xevtenc.c` | `31d8eb9c3cc5d2c5ea0b431d059eb5d675c85a9f91ba7e2ec8617edd28847732` |
| `Backend/XeGfxVideo/third_party/LICENSE.nvenc` | `video/third_party/LICENSE.nvenc` | `8bc30783c2c29e486daccf38aa5717883fd42fc0596a090ed08a3dbd7f195ca2` |
| `Backend/XeGfxVideo/third_party/SOURCE.nvenc` | `video/third_party/SOURCE.nvenc` | `6af75ac6b80954e57e36f0205ef2b07623b921d423cbab33f4f0e24e29f7b191` |
| `Backend/XeGfxVideo/third_party/webkit-spi/CMBaseObjectSPI.h` | `video/third_party/webkit-spi/CMBaseObjectSPI.h` | `2e30b39dadff06145a1dfc29f735b9067eb99d08151a7fe8b9464803df784a62` |
| `Compatibility/Vulkan/include/vulkan/vulkan.h` | Khronos Vulkan-Headers `v1.4.328` | `20c7e1ac42fe62b3ed526612c52ddfc21e2265f5c69ca9a5e9dd182cc4c8625b` |
| `Compatibility/Vulkan/include/vulkan/vulkan_core.h` | Khronos Vulkan-Headers `v1.4.328` | `fb8ef9af80116f26eb4967c83666dff72df8b19e9d0f4191ed64d4627718fa07` |
| `Compatibility/Vulkan/include/vulkan/vk_platform.h` | Khronos Vulkan-Headers `v1.4.328` | `2fa47dd60cd94eb6fd8d7615953878f5664eb57fdff3b1b9b856c1d8f1496737` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codecs_common.h` | Khronos Vulkan-Headers `v1.4.328` | `7afc98e84d3bea72e40a65161463abbd4be2ff1e1853eca3f8c331afb7329a8b` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_av1std.h` | Khronos Vulkan-Headers `v1.4.328` | `23d31b4b03ed48140dbb1d8d69d983f468cded93ea0ff090ab5dd53fca50fb08` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_av1std_decode.h` | Khronos Vulkan-Headers `v1.4.328` | `2b912389d39d6627ee8af01e052e9557d213b27c0b79a0e25f5366cfe1942f1a` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_av1std_encode.h` | Khronos Vulkan-Headers `v1.4.328` | `93ad363de123988cd7b27acc7930f7f93497bc2e5d74f8420ee8ba18e8746e0a` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h264std.h` | Khronos Vulkan-Headers `v1.4.328` | `0b715c26af3eecc950ebedcf6831fd8b8a7d6c662780fd8b8a37d9082ac07fae` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h264std_decode.h` | Khronos Vulkan-Headers `v1.4.328` | `9667ecc76eaba22e311e5d2d48b38af47ca307865ae35477897790343ba3ad14` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h264std_encode.h` | Khronos Vulkan-Headers `v1.4.328` | `c68a1fa4ebadd1b50992a61fb93310a6686d5ea932b91b850d3ad9bc8dec488e` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h265std.h` | Khronos Vulkan-Headers `v1.4.328` | `42a2daf1b396f1071f1855262bcadedd544b90da67e2c90d24885720177adf83` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h265std_decode.h` | Khronos Vulkan-Headers `v1.4.328` | `38a7c0d6688280795efe00f9ce8506795afbbe558300c9f7eacd764daa42f7e2` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_h265std_encode.h` | Khronos Vulkan-Headers `v1.4.328` | `aa8c75beac0962abf752a5ec741a42b1a108ee28fb6b3abcdc995e57e20c6c14` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_vp9std.h` | Khronos Vulkan-Headers `v1.4.328` | `80df697fad03a9acddadb8ae4944bb25b5df4b1a427157ad7fbdeb77112a3c89` |
| `Compatibility/Vulkan/include/vk_video/vulkan_video_codec_vp9std_decode.h` | Khronos Vulkan-Headers `v1.4.328` | `318a21532405f31a7b977c340effbf5bff30790734153c29ed6ad9a8230efbaf` |
| `Compatibility/Vulkan/Licenses/Khronos-LICENSE.md` | Khronos Vulkan-Headers `v1.4.328` `LICENSE.md` | `ac24e5ea920e4318e4d02c4086ae51f53cfb03feed06c18df1019e7ada1ec7bc` |

The parser files used by the existing bridge remain separately pinned in
`WhateverXeBridge/Media/XEGFX_ORIGIN.md` and `tests/wexbridge_assets.py`.

## Compilation and execution boundary

During the 2026-12-22 audit, the vendored translation units were compiled in an
exploratory temporary build against the same Vulkan-Headers subset. That proved
source compatibility only; it did not produce a checked-in build script, a
packaged library, an integrated host adapter or any kernel communication. An
in-repo build attempt on the checkpoint date stopped at shell argument
expansion and left only an empty ignored `build/xegfx-video` artifact; it is not
evidence of a completed build.

The unmodified XeGfx video path opens Vulkan Video through ANV and libdrm, which
on this platform reaches `/dev/dri` nodes provided by `XeGfx.kext`. With
WhateverXe owning the GPU, `XeGfx.kext` is dormant and `/dev/dri` is absent.
The exploratory `xevp9dec_open` probe therefore failed cleanly (`open=-1`,
Vulkan error `-3`) and no XeGfx hardware decode/encode was executed through the
bridge. See `docs/bridge/CHECKPOINT.md` for the full state and resume plan.
