# Architectural Ascension — technical checkpoint, 2026-12-21

## Purpose and provenance

This checkpoint records the work performed for Operation Architectural
Ascension in this session. It is a resume document, not a hardware
qualification or a claim that the operating system as a whole was accelerated.
It preserves the R01-R13 evidence caution in
[MULTIVERSE-R01-R13-2026-12-21.pt-BR.md](MULTIVERSE-R01-R13-2026-12-21.pt-BR.md).

Native benchmark and build work was performed on the Acer Aspire A515-57,
Intel i5-12450H, Xe-LP PCI 8086:46A3, macOS 26.7.3. The effective baseline
observed was WhateverXe 0.9.0, Lilu 1.7.3 and AppleIntelTGLCompat 0.8.1.
No EFI or installed graphics baseline was changed.

## Achievements in this session

- Restored the repository build dependencies using the revisions used by CI:
  MacKernelSDK commit `05094e5e88cec7caedbfb35e8449ed0db94bf95b` and Lilu
  `1.7.2`; this resolved `Headers/kern_patcher.hpp`.
- Completed DEBUG and RELEASE repository builds with the official
  dependencies. Build manifests contain the repository-produced hashes.
- Added platform-neutral WEX architecture planning primitives in
  `tools/wex_architecture.py`: measured backend selection, aligned allocation
  reuse, pipeline-cache determinism/LRU, synchronization-stage dependencies
  and compatible scheduler grouping.
- Added CPU contracts in `tests/wex_architecture.py`, registered the test,
  and updated `tests/README.md` with the CPU-only boundary.
- Added a native Swift/Metal executable at `native/WEXAscension/`. It renders
  1024 homogeneous regions to a 256x256 RGBA8 texture using public direct
  draws, one instanced draw, and public indirect replay populated by a Metal
  compute kernel.
- The native executable compiled and ran. One captured run reported:
  - direct P50: 1.634 ms;
  - instanced batch P50: 0.417 ms;
  - GPU-generated-argument indirect replay P50: 2.943 ms;
  - equal FNV-1a-family hashes for direct, batch and replay readbacks;
  - zero differing bytes in 262144-byte direct/batch and direct/replay
    comparisons.
- Revalidated R13 locally without running it again in this checkpoint:
  the R13 archive validator reported 15,728,640 pixels and 245,760 regions,
  no mismatches in the exercised modes, and unsuccessful/absent Binary
  Archive creation/reload confirmation. Archive integrity checks reported
  the manifest files as OK.

These are not claims of native ICB, native Binary Archive support, Metal 3,
system-wide acceleration, or kernel scheduler replacement.

## Known limitations

- Planning primitives are not Metal and do not establish GPU execution.
- The native executable uses public Metal replay, not
  `MTLIndirectCommandBuffer`.
- The native timing run is a limited physical probe, not an interleaved,
  warmed, multi-session benchmark or stability qualification.
- Direct may be faster or slower depending on load; R13's direct final
  baseline cannot be generalized.
- Motion, XePlayer, NGA and the Ascension native executable are not integrated
  into one build or application package in this worktree.
- No real applications, WindowServer, Safari, Mission Control, external
  display, media sessions or prolonged stability runs were validated by this
  checkpoint.
- Binary Archives, native ICB render/compute, integral Argument Buffers Tier
  2, PSO ICB compatibility and Metal 3 remain blocked or unconfirmed.

## Files modified or added

- `tools/wex_architecture.py`
- `tests/wex_architecture.py`
- `tools/test.py`
- `tests/README.md`
- `native/WEXAscension/Package.swift`
- `native/WEXAscension/README.md`
- `native/WEXAscension/Sources/WEXAscension/main.swift`
- this document

Ignored local dependencies/build outputs must not be committed:

- `MacKernelSDK/`
- `Lilu.kext/`
- `build/dependencies/Lilu/`
- `build/`
- `native/WEXAscension/.build/`

## Official dependency setup

The repository CI configuration is authoritative for dependency setup:

- MacKernelSDK at
  `05094e5e88cec7caedbfb35e8449ed0db94bf95b` is documented in `.github/workflows/ci.yml`;
  the commit verified in this worktree was
  `05094e5e88cec7caedbfb35e8449ed0db94bf95b`.
- Lilu CI source is tag `1.7.2`.
- Prepare the Lilu development layout in the repository root:

