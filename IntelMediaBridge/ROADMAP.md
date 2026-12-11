# Roadmap

## Phase III / 0.3.0 delivered and SDK/software qualified

Continue from verified Phase II `e979495e7f0e` on the isolated
`codex/intel-media-bridge-darwin-kpi` branch. Preserve its DriverKit project,
host/client, Core/HAL/Surface, transactional transport, native reference backend
and validation tools.

- Implement DarwinMediaKPI CPU allocations, quota rollback/lifetime, checked
  arithmetic, execution-domain/memory-kind contracts and explicit owner absence;
  integrate it into production HAL transport and Surface validation.
- Port selected Gen12 iHD sizing: eleven VP9 scratch requirements and AV1
  segment-ID/temporal-MV requirements; export actual prepared transaction plans.
- Validate VP9 compressed probability syntax for P0/P2; apply updates to known
  key contexts before tiles, with independent libvpx comparison and no fabricated
  inter entropy feedback.
- Extend AV1 reduced-still into a bounded video frontend with key/inter metadata,
  IDs/order hints, references, inherited parameters/grain, tiles, sequence and
  resolution transitions, CDF dependency planning and transaction lifecycle.
- Add ABI-1 preparation/KPI/resource/context interfaces and the signed client's
  AV1 preparation/KPI query, retaining the dext's product role.
- Complete AMD VCN/Intel comparison, selective Linux/FreeBSD/Darwin mapping,
  MOS/Gmm inventory and public MediaExtension/signing investigation.

Implementation `b75946e88f9a4656c7ec600090b886a40cc44e03` passed
[CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097):
11/11 portable suites with ASan/UBSan; 12/12 native/software suites per macOS
configuration; DEBUG/RELEASE x86_64 dext, host and client builds/packages;
27 verified Xcode analyzer invocations; 10 portable and 13 standalone Darwin
production units analyzed with zero findings. The provenance audit passed with
21 pins, six imported destinations and seven hashed notices. The separate local
11/11 sanitizer run also passed. No physical milestone is complete. Version
0.3.0 remains unsigned SDK_ONLY.

## Continuing qualification gate

The SDK/software gate is complete for the implementation SHA above. Run the
complete dedicated workflow for each subsequent published Phase III SHA.
Retain DEBUG/RELEASE x86_64 CMake and Xcode products, all configured native/software
suites, analyzer finding gates, license audit, logs, manifests and SHA-256.
Record actual analyzer invocations and unit counts for each run.
A failed or timed-out gate remains failed. Separate runner allocation/admission
checks from activated dext, native decoding and Acer physical results. The
initial Phase III analyzer failure and corrected successful run remain recorded
in [QUALITY.md](Documentation/QUALITY.md).

## Custom iHD owner gate — still blocked

The selected architecture is the reusable CPU portion of A: dext + DarwinMediaKPI
+ an eventual authorized owner backend. A WhateverXe cooperative component (B)
requires a demonstrated owner contract before implementation. The eight missing
obligations are context, resource import, GPU VM, bounded codec submission,
completion fence, coherency, bounded wait and reset/power integration.

Resolve that concrete service with owner validation and lifecycle guarantees.
`TGLVDEnc::convert` is a delegation precedent within an already-owned operation;
VDEnc/IRQ/surface compatibility hooks do not export the required VP9/AV1 ABI.
Do not substitute another PCI owner, privileged generic endpoints, raw commands,
protected-resource bypasses or successful dummy callbacks.

Independent portable work can continue while that gate remains blocked:
complete VP9 persistent context-bank handling with correct frame-parallel versus
entropy-feedback semantics; implement AV1 nonidentity global-motion parsing and
reviewed default-CDF initialization. Actual tile adaptation, pixel references
and reference resources require a real decoder. A size/CDF source plan alone
cannot advertise executable decode.

## First physical VP9 milestone

With authorized signing/activation and a connected owner executor, prioritize
one correct visible P0/NV12 8-bit key frame on 8086:46A3. Correlate submission,
operation-specific completion, target accelerator identity, engine evidence and
correct independently compared pixels. Then qualify inter/show-existing,
hidden/reference frames, flush/seek/EOS, format changes, bounded asynchronous
work, cancellation/reset and safe surface lifetime. Advance to P2/P010 only
with corresponding evidence.

NativeVideoToolbox remains a parallel diagnostic/control track. Verify whether
the target's existing stack exposes native VP9, then qualify its own output and
limitations separately. It cannot enable a missing native decoder or provide
evidence that iHD/DarwinMediaKPI executed. Do not recast it as the new accelerator.

## AV1 execution gate

Retain the newly implemented temporal syntax and parameter reuse. Complete the
explicitly unsupported syntax and CDF storage/adaptation before claiming a
complete video frontend. Pixel reconstruction and grain synthesis remain absent.
The pinned Gen12 Full-Feature/Free-Kernel initialization dependency must be
resolved for the selected execution implementation; a no-grain input alone does
not eliminate its kernel requirement. No proprietary kernel import is authorized
by this roadmap. Physical Main 8/10-bit validation follows a qualified owner path.

## Application integration and distribution

MediaExtension (C) becomes a consumer of a real executor. First demonstrate its
permitted transport inside the signed sandbox and negotiate the framework's
output pool with the owner. Only then implement decoder factory/session
registration and test actual opted-in applications. No fictitious codec entry,
recursive NativeVideoToolbox wrapper, new experimental player or automatic
browser compatibility claim is a milestone.

Use genuine Apple-issued identities, provisioning and entitlements for the
existing host/deactivation lifecycle. Follow the reproducible signing and removal
process without automatic installation or protection changes. Final distribution
qualification is distinct from unsigned SDK packaging.

## Performance and release gates

After a correct physical path exists, qualify sustained 1080p, 4K30 and 4K60;
measure CPU use, energy, latency/drops, buffer reuse, any actual zero-copy path
and sessions of at least ten minutes. Validate recovery and the Acer's existing
H.264/HEVC, graphics, display, sleep/wake and power behavior. Retain exact source,
artifacts and observation provenance. None of these targets is currently claimed.

## Historical Phase II completion — 2026-12-11

Phase II preserved infrastructure, completed uncompressed VP9 preparation and
syntax state, ported iHD probability decisions/WebM quantization tables, added
full-frame quota-controlled transport and conditional NativeVideoToolbox P0
NV12 export, and prepared AV1 Main reduced-still/film-grain syntax.

Implementation `c0dbc2c33b1691694d008208da68bfc5a503d57c` passed
[CI48719104317](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48719104317):
seven portable and eight native/software suites per configuration, 21 gated
Xcode analyzer invocations, ten standalone Darwin production units, license
audit and DEBUG/RELEASE SDK_ONLY packages. The later verified Phase II head
`e979495e7f0e` passed
[CI48720067578](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48720067578).
Those historical results do not qualify the changed Phase III source or any
physical milestone. [QUALITY.md](Documentation/QUALITY.md) preserves the full
history, failures and corrected diagnostics.
