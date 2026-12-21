# WEXAscension Metal benchmark

This executable is a native Swift/Metal benchmark for the public rendering
paths investigated in R12/R13. It renders 1024 homogeneous regions to a
256×256 shared texture using direct draws, one instanced draw, and public
indirect replay populated by a Metal compute kernel.

It is not an implementation of `MTLIndirectCommandBuffer`, a native ICB
component, or a kernel scheduler. It does not claim WEX Motion or XePlayer
integration: neither application/component exists in this repository checkout.
The benchmark may be used as an integration target, but an absent upstream
component must be installed or vendored separately before integration claims
can be made.

Build and run:

```sh
cd native/WEXAscension
swift build
.build/debug/WEXAscension
```

The executable reports P50/P95/P99 wall time and independent RGBA8 readback
hashes and byte differences. A matching hash establishes render-path pixel
equivalence for this homogeneous tile case only.