```sh
mkdir -p Lilu.kext/Contents/Resources
ln -s ../../../build/dependencies/Lilu/Lilu/Headers \
  Lilu.kext/Contents/Resources/Headers
ln -s ../../../build/dependencies/Lilu/Lilu/Library \
  Lilu.kext/Contents/Resources/Library
```

The CI symlink target in `.github/workflows/ci.yml` is relative to GitHub's
layout; verify both targets resolve with `readlink -f`.

Official repositories:

- `acidanthera/MacKernelSDK`
- `acidanthera/Lilu`

## Build commands

Repository CPU contract and native benchmark:

```sh
python3 tests/wex_architecture.py
python3 tools/test.py --only wex_architecture
python3 tools/build.py --output build/DEBUG
python3 tools/build.py --release --output build/RELEASE
cd native/WEXAscension
swift build
.build/debug/WEXAscension
```

The native executable and repository build are separate boundaries. A
successful build does not establish EFI, kext installation or GPU hardware
qualification.

## Local operation source inventory

The following source trees/artifacts were found in local Codex/operation
checkouts. They are external to this repository and must not be copied as
proprietary packages or EFI payloads.

- Native Experience: local `gpe` checkout on branch
  `experiment/wex-native-experience`, commit
  `52690b8f3aca7f49fdbb008ffc42c05e72a7872f`.
- Breakthrough: branch `experiment/wex-motion-breakthrough`, commit
  `fba99e0ab63d8b513c030c0863d4e5efd21a7498`.
- XePlayer: local `XePlayer-Renaissance` checkout on branch
  `codex/nga23-7-motion-runtime`, commit
  `42b23c7498816a94b743c4b2147b1885a9397632` (motion runtime).
- NGA: local `WhateverXe-NGA240` checkout on branch
  `codex/nga24-operation-ascension`, commit
  `5f80f84e015248cff9a9ae6b91983fecc8df2e95`.
- Native Experience delivery content and Breakthrough integration packages
  exist in local operation directories, but are mixed source/artifact
  deliveries. Source-like Motion, XePlayer and NGA locations include
  `tools/motion/`, `tools/player/`, and `tools/physical/`.

No R1-R13 test or benchmark should be repeated as a prerequisite for resume.
No files in `~/Downloads` were identified as clearly source packages for
Native Experience, Breakthrough, NGA or XePlayer; that directory mostly
contained R1-R13 archives and scripts.

## Blockers for an integrated build

1. No one source checkout currently combines WhateverXe/Compat, Motion,
   XePlayer, NGA240 and Architectural Ascension.
2. Motion/XePlayer/NGA sources are spread across branches and worktrees.
3. Delivery directories mix partial source, frameworks, binaries and
   kexts; provenance and reproducibility need selection before copying.
4. Integration is blocked by missing or unspecified source provenance:
   select authoritative commits and patches, then create a new integration
   worktree/branch rather than copying delivery artifacts ad hoc.
5. Applications, real media, external capture and prolonged stability remain
   unvalidated.
6. EFI and installed kext baseline changes are deliberately excluded.

## Resume procedure for another agent

1. Checkout this branch in a fresh worktree.
2. Read this document and `MULTIVERSE-R01-R13-2026-12-21.pt-BR.md`.
3. Restore MacKernelSDK/Lilu exactly as above and verify CI symlinks.
4. Run only focused CPU/native build contracts needed for a change; do not
   rerun R1-R13 merely to resume.
5. Select one authoritative Motion source branch/worktree and one XePlayer
   branch/worktree; inventory source commits and license/provenance.
6. Create an integration plan in source control before copying or patching.
7. Integrate one surface at a time: native benchmark core, pipeline/resource
   reuse, Motion, XePlayer, then applications/media.
8. Preserve direct fallback and opt-in behavior. Do not claim native ICB or
   Binary Archives until creation, serialization, reload and execution are
   proven.
9. Record only reproducible evidence and build hashes. No proprietary Apple
   binaries or private machine data belong in the repository.

## Next steps

- Add real Motion/XePlayer sources to a dedicated integration worktree
  using selected, reproducible commits.
- Replace ad-hoc benchmark timing with interleaved, warmed, repeated
  samples and persisted P50/P95/P99 data.
- Add independent pixel checks for all backends.
- Integrate pipeline/resource/synchronization components only after source
  ownership is clear.
- Validate real applications/media outside the laboratory only in opt-in
  builds with rollback.
- Continue native ICB/Binary Archive/Metal API investigations as blocked
  research, with explicit evidence boundaries.
