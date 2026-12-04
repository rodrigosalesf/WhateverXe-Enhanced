# Experimental — i915-inspired graphics optimization

**Status: PAUSED — research backlog only.** Owner decision, 2026-12-04.

This separate track must not interrupt, replace, or expand the current v1.0.15 integrated qualification roadmap (PR #56, lot 6). Resume only when the owner explicitly requests to test or investigate the experimental track. No automatic activation, kernel patches, new boot arguments, physical tests, merge, release or GitLab source-pin changes. The production roadmap and current bootable EFI remain the priority.

## Objective

Investigate ways to narrow the graphics performance gap between macOS and Linux/Windows on the reference Acer Aspire A515-57 (Alder Lake-P, Xe-LP 8086:46A3). Preserve stability, image quality and native limits. No performance parity promise.

## Deferred research sequence

| Stage | Investigation |
| --- | --- |
| I1 | Comparative audit of i915 and WhateverXe, existing implementation and hardware applicability |
| I2 | RPS adaptive response, wait boost and frequency bounds |
| I3 | RC6 transitions and ForceWake ownership |
| I4 | GGTT/PPGTT, GEM concepts and memory pressure |
| I5 | Request retirement, fences, allocation ownership and safe reclamation/reuse |
| I6 | Scheduler, queue latency, priorities and preemption |
| I7 | Frame pacing, presentation timing and FPS consistency |
| I8 | Display watermarks, DBUF, and feasibility of FBC/PSR |
| I9 | Hang detection, reset and recovery |
| I10 | Matched Linux/macOS benchmarks, Windows reference where comparable |

All ten stages are pending, not accepted implementations. No FBC/PSR support or compatibility claim. Do not treat i915's Linux-specific DRM/GEM, memory manager, DMA or lock contracts as Apple's private ABI. Require exact donor/OS and physical device qualification, valid ownership and quiescence before changing mappings or reclaiming GPU-accessible memory. Do not fabricate completion or force frequencies. Prefer independent implementation from documented hardware behavior; inspect upstream licensing and attribution before reuse.

## Starting references (pinned reference, not latest-version claim)

- [Linux v6.12 i915](https://github.com/torvalds/linux/tree/v6.12/drivers/gpu/drm/i915)
- [RPS](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_rps.c)
- [RC6](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_rc6.c)
- [GEM shrinker](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gem/i915_gem_shrinker.c)
- [i915 documentation](https://docs.kernel.org/gpu/i915.html)

## Activation and integration

Owner phrase: "quero testar o experimental" (or explicit equivalent). At activation, refresh the main qualification head; do not install the old experimental branch baseline. Begin with I1 read-only comparison and propose isolated, measurable experiments using current stable reference and rollback. Require exact-source tests and matched physical evidence before considering promotion into the official roadmap. Keep E7/Metal 3 separate. This document is a plan, not a patch or validation result.

Recorded reference: PR #56, commit 3a3d9c90fb0dbf45607225b31478ffed5f64a342; CI577 and Engineering Quality402 passed, GitLab QA 3155852195 passed. The experimental branch is a documentation snapshot, not a new candidate build.
