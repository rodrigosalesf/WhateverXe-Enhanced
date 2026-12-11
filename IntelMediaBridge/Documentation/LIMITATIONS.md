# Technical limitations

## The GPU-owner bridge remains blocked

The WTLIntelGfx/IrisXe review confirms that their executing paths depend on their
own i915/GEM/GT owner, not an AppleIntel cooperative ABI. The eight owner services
below remain unavailable. No new broker, raw submission API or copied i915 stack
has been added. The source-based dependency is documented in
[COOPERATIVE-BACKEND.md](COOPERATIVE-BACKEND.md).

The 0.3.1 changes correct signed-product preparation/versioning and consume
WhateverXe's existing PCI identity report in the separate native diagnostic
path. That property exchange does not create a media context, import a GPU
resource or execute iHD. Signature preparation likewise does not create the
missing owner interface.

The preserved DarwinMediaKPI executes real CPU allocation, quota/lifetime handling,
checked linear-memory validation and selected Intel scratch sizing in production
HAL/Surface paths. It has no connected iHD GPU-owner endpoint. The current
capability mask is zero and hardware-required requests fail explicitly.

The missing contract comprises owner-created media contexts, validated resource
allocation/import, GPU address-space binding, bounded codec-specific submission,
completion fences, CPU/GPU coherency, bounded wait/cancellation/retirement and
reset/power integration. Calculated sizes, a probability buffer, an IOSurface ID
or an existing native interrupt hook do not provide these services. The new
AMD/FreeBSD investigation did not demonstrate an authorized equivalent for the
Intel owner. See [COOPERATIVE-BACKEND.md](COOPERATIVE-BACKEND.md) and
[AMD-INTEL-COMPARISON.md](AMD-INTEL-COMPARISON.md).

The KPI runs in application or DriverKit user space. Its domain enum does not
supply a kernel implementation. DriverKit dispatch queues and CPU atomic quota
accounting are not IOKit kernel locks, GPU fences or DMA coherency. Each
Service/Core instance requires its serial owner. Budgets cover transported
frame bytes, not all process/decoder/GPU allocations. An idle transaction retains
its reservation until cancel, close or teardown; no GPU timeout or cancellation
implementation is implied.

Only a linear NV12/P010 metadata adapter is implemented. GmmLib remains a
reference: Intel tiling/CCS, auxiliary surfaces, PAT/cache policy, physical/DMA
addresses, residency and GPU VM are unavailable. VP9's eleven scratch sizes and
AV1's two temporal sizes are selected requirements, not complete executing-codec
allocation plans. No calculated resource is silently presented as GPU memory.

## VP9 preparation and probabilities

VP9 now prepares complete uncompressed and compressed headers for P0/8-bit and
P2/10-bit 4:2:0. The Boolean reader produces update records in the existing iHD
layout. A prepared key frame can expose its correctly initialized and updated
CPU context **before tile decoding**. Inter/show-existing context export remains
unavailable; it cannot reuse a previous transaction's key bytes.

A persistent inter context bank is not implemented. Frame-parallel streams can
in principle carry header updates forward, while nonparallel refreshed contexts
require actual decoder entropy adaptation. The frontend records that dependency
and does not manufacture feedback. Existing iHD reset/save/restore plans remain
metadata; their execution on GPU buffers is absent.

Tile arithmetic decoding, reconstruction, filtering of decoded pixels and actual
reference surfaces remain backend work. Syntax references and `commitSyntax`
contain metadata only. Even accepted uncompressed/compressed headers can contain
corrupt opaque tile entropy. See [VP9-COMPRESSED-HEADERS.md](VP9-COMPRESSED-HEADERS.md).

## AV1 video subset and execution dependencies

`Av1Frontend` extends the preserved reduced-still path with Main 8/10-bit video
preparation: temporal reference metadata, IDs, order hints, persistent parameter
and film-grain reuse, tile envelopes, reconfiguration and transaction lifecycle.
This is a bounded video frontend, not a complete AV1 decoder.

