# v1.0.12 — Scheduler and memory integrity

## Scope and requirements

Binding baseline: PR #51 source `4c030384eca27280a9d578270c8a8cc67bee64c5`, CI #486. Preserve the existing visual and boot configuration. E7 remains separate. No EFI changes, sustained GPU workloads or stable release until the qualification gates are met.

- Require evidence of native ownership, generation, active/pending bank and retirement semantics before changing CSB admission or reset policy. Existing serialization is not evidence of a cross-CPU lock.
- Preserve first-error handling, ownership revalidation across native callbacks, and retained-object lifetime requirements. Do not infer ownership from context IDs alone or cache unretained native pointers.
- Treat missing, partial or busy diagnostic receipts as unknown, not proof of atomic state or valid hardware ownership.
- Validate memory ranges, partial copies, wrap, overflow, aliasing, GGTT/PPGTT and native lifetime contracts independently. Do not infer allocation ownership or leak elimination from diagnostics alone.
- Preserve native recovery behavior; no fabricated completion, unsupported reset/replay or discard of unexplained events.
- Require focused regression coverage for verified defects, applicable ASan/UBSan and TSan checks, exact-source GitHub DEBUG/RELEASE and independent GitLab QA. Host analysis does not establish physical GPU correctness.

## Exit gates

1. Establish evidence and remaining unknowns for native active/pending/retirement ownership.
2. Add reproducible regressions for identified defects; change only verified behavior.
3. Qualify memory and recovery contracts.
4. Pass exact-source automated gates and safe physical qualification after the unresolved scheduler incident is addressed. Preserve rollback; short observation does not certify sustained stability.

## CI211 incident evidence and native ownership gate — 2026-12-03

Baseline CI500 / source `8fd3d8f3e7b57f18ee8b33b041343e42db4e3646`. Historical source: [CI211 incident audit](E6-CODACY-CSB-AUDIT.md).

| Question | Evidence | Remaining requirement |
|---|---|---|
| Immediate rejection | Historical head 10, tail 11, HWSP and indexed MMIO agree; previous raw 0x0004000500040001, rejected raw 0x0004000000040000. Existing classification and extracted handler dispatch reject the second event. | Do not conflate classifier rejection with hardware root cause. |
| Active/pending banks | The wrapper checks the active bank and second item for ElementSwitch; its original native validators still run. | Obtain exact incident bank ownership and generation, both context identities and retirement state; non-null is not proof of lifetime. |
| Cross-CPU serialization | State guards stop serialized reentry and preserve the first error. | Prove the native lock/ownership contract over interrupt, submit and reset callers independently. |
| Memory and recovery | Existing bounded diagnostic reads and native reset/resume contract have host regressions. | Establish retained-object lifetime and native quiescence before changing reset or replay. |

The integration fixture now extracts the actual native handler selection and admission fragments, checks the historical pair at all twelve ring positions, and requires a sticky rejection without a second dispatch, poisoning of the rejected entry or additional tail reads. A changed default handler is intentionally rejected by the test. Compile checks remain active under NDEBUG. These are host tests, not native hardware execution. No new kernel policy, reset, completion or queue retirement; the original incident root cause is unresolved. CI must verify the new fixture.

## Memory integrity and measured performance — 2026-12-03

Baseline CI501 / source `40948fca8473d2677d8e8220fd998f62ffd6f162`. The CPS preparation path requests 4096 or 8192 bytes from the qualified native allocator, checks CPU/GGTT address alignment and aperture bounds, and publishes one owning reference only after initialization and cache publication. The existing context restore and constructor paths already read the native buffer extent at +0x20. The preparation path did not check the returned extent before its initial writes. Add a lower bound on the reported extent using that same field; a deficient allocation follows the existing single-release failure path and never publishes the slot. Do not change requested size, native allocation ownership, cache flushes, fences, GGTT/PPGTT mappings or reuse policy. This is a defensive correction of a host-reproduced contract gap, not evidence of a physical short allocation. Native donor replay and physical qualification remain required; a reported extent alone does not certify physical residency or lifetime.