Nonidentity global motion, redundant headers, tile lists/large-scale-tile mode,
Annex B, multilayer streams and multiple coded frames per packet reject. Initial
or changed sequence state requires a shown key frame in the same packet;
sequence-only configuration is not implemented. The standalone Core dimension
limit is 8192; the target HAL/client/resource scope is at most 3840×2160.

The CDF plan records the default/reference dependency, selected slot/serial and
adaptation policy. `entropyStateAvailable` remains false: no default CDF bytes,
adapted CDF bank or tile feedback is supplied. Temporal reference slots do not
contain decoded pixels, segment maps, reconstructed motion fields or GPU handles.
Film-grain parameter reuse does not synthesize grain.

The pinned iHD Gen12 Full-Feature path also requires the combined film-grain
kernel during feature initialization before checking a picture's apply-grain
flag. Its Free-Kernel branch supplies no usable kernel base for that path.
Consequently, simply disabling grain in an input does not establish a fully open
AV1 executor. No closed kernel, shader, firmware or Apple binary is imported.
The exact source chain and remaining open CDF opportunity are documented in
[AV1-VIDEO.md](AV1-VIDEO.md).

## Preserved NativeVideoToolbox backend

NativeVideoToolbox consumes public OS decoding APIs with hardware required and
target accelerator binding. It adds no VP9 capability to a native decoder that
lacks it, and does not consume the new iHD probability or scratch plans. Its
results cannot be used to qualify DarwinMediaKPI/iHD execution.

The native subset remains visible VP9 P0/8-bit, key frame first, fixed
configuration, NV12 output and one synchronous operation. Hidden frames,
configuration changes and native P2/P010 execution remain unsupported. There is
no application-enforced hard deadline or asynchronous recovery scheduler for the
synchronous OS call. Native internal allocations and independent CVPixelBuffer
retains are outside the output-lease accounting. Retention and CPU layout
validation do not establish generic GPU import or zero-copy.

## Native integration, signing and qualification

No MediaExtension decoder is registered. Public factory, output-buffer and
application opt-in contracts are documented, but the ability to reach the needed
executor inside a signed MediaExtension sandbox has not been demonstrated.
Safari, Chrome, Firefox, QuickTime and FFmpeg receive no new compatibility claim
from parser support or decoder enumeration. See [NATIVE-INTEGRATION.md](NATIVE-INTEGRATION.md).

CI-built version 0.3.1 remains unsigned **SDK_ONLY**. Required Apple-issued Team/App IDs,
certificates, profiles and entitlements are not available here. The existing
bundles now have a local preflight/signing tool that requires those real
credentials; no signed, activated or notarized product is claimed. Entitlement
source files and successful compilation cannot grant them. The host retains
normal SystemExtensions activation/deactivation; no automatic installation or
protection changes occur. The reproducible authorized process is in
[SIGNING-DISTRIBUTION.md](SIGNING-DISTRIBUTION.md).

Implementation `b75946e88f9a4656c7ec600090b886a40cc44e03` passed
[Phase III CI 48724390097](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48724390097):
11/11 portable suites with ASan/UBSan, 12/12 native/software suites in each
macOS configuration, DEBUG/RELEASE x86_64 builds and packaging, and all retained
analyzer gates. The actual native allocation/admission tests establish the
runner's tested behavior; they do not establish GPU decode or activated dext
transport. Exact analyzer counts, artifact verification and toolchain versions
are recorded in [QUALITY.md](QUALITY.md). The separate local 11/11 sanitizer
run disabled leak detection because of the executor limitation; no sustained
memory or leak-freedom result is claimed.

No target runtime or physical result is available for version 0.3.1. The reported
macOS build `25G342`, installed graphics-owner revision, engine progress,
WindowServer/display, H.264/HEVC, sleep/wake, energy and thermals have not been
observed. No correct first frame, sustained 1080p, 4K30/4K60, ten-minute stability
or reduced CPU/power claim is qualified. Existing WhateverXe/Compat/EFI paths
remain outside this isolated component change.