Local isolated extracted preparation test: original rejected by the test (exit 134); corrected wrapper passed 8 size/feature combinations at O0, O2/NDEBUG, and ASan/UBSan. The runner extracts the actual source and also checks single release, untouched rejected backing, bounded initialization and publication. The binary-dependent fixture now models the allocator's reported size. Do not claim execution of that optional fixture without the exact donor.

GGTT optimization experiment: original header c571ccbdfa33e95f00b4460741cd7070612bad19 and overlap test 386b15a81a00fced173208db76ecc4db6b003c42 verified by Git blob hash. Alternative 64-bit unresolved-page mask matched the independent oracle, including 4,000 randomized histories, and passed ASan/UBSan. However three alternating local GCC O2/NDEBUG runs (10,000 lookups per pattern per run) gave these median milliseconds: existing vs mask, full 0.345/0.487, suffix 9.697/9.497, single-page 1.811/2.547, no-overlap 8.912/8.632, interior 23.058/27.033, prefix 7.784/8.538. A second hybrid mask experiment also failed to establish a consistent gain. Keep the existing implementation; no measured GPU/desktop speedup.

Next evidence: distinguish stolen-memory capacity, GGTT aperture and resident shared system memory. Compare matched short ordinary-use samples with the existing read-only gpu_memory_probe.py; collect idle, workload and return-to-idle separately, with identical OS, boot flags, graphics payload, display mode and exact kext identity. Do not sum duplicated IORegistry counters, reinterpret high-bit values as corrected counts, infer allocation ownership from raw IDs, or label cache retention as a leak. Only consider changes to allocator/reuse/eviction or cache policy after qualified native ownership, lifetime, retirement and coherence evidence. CSB12 root cause still open; no sustained stress.

## Compact GGTT diagnostic storage — 2026-12-03

Baseline CI502 / source `f86e9366c02943847621c2eefc4ccd23188bf274`. All 1024 fixed map receipts use only q[0..15]. Replace only their internal 128-word backing with an independently published 16-word record; retain capacity, original map count, ready flag release/acquire contract, writer, lookup and fatal-log inputs. Live schema 4 still emits one 64-bit ready value and sixteen 64-bit words per map, zeros for unpublished records; startup still publishes up to 256 ready map properties. Other groups remain unchanged. No new allocation, eviction, memory mapping, GPU submission or residency policy. Static record stride on x86_64 decreases from 1032 to 136 bytes (1024 records: 1,056,768 to 139,264 bytes; reduction 917,504 bytes / 896 KiB). This is an internal kernel diagnostic storage saving, not additional dedicated GPU VRAM or a measured desktop speedup.

Actual extracted storage and live/startup publication fixture failed against baseline at the compact-size requirement, then passed O0, O2/NDEBUG and ASan/UBSan, also under Python optimization. Checks all 1024 record positions, three ready states, exact live wire widths, startup publication limit, paired submit/wait semantics, failure propagation and release. Exact fragments verified against Git blob hashes; complete remote CI still required. Existing map count semantics retained rather than silently saturating the exported count; wrap and native lifetime remain separate audit topics.

CI503 correction: the macOS kernel SDK rejects a const byte pointer passed to IORegistryEntry::setProperty. The initial host fixture accepted const void *, masking the compile-time incompatibility. Model the SDK's mutable void * and unsigned integer overloads in the host fixture; use the original mutable record reference in startup publication, without casts or extra copies. The updated fixture reproduces the CI503 compiler diagnostic against the previous source and passes O0, O2/NDEBUG and ASan/UBSan after correction (also under Python -O). No change to storage size, ready publication or wire data. Full macOS compilation and remote qualification must be repeated.

## Compact CSB, wait and IRQ diagnostic storage

Baseline CI504 / source `0e4f7fcbcc67d4954233c09dcb7eb53f8c3f005b`. Audit the fixed receipt writers and readers: CSB uses through q[51] and publishes 64 words; wait uses two 32-word halves (register/PTE helpers bounded within each half); host IRQ uses 16 words and framebuffer IRQ two 16-word halves. Preserve the existing 1024 CSB, 128 wait, 96 host IRQ and 112 framebuffer IRQ slots. Compact backing from 128 words to 64, 64, 16 and 32 respectively, with the ready flag and its release/acquire operations unchanged. Leave submit and load storage and their special scattered serialization unchanged. The typed compact publisher retains live schema 4 and startup property widths, caps and pairing; the startup group publisher keeps mutable SDK-compatible byte pointers. No new GPU register access, native allocation, scheduling or recovery policy. Existing synchronization and count wrap limitations remain; compaction is not evidence of new native ownership guarantees.

Measured x86_64 static storage saving: CSB 512 KiB, wait 64 KiB, host IRQ 84 KiB, framebuffer IRQ 84 KiB, total 744 KiB (761,856 bytes); cumulative with GGTT 1640 KiB (1,679,360 bytes). These are internal receipt backing reductions, not changes to physical VRAM or residency. Host fixture now extracts the real framebuffer startup publisher and record declaration, retains strict SDK overloads, compares every compact slot with expected ready state and published word count, verifies startup caps and append failure cleanup. Local baseline fails the compact-size requirement; new extracted source passes O0, O2/NDEBUG, ASan/UBSan and Python -O, with Git blob hash agreement. Full kernel build, writer integration and independent remote CI remain required. Do not infer allocator leak or fragmentation resolution or desktop speedup.

## CPS reuse and native lifecycle — lot 12

Baseline CI505 / source `0d84f283ec538ba0591a2a10d0bf43e208f27561`. External design references: [Apple Metal resource heaps](https://developer.apple.com/library/archive/documentation/Miscellaneous/Conceptual/MetalProgrammingGuide/ResourceHeaps/ResourceHeaps.html), [Metal resource synchronization](https://developer.apple.com/documentation/metal/resource-synchronization), [Linux DRM GEM lifetime](https://www.kernel.org/doc/html/v6.6/gpu/drm-mm.html), [Intel i915 memory management](https://www.kernel.org/doc/html/latest/gpu/i915.html). These establish general principles (resource lifetime, retirement, mappings and synchronization), not the Apple donor's private ABI or permission to transplant Linux eviction policy.

The native CPS startup slot already avoids a second allocation and avoids rewriting a published batch. Keep this reuse path, native stop's ownership contract, context size, cacheline publication, and scheduler unchanged. Fix the rejected allocation path: validate the already-used native extent field before either address getter; reject null or misaligned CPU backing before consulting the GPU address. Use a single rejection cleanup, release once, and publish nothing on failure. This reduces unnecessary getter calls on invalid allocations only, not the number of allocations on the successful path.

The extracted real preparation function and exact fixture reproduce the old behavior (unexpected getter calls on a short allocation) and pass O0, O2/NDEBUG and ASan/UBSan with the correction, including Python -O. Test 4/8 KiB, short/valid extents, allocation failure, null/misaligned CPU pointer, invalid GPU addresses, unchanged rejected backing, one release on failure and successful retry. For each extent, exercise 32 repeated preparations with read-only backing; no new allocations, releases, getters or writes. Model the documented native stop by clearing its slot after releasing the fixture object, then require a new allocation. This is host coverage, not a real native stop execution or proof of absence of races. Make the independent context-cache fixture release-active so its existing read-only idempotence and bounds assertions survive NDEBUG; it passes O0, O2/NDEBUG and ASan/UBSan locally. Exact local fragments and test blobs verified. Full remote macOS build and independent QA pending.

Do not introduce a general buffer pool, infer that context IDs prove ownership, reuse live GPU backing before retirement, or use the CPS diagnostic counters as a general ownership oracle. No native fragmentation/leak fix or measured desktop speedup claimed. Next: read-only matched workload/idle captures and evidence for allocator lifetime, reuse and reclaim.

## Remaining sequence

v1.0.12 scheduler/memory; v1.0.13 display and color continuity; v1.0.14 Reverse Display Handoff (last functional package); v1.0.15 integrated qualification; final stable release. Shutdown color restoration requires native ownership, valid power state, selective restoration and measured timing. No stale scanout references, blanket register snapshots or writes after loss of access.

## Quality gates

Use licensed PVS host analysis on explicitly authorized owner-push refs, with exact reviewed baseline and credential restrictions. Confirm actual analyzer and review execution. OpenSSF Scorecard audits the repository default branch. GitLab validates the exact GitHub source revision.
