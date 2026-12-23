// Host contract test for WhateverXeBridge/Core/WexBridgeOwnerService.hpp: the owner-side
// cooperative service contract, its fixed-size records, and the loopback backend that proves
// the whole path end to end (open -> allocate -> upload -> submit -> dispatch -> fence ->
// download -> close) without touching hardware.
//
// Contract basis: docs/bridge/ARCHITECTURE.md. The owner service is the layer the kernel
// IOUserClient transport will carry: it never dereferences a user address, never maps MMIO
// and never dispatches to an engine. Every response must report hardwareDispatch = 0 and
// the loopback backend name, because no backend is qualified for hardware execution.
//
// Tested path: production header, exercised directly. Kernel locking, the IOUserClient
// marshalling and real GPU completion are out of scope here; they are documented boundaries.

#include "../WhateverXeBridge/Core/WexBridgeOwnerService.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace WexBridge;

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { \
    std::fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); ++failures; } } while (0)

// ---- loopback backend: bounded host storage, no hardware --------------------------------------

static uint64_t liveBytes = 0;
static uint64_t peakBytes = 0;
static uint64_t executeCalls = 0;

static void *testAllocate(void *, uint64_t bytes) {
    // calloc: owner storage starts defined, so a readback never exposes stale host bytes.
    void *p = std::calloc(1, bytes);
    if (p) {
        liveBytes += bytes;
        if (liveBytes > peakBytes) peakBytes = liveBytes;
    }
    return p;
}

static void testRelease(void *, void *pointer, uint64_t bytes) {
    if (!pointer) return;
    liveBytes -= bytes;
    std::free(pointer);
}

static const OwnerBackend kLoopback = {
    "loopback", 0u, ownerLoopbackExecute, testAllocate, testRelease
};

// Counting wrapper so the test can prove the backend actually ran.
static Status countingExecute(void *context, const OwnerBackendJob &job) {
    executeCalls++;
    return ownerLoopbackExecute(context, job);
}

static const OwnerBackend kCountingLoopback = {
    "loopback", 0u, countingExecute, testAllocate, testRelease
};

static DeviceInfo adlpDevice() {
    DeviceInfo d {};
    d.vendorId = 0x8086;
    d.deviceId = 0x46A3;
    d.revision = 0x0C;
    d.subsystemVendor = 0x1025;
    d.subsystemId = 0x1616;
    d.family = FamilyAlderLakeP;
    d.display = DisplayXeLPD;
    d.gt = GtAdlpMobile;
    d.bar0Bytes = 16u * 1024 * 1024;
    return d;
}

// ---- request helpers --------------------------------------------------------------------------

// The production envelope builder: every test request goes through it, so the tests exercise
// the same helper the kernel transport and the host tool use.
static OwnerRequest request(uint32_t op, uint32_t client = 0) {
    return ownerMakeRequest(op, client);
}

// Every response must be marked non-hardware. A single response claiming hardware dispatch
// is a regression of the central safety property of this stage.
static void checkNotHardware(const OwnerResponse &res, const char *what) {
    if (res.hardwareDispatch != 0u) {
        std::fprintf(stderr, "FAIL %s: hardwareDispatch=%u on %s\n",
                     __FILE__, res.hardwareDispatch, what);
        ++failures;
    }
    if (res.magic != AbiMagic) {
        std::fprintf(stderr, "FAIL %s: bad response magic on %s\n", __FILE__, what);
        ++failures;
    }
    if (std::strncmp(res.backend, "loopback", sizeof(res.backend)) != 0) {
        std::fprintf(stderr, "FAIL %s: backend '%s' on %s\n", __FILE__, res.backend, what);
        ++failures;
    }
}

// ---- tests ------------------------------------------------------------------------------------

static void testLayoutAndOpNames() {
    CHECK_EQ(sizeof(OwnerRequest), 4008u);
    CHECK_EQ(sizeof(OwnerResponse), 4096u);
    CHECK_EQ(static_cast<uint32_t>(OwnerQuery), 1u);
    CHECK(std::strcmp(ownerOpName(OwnerSubmit), "submit") == 0);
    CHECK(std::strcmp(ownerOpName(OwnerPump), "pump") == 0);
    CHECK(std::strcmp(ownerOpName(9999), "unknown") == 0);
    // The payload bound is one fixed-size record, not an open-ended transfer. Both records
    // must also fit the 4096-byte in-band structure copy the kernel transport relies on,
    // so a client never has to hand the service caller-owned pages.
    CHECK_EQ(OwnerMaxPayload, 3912u);
    CHECK(sizeof(OwnerRequest) <= 4096u);
    CHECK(sizeof(OwnerResponse) <= 4096u);
    CHECK(OwnerMaxBlockBytes <= (8ull * 1024 * 1024));
}

static void testDisabledServiceRefusesWork() {
    OwnerService s {};
    // Compiled in but not enabled: init reports Inactive and only Query may answer.
    CHECK_EQ(ownerInit(s, adlpDevice(), false, &kLoopback, nullptr, 100), Status::Inactive);

    OwnerResponse res {};
    OwnerRequest q = request(OwnerQuery);
    CHECK_EQ(ownerHandle(s, q, res, 100), Status::Ok);
    checkNotHardware(res, "query-disabled");
    CHECK_EQ(res.state, static_cast<uint32_t>(StateDisabled));
    CHECK_EQ(res.u32[2], 0u); // not enabled

    OwnerRequest open = request(OwnerOpen);
    open.args.open.features = FeatureBase;
    open.args.open.engines = EngineAll;
    CHECK_EQ(ownerHandle(s, open, res, 100), Status::Inactive);
    checkNotHardware(res, "open-disabled");

    ownerShutdown(s);
}

static void testAbiRefusals() {
    OwnerService s {};
    CHECK_EQ(ownerInit(s, adlpDevice(), true, &kLoopback, nullptr, 100), Status::Ok);

    OwnerResponse res {};
    OwnerRequest req = request(OwnerQuery);
    OwnerRequest bad = req;
    bad.magic = 0xDEADBEEFu;
    CHECK_EQ(ownerHandle(s, bad, res, 100), Status::AbiMismatch);

    bad = req;
    bad.structBytes = static_cast<uint32_t>(sizeof(OwnerRequest)) - 4u;
    CHECK_EQ(ownerHandle(s, bad, res, 100), Status::AbiMismatch);

    bad = req;
    bad.major = static_cast<uint16_t>(AbiMajor + 1u);
    CHECK_EQ(ownerHandle(s, bad, res, 100), Status::AbiMismatch);

    bad = req;
    bad.flags = 1u;
    CHECK_EQ(ownerHandle(s, bad, res, 100), Status::InvalidArgument);

    bad = req;
    bad.reserved = 1u;
    CHECK_EQ(ownerHandle(s, bad, res, 100), Status::InvalidArgument);

    bad = req;
    bad.op = 4242u;
    CHECK_EQ(ownerHandle(s, bad, res, 100), Status::NotSupported);
    checkNotHardware(res, "unknown-op");

    ownerShutdown(s);
}

// The full proof: submit -> dispatch -> fence -> readback through the loopback backend.
static void testEndToEndLoopback() {
    OwnerService s {};
    CHECK_EQ(ownerInit(s, adlpDevice(), true, &kCountingLoopback, nullptr, 1000), Status::Ok);

    OwnerResponse res {};

    // 1. Query advertises the contract before any client exists.
    OwnerRequest q = request(OwnerQuery);
    CHECK_EQ(ownerHandle(s, q, res, 1000), Status::Ok);
    checkNotHardware(res, "query");
    CHECK_EQ(res.state, static_cast<uint32_t>(StateActive));
    CHECK_EQ(res.family, static_cast<uint32_t>(FamilyAlderLakeP));
    CHECK_EQ(res.display, static_cast<uint32_t>(DisplayXeLPD));
    CHECK_EQ(res.gt, static_cast<uint32_t>(GtAdlpMobile));
    CHECK_EQ(res.engines, EngineAll);
    CHECK_EQ(res.u32[2], 1u);                  // enabled
    CHECK_EQ(res.u64[3], static_cast<uint64_t>(MaxJobBytes));
    CHECK_EQ(res.u64[4], static_cast<uint64_t>(AddressWindowBase));
    CHECK_EQ(res.u64[5], static_cast<uint64_t>(AddressWindowSize));
    // Hardware submission must never be advertised, even though a backend is bound.
    CHECK((res.value & FeatureHardwareSubmission) == 0u);

    // 2. Open a client session.
    OwnerRequest open = request(OwnerOpen);
    open.args.open.features = FeatureBase | FeatureHardwareSubmission; // must be dropped
    open.args.open.engines = EngineAll;
    open.args.open.quotaBytes = 0; // default quota
    CHECK_EQ(ownerHandle(s, open, res, 1000), Status::Ok);
    checkNotHardware(res, "open");
    const uint32_t client = res.handle;
    CHECK(client != 0u);
    CHECK_EQ(res.value, static_cast<uint64_t>(FeatureBase));
    CHECK_EQ(res.engines, EngineAll);
    CHECK_EQ(res.u64[0], static_cast<uint64_t>(DefaultClientQuota));

    // 3. Context + source/destination buffers + fence.
    OwnerRequest create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Context);
    create.args.create.engines = EngineBCS;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    checkNotHardware(res, "create-context");
    const uint32_t context = res.handle;
    CHECK(context != 0u);
    CHECK_EQ(res.value, 0u); // contexts are not storage-backed

    constexpr uint64_t kBufferBytes = 4096;
    create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    create.args.create.sizeBytes = kBufferBytes;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    checkNotHardware(res, "create-src");
    const uint32_t src = res.handle;
    const uint64_t srcAddress = res.value;
    CHECK(src != 0u);
    CHECK(srcAddress >= AddressWindowBase);
    CHECK(srcAddress < AddressWindowBase + AddressWindowSize);

    create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    create.args.create.sizeBytes = kBufferBytes;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    checkNotHardware(res, "create-dst");
    const uint32_t dst = res.handle;
    const uint64_t dstAddress = res.value;
    CHECK(dst != 0u);
    CHECK(dstAddress != srcAddress); // owner hands out distinct, non-overlapping ranges

    create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Fence);
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    checkNotHardware(res, "create-fence");
    const uint32_t fence = res.handle;
    CHECK(fence != 0u);

    // 4. Upload a recognisable pattern into the source buffer.
    OwnerRequest upload = request(OwnerUpload, client);
    upload.args.io.resource = src;
    upload.args.io.offset = 0;
    upload.args.io.bytes = 64;
    upload.payloadBytes = 64;
    for (uint32_t i = 0; i < 64; ++i) upload.payload[i] = static_cast<uint8_t>(i ^ 0x5A);
    CHECK_EQ(ownerHandle(s, upload, res, 1000), Status::Ok);
    checkNotHardware(res, "upload");
    CHECK_EQ(res.value, 64u);

    // 5. Fence is empty before the job runs.
    OwnerRequest wait = request(OwnerWaitFence, client);
    wait.args.fence.resource = fence;
    wait.args.fence.value = 1;
    CHECK_EQ(ownerHandle(s, wait, res, 1000), Status::Pending);
    checkNotHardware(res, "wait-before");
    CHECK_EQ(res.value, 0u);

    // 6. Submit the bounded copy job.
    OwnerRequest submit = request(OwnerSubmit, client);
    submit.args.submit.context = context;
    submit.args.submit.engine = EngineBCS;
    submit.args.submit.srcResource = src;
    submit.args.submit.dstResource = dst;
    submit.args.submit.fence = fence;
    submit.args.submit.srcBytes = 64;
    submit.args.submit.dstBytes = 64;
    submit.args.submit.fenceValue = 1;
    CHECK_EQ(ownerHandle(s, submit, res, 1000), Status::Ok);
    checkNotHardware(res, "submit");
    const uint32_t job = res.handle;
    CHECK(job != 0u);

    // A second submission with a non-increasing fence value is refused.
    submit.args.submit.fenceValue = 1;
    CHECK_EQ(ownerHandle(s, submit, res, 1000), Status::InvalidArgument);
    checkNotHardware(res, "submit-replay");

    // 7. Pump the engine: the loopback backend executes the validated transfer.
    const uint64_t before = executeCalls;
    OwnerRequest pump = request(OwnerPump, client);
    pump.args.pump.engine = EngineBCS;
    CHECK_EQ(ownerHandle(s, pump, res, 1000), Status::Ok);
    checkNotHardware(res, "pump");
    CHECK_EQ(res.u64[0], 1u);                 // one job dispatched and completed
    CHECK_EQ(res.u64[2], static_cast<uint64_t>(64)); // bytes the backend processed
    CHECK_EQ(res.handle, job);
    CHECK_EQ(executeCalls, before + 1);

    // Pumping an idle engine is a no-op, not an error.
    CHECK_EQ(ownerHandle(s, pump, res, 1000), Status::Ok);
    CHECK_EQ(res.u64[0], 0u);
    CHECK_EQ(executeCalls, before + 1);

    // 8. The fence is satisfied after completion.
    CHECK_EQ(ownerHandle(s, wait, res, 1000), Status::Ok);
    checkNotHardware(res, "wait-after");
    CHECK_EQ(res.value, 1u);

    // 9. Read back the destination: the bytes must match the uploaded pattern.
    OwnerRequest download = request(OwnerDownload, client);
    download.args.io.resource = dst;
    download.args.io.offset = 0;
    download.args.io.bytes = 64;
    CHECK_EQ(ownerHandle(s, download, res, 1000), Status::Ok);
    checkNotHardware(res, "download");
    CHECK_EQ(res.payloadBytes, 64u);
    bool matched = true;
    for (uint32_t i = 0; i < 64; ++i)
        if (res.payload[i] != static_cast<uint8_t>(i ^ 0x5A)) matched = false;
    CHECK(matched);

    // Bytes outside the transfer window were not touched by the backend.
    download.args.io.offset = 64;
    download.args.io.bytes = 64;
    CHECK_EQ(ownerHandle(s, download, res, 1000), Status::Ok);
    bool untouched = true;
    for (uint32_t i = 0; i < 64; ++i) if (res.payload[i] != 0) untouched = false;
    CHECK(untouched);

    // 9b. The payload boundary itself: one full in-band record of bytes, round-tripped.
    // This pins OwnerMaxPayload to a transfer the transport can actually carry end to end.
    upload = request(OwnerUpload, client);
    upload.args.io.resource = src;
    upload.args.io.offset = 0;
    upload.args.io.bytes = OwnerMaxPayload;
    upload.payloadBytes = OwnerMaxPayload;
    for (uint32_t i = 0; i < OwnerMaxPayload; ++i)
        upload.payload[i] = static_cast<uint8_t>((i * 7u) ^ 0xA5u);
    CHECK_EQ(ownerHandle(s, upload, res, 1000), Status::Ok);
    checkNotHardware(res, "upload-max");
    CHECK_EQ(res.value, static_cast<uint64_t>(OwnerMaxPayload));

    download = request(OwnerDownload, client);
    download.args.io.resource = src;
    download.args.io.offset = 0;
    download.args.io.bytes = OwnerMaxPayload;
    CHECK_EQ(ownerHandle(s, download, res, 1000), Status::Ok);
    checkNotHardware(res, "download-max");
    CHECK_EQ(res.payloadBytes, OwnerMaxPayload);
    bool maxMatched = true;
    for (uint32_t i = 0; i < OwnerMaxPayload; ++i)
        if (res.payload[i] != static_cast<uint8_t>((i * 7u) ^ 0xA5u)) maxMatched = false;
    CHECK(maxMatched);

    // 10. Statistics reflect the proof.
    OwnerRequest stats = request(OwnerStats, client);
    CHECK_EQ(ownerHandle(s, stats, res, 1000), Status::Ok);
    checkNotHardware(res, "stats");
    CHECK_EQ(res.u64[0], 1u);   // clientsOpened
    CHECK(res.u64[1] >= 4u);    // resourcesCreated
    CHECK_EQ(res.u64[3], 1u);   // jobsSubmitted
    CHECK_EQ(res.u64[4], 1u);   // jobsDispatched
    CHECK_EQ(res.u64[5], 1u);   // jobsCompleted
    CHECK_EQ(res.u64[6], 0u);   // jobsFailed

    // 11. Release one buffer, then confirm its address range is reusable (first-fit).
    OwnerRequest release = request(OwnerReleaseResource, client);
    release.args.io.resource = src;
    CHECK_EQ(ownerHandle(s, release, res, 1000), Status::Ok);
    checkNotHardware(res, "release");
    const uint64_t liveAfterRelease = liveBytes;
    CHECK_EQ(liveAfterRelease, kBufferBytes); // only the destination buffer still holds storage

    create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    create.args.create.sizeBytes = kBufferBytes;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    checkNotHardware(res, "create-reused");
    CHECK_EQ(res.value, srcAddress); // the released range came back
    const uint32_t src2 = res.handle;

    // 12. Close the session: every resource and its storage are dropped.
    OwnerRequest close = request(OwnerClose, client);
    CHECK_EQ(ownerHandle(s, close, res, 1000), Status::Ok);
    checkNotHardware(res, "close");
    CHECK_EQ(liveBytes, 0u);

    // Handles are stale after close.
    download = request(OwnerDownload, client);
    download.args.io.resource = dst;
    download.args.io.bytes = 64;
    CHECK_EQ(ownerHandle(s, download, res, 1000), Status::StaleHandle);
    download.args.io.resource = src2;
    download.args.io.resource = src2;
    download.client = 0;
    CHECK(ownerHandle(s, download, res, 1000) != Status::Ok);

    ownerShutdown(s);
    CHECK_EQ(liveBytes, 0u);
}

// The owner never trusts the caller: ownership, bounds and quota are enforced before the
// backend is reachable.
static void testOwnershipAndBounds() {
    OwnerService s {};
    CHECK_EQ(ownerInit(s, adlpDevice(), true, &kLoopback, nullptr, 2000), Status::Ok);

    OwnerResponse res {};
    OwnerRequest open = request(OwnerOpen);
    open.args.open.features = FeatureBase;
    open.args.open.engines = EngineAll;
    CHECK_EQ(ownerHandle(s, open, res, 2000), Status::Ok);
    const uint32_t alice = res.handle;
    CHECK_EQ(ownerHandle(s, open, res, 2000), Status::Ok);
    const uint32_t bob = res.handle;
    CHECK(alice != 0u && bob != 0u && alice != bob);

    OwnerRequest create = request(OwnerCreateResource, alice);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    create.args.create.sizeBytes = 4096;
    CHECK_EQ(ownerHandle(s, create, res, 2000), Status::Ok);
    const uint32_t aliceBuffer = res.handle;

    // Bob cannot read or write Alice's buffer.
    OwnerRequest upload = request(OwnerUpload, bob);
    upload.args.io.resource = aliceBuffer;
    upload.args.io.bytes = 8;
    upload.payloadBytes = 8;
    CHECK_EQ(ownerHandle(s, upload, res, 2000), Status::OwnershipViolation);
    checkNotHardware(res, "upload-foreign");

    OwnerRequest download = request(OwnerDownload, bob);
    download.args.io.resource = aliceBuffer;
    download.args.io.bytes = 8;
    CHECK_EQ(ownerHandle(s, download, res, 2000), Status::OwnershipViolation);

    // Out-of-range transfers are refused before any copy happens.
    upload = request(OwnerUpload, alice);
    upload.args.io.resource = aliceBuffer;
    upload.args.io.offset = 4090;
    upload.args.io.bytes = 16;
    upload.payloadBytes = 16;
    CHECK_EQ(ownerHandle(s, upload, res, 2000), Status::OutOfBounds);

    upload.args.io.offset = 0;
    upload.args.io.bytes = 4097;
    upload.payloadBytes = static_cast<uint32_t>(OwnerMaxPayload) + 1u;
    CHECK_EQ(ownerHandle(s, upload, res, 2000), Status::InvalidArgument);

    // A context cannot be used as transfer storage.
    create = request(OwnerCreateResource, alice);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Context);
    create.args.create.engines = EngineBCS;
    CHECK_EQ(ownerHandle(s, create, res, 2000), Status::Ok);
    const uint32_t context = res.handle;
    upload = request(OwnerUpload, alice);
    upload.args.io.resource = context;
    upload.args.io.bytes = 8;
    upload.payloadBytes = 8;
    CHECK_EQ(ownerHandle(s, upload, res, 2000), Status::InvalidArgument);

    // Submitting without a destination requires zero destination fields.
    OwnerRequest submit = request(OwnerSubmit, alice);
    submit.args.submit.context = context;
    submit.args.submit.engine = EngineBCS;
    submit.args.submit.srcResource = aliceBuffer;
    submit.args.submit.dstResource = 0;
    submit.args.submit.srcBytes = 8;
    submit.args.submit.dstBytes = 8; // inconsistent with dstResource = 0
    CHECK_EQ(ownerHandle(s, submit, res, 2000), Status::InvalidArgument);

    // An oversized single job is refused against the core limit.
    submit.args.submit.dstBytes = 0;
    submit.args.submit.srcBytes = static_cast<uint32_t>(MaxJobBytes) + 1u;
    CHECK_EQ(ownerHandle(s, submit, res, 2000), Status::OutOfBounds);

    // A fence-only job (no destination) completes without backend work.
    create = request(OwnerCreateResource, alice);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Fence);
    CHECK_EQ(ownerHandle(s, create, res, 2000), Status::Ok);
    const uint32_t fence = res.handle;

    submit = request(OwnerSubmit, alice);
    submit.args.submit.context = context;
    submit.args.submit.engine = EngineBCS;
    submit.args.submit.srcResource = aliceBuffer;
    submit.args.submit.srcBytes = 8;
    submit.args.submit.fence = fence;
    submit.args.submit.fenceValue = 7;
    CHECK_EQ(ownerHandle(s, submit, res, 2000), Status::Ok);

    OwnerRequest pump = request(OwnerPump, alice);
    pump.args.pump.engine = EngineBCS;
    CHECK_EQ(ownerHandle(s, pump, res, 2000), Status::Ok);
    CHECK_EQ(res.u64[0], 1u);
    CHECK_EQ(res.u64[2], 0u); // no destination: nothing was copied

    OwnerRequest wait = request(OwnerWaitFence, alice);
    wait.args.fence.resource = fence;
    wait.args.fence.value = 7;
    CHECK_EQ(ownerHandle(s, wait, res, 2000), Status::Ok);
    CHECK_EQ(res.value, 7u);

    // Waiting for a value that will never arrive stays Pending, never Ok.
    wait.args.fence.value = 8;
    CHECK_EQ(ownerHandle(s, wait, res, 2000), Status::Pending);

    // Unknown engine bits never reach the backend: the core refuses them by capability.
    submit = request(OwnerSubmit, alice);
    submit.args.submit.context = context;
    submit.args.submit.engine = 0x80u;
    submit.args.submit.srcResource = aliceBuffer;
    submit.args.submit.srcBytes = 8;
    CHECK_EQ(ownerHandle(s, submit, res, 2000), Status::UnsupportedEngine);

    ownerShutdown(s);
    CHECK_EQ(liveBytes, 0u);
}

// Storage is bounded: the service refuses blocks larger than its own cap and quota.

// ---- imported surfaces ------------------------------------------------------------------------

// Producer surfaces the backend is allowed to import. The test owns the memory, so the import
// path is exercised with the same "storage someone else allocated" shape the real IOSurface
// path has - and release must drop the import instead of freeing it.
struct FakeSurface {
    uint64_t id;
    void *pointer;
    uint64_t bytes;
    uint64_t rowBytes;
    uint64_t width;
    uint64_t height;
};

static FakeSurface fakeSurfaces[4];
static int fakeSurfaceCount = 0;
static int importsLive = 0;
static uint64_t importsAttempted = 0;

static uint32_t addFakeSurface(uint64_t id, uint64_t bytes, uint64_t rowBytes, uint64_t width,
                               uint64_t height) {
    FakeSurface &surface = fakeSurfaces[fakeSurfaceCount++];
    surface.id = id;
    surface.pointer = std::calloc(1, bytes);
    surface.bytes = bytes;
    surface.rowBytes = rowBytes;
    surface.width = width;
    surface.height = height;
    return fakeSurfaceCount - 1;
}

static Status testImportSurface(void *, uint64_t surfaceID, OwnerSurfaceView *out) {
    importsAttempted++;
    if (!out) return Status::InvalidArgument;
    for (int i = 0; i < fakeSurfaceCount; ++i) {
        const FakeSurface &surface = fakeSurfaces[i];
        if (surface.id != surfaceID) continue;
        out->pointer = surface.pointer;
        out->sizeBytes = surface.bytes;
        out->rowBytes = surface.rowBytes;
        out->width = surface.width;
        out->height = surface.height;
        out->format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
        out->reserved = 0;
        importsLive++;
        return Status::Ok;
    }
    return Status::NotFound;
}

// Release that knows the difference: an imported pointer is dropped, an owner allocation is
// freed. Freeing an import twice would be a double free, which ASan would catch here.
static void testReleaseWithImports(void *context, void *pointer, uint64_t bytes) {
    for (int i = 0; i < fakeSurfaceCount; ++i) {
        if (fakeSurfaces[i].pointer != pointer) continue;
        importsLive--;
        return;
    }
    testRelease(context, pointer, bytes);
}

static const OwnerBackend kImportingLoopback = {
    "loopback", 0u, ownerLoopbackExecute, testAllocate, testReleaseWithImports, testImportSurface
};

static void testSurfaceImport() {
    // ABI 1.1 added the import flag and the surface id without growing either record: the
    // argument union is sized by OwnerSubmitArgs, so the in-band limit still holds.
    CHECK_EQ(sizeof(OwnerRequest), 4008u);
    CHECK_EQ(sizeof(OwnerResponse), 4096u);
    CHECK_EQ(AbiMinor, 1u);

    addFakeSurface(0x11u, 8192u, 256u, 64u, 32u);
    addFakeSurface(0x12u, 64u * 1024u * 1024u, 1024u, 256u, 256u); // over the default quota

    OwnerService s {};
    CHECK_EQ(ownerInit(s, adlpDevice(), true, &kImportingLoopback, nullptr, 1000), Status::Ok);
    OwnerResponse res {};

    OwnerRequest open = request(OwnerOpen);
    open.args.open.features = FeatureBase;
    open.args.open.engines = EngineBCS;
    CHECK_EQ(ownerHandle(s, open, res, 1000), Status::Ok);
    const uint32_t client = res.handle;
    CHECK(client != 0u);

    // 1. Import a producer surface: the owner reports the producer's size, not a size it chose.
    OwnerRequest create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Surface);
    create.args.create.format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
    create.args.create.flags = OwnerCreateFlagIOSurface;
    create.args.create.surfaceID = 0x11u;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    checkNotHardware(res, "import-surface");
    const uint32_t surface = res.handle;
    const uint64_t surfaceAddress = res.value;
    CHECK(surface != 0u);
    CHECK_EQ(res.u64[0], 8192u);
    CHECK(surfaceAddress >= AddressWindowBase);
    CHECK(surfaceAddress < AddressWindowBase + AddressWindowSize);
    CHECK_EQ(importsLive, 1);

    // 2. The imported surface is ordinary owner-addressable storage from here on.
    OwnerRequest upload = request(OwnerUpload, client);
    upload.args.io.resource = surface;
    upload.args.io.bytes = 64u;
    upload.payloadBytes = 64u;
    for (uint32_t i = 0; i < 64u; ++i) upload.payload[i] = static_cast<uint8_t>(i ^ 0xA7u);
    CHECK_EQ(ownerHandle(s, upload, res, 1000), Status::Ok);

    OwnerRequest download = request(OwnerDownload, client);
    download.args.io.resource = surface;
    download.args.io.bytes = 64u;
    CHECK_EQ(ownerHandle(s, download, res, 1000), Status::Ok);
    CHECK_EQ(res.payloadBytes, 64u);
    for (uint32_t i = 0; i < 64u; ++i) CHECK_EQ(res.payload[i], static_cast<uint8_t>(i ^ 0xA7u));

    // 3. A job can read from it and write a buffer, exactly like an owner-allocated resource.
    OwnerRequest contextRequest = request(OwnerCreateResource, client);
    contextRequest.args.create.kind = static_cast<uint32_t>(ResourceKind::Context);
    contextRequest.args.create.engines = EngineBCS;
    CHECK_EQ(ownerHandle(s, contextRequest, res, 1000), Status::Ok);
    const uint32_t context = res.handle;

    OwnerRequest buffer = request(OwnerCreateResource, client);
    buffer.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    buffer.args.create.sizeBytes = 4096u;
    CHECK_EQ(ownerHandle(s, buffer, res, 1000), Status::Ok);
    const uint32_t destination = res.handle;

    OwnerRequest submit = request(OwnerSubmit, client);
    submit.args.submit.context = context;
    submit.args.submit.engine = EngineBCS;
    submit.args.submit.srcResource = surface;
    submit.args.submit.dstResource = destination;
    submit.args.submit.srcBytes = 64u;
    submit.args.submit.dstBytes = 64u;
    CHECK_EQ(ownerHandle(s, submit, res, 1000), Status::Ok);
    OwnerRequest pump = request(OwnerPump, client);
    pump.args.pump.engine = EngineBCS;
    CHECK_EQ(ownerHandle(s, pump, res, 1000), Status::Ok);
    CHECK_EQ(res.u64[0], 1u);

    download = request(OwnerDownload, client);
    download.args.io.resource = destination;
    download.args.io.bytes = 64u;
    CHECK_EQ(ownerHandle(s, download, res, 1000), Status::Ok);
    for (uint32_t i = 0; i < 64u; ++i) CHECK_EQ(res.payload[i], static_cast<uint8_t>(i ^ 0xA7u));

    // 4. A second client cannot touch a surface it does not own.
    OwnerRequest other = request(OwnerOpen);
    other.args.open.features = FeatureBase;
    other.args.open.engines = EngineBCS;
    CHECK_EQ(ownerHandle(s, other, res, 1000), Status::Ok);
    const uint32_t otherClient = res.handle;
    OwnerRequest steal = request(OwnerUpload, otherClient);
    steal.args.io.resource = surface;
    steal.args.io.bytes = 8u;
    steal.payloadBytes = 8u;
    CHECK_EQ(ownerHandle(s, steal, res, 1000), Status::OwnershipViolation);

    // 5. Refusals: unknown id, zero id, unknown flag, unsupported kind.
    create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Surface);
    create.args.create.format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
    create.args.create.flags = OwnerCreateFlagIOSurface;
    create.args.create.surfaceID = 0x99u;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::NotFound);

    create.args.create.surfaceID = 0u;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::InvalidArgument);

    create.args.create.surfaceID = 0x11u;
    create.args.create.flags = 1u << 7;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::InvalidArgument);

    create.args.create.flags = OwnerCreateFlagIOSurface;
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::InvalidArgument);

    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Surface);
    create.args.create.surfaceID = 0u; // id is meaningless without the flag
    create.args.create.flags = 0u;
    create.args.create.sizeBytes = 8192u;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok); // plain owner-allocated surface
    const uint32_t allocatedSurface = res.handle;
    CHECK_EQ(res.u64[0], 8192u);
    OwnerRequest dropAllocated = request(OwnerReleaseResource, client);
    dropAllocated.args.io.resource = allocatedSurface;
    CHECK_EQ(ownerHandle(s, dropAllocated, res, 1000), Status::Ok);

    // 6. Releasing the imported surface drops the import exactly once.
    CHECK_EQ(importsLive, 1);
    OwnerRequest release = request(OwnerReleaseResource, client);
    release.args.io.resource = surface;
    CHECK_EQ(ownerHandle(s, release, res, 1000), Status::Ok);
    CHECK_EQ(importsLive, 0);
    release.args.io.resource = surface;   // stale handle: refused, no second release
    CHECK(ownerHandle(s, release, res, 1000) != Status::Ok);
    CHECK_EQ(importsLive, 0);

    // 7. Quota still applies to imported storage: a client with a 4 KiB quota cannot import an
    //    8 KiB producer surface, and the refused import is dropped instead of being leaked.
    OwnerRequest tight = request(OwnerOpen);
    tight.args.open.features = FeatureBase;
    tight.args.open.engines = EngineBCS;
    tight.args.open.quotaBytes = 4096u;
    CHECK_EQ(ownerHandle(s, tight, res, 1000), Status::Ok);
    const uint32_t tightClient = res.handle;
    create = request(OwnerCreateResource, tightClient);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Surface);
    create.args.create.format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
    create.args.create.flags = OwnerCreateFlagIOSurface;
    create.args.create.surfaceID = 0x11u;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::QuotaExceeded);
    CHECK_EQ(importsLive, 0);

    // 8. A backend without an import hook refuses rather than pretending.
    OwnerService plain {};
    CHECK_EQ(ownerInit(plain, adlpDevice(), true, &kCountingLoopback, nullptr, 1000), Status::Ok);
    OwnerRequest plainOpen = request(OwnerOpen);
    plainOpen.args.open.features = FeatureBase;
    plainOpen.args.open.engines = EngineBCS;
    CHECK_EQ(ownerHandle(plain, plainOpen, res, 1000), Status::Ok);
    OwnerRequest plainCreate = request(OwnerCreateResource, res.handle);
    plainCreate.args.create.kind = static_cast<uint32_t>(ResourceKind::Surface);
    plainCreate.args.create.format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
    plainCreate.args.create.flags = OwnerCreateFlagIOSurface;
    plainCreate.args.create.surfaceID = 0x11u;
    CHECK_EQ(ownerHandle(plain, plainCreate, res, 1000), Status::NotSupported);
    ownerShutdown(plain);

    // 9. Closing the session releases every import the client still held.
    create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Surface);
    create.args.create.format = static_cast<uint32_t>(SurfaceFormat::BGRA8);
    create.args.create.flags = OwnerCreateFlagIOSurface;
    create.args.create.surfaceID = 0x11u;
    CHECK_EQ(ownerHandle(s, create, res, 1000), Status::Ok);
    CHECK_EQ(importsLive, 1);
    CHECK_EQ(ownerHandle(s, request(OwnerClose, client), res, 1000), Status::Ok);
    CHECK_EQ(importsLive, 0);
    (void)otherClient;
    (void)surfaceAddress;

    ownerShutdown(s);
    for (int i = 0; i < fakeSurfaceCount; ++i) std::free(fakeSurfaces[i].pointer);
    fakeSurfaceCount = 0;
}

static void testStorageBounds() {
    OwnerService s {};
    CHECK_EQ(ownerInit(s, adlpDevice(), true, &kLoopback, nullptr, 3000), Status::Ok);

    OwnerResponse res {};
    OwnerRequest open = request(OwnerOpen);
    open.args.open.features = FeatureBase;
    open.args.open.engines = EngineAll;
    open.args.open.quotaBytes = 16 * 1024; // small quota on purpose
    CHECK_EQ(ownerHandle(s, open, res, 3000), Status::Ok);
    const uint32_t client = res.handle;

    OwnerRequest create = request(OwnerCreateResource, client);
    create.args.create.kind = static_cast<uint32_t>(ResourceKind::Buffer);
    create.args.create.sizeBytes = OwnerMaxBlockBytes + 1u;
    CHECK_EQ(ownerHandle(s, create, res, 3000), Status::OutOfBounds);

    create.args.create.sizeBytes = 8 * 1024;
    CHECK_EQ(ownerHandle(s, create, res, 3000), Status::Ok);
    CHECK_EQ(liveBytes, 8u * 1024);

    create.args.create.sizeBytes = 8 * 1024;
    CHECK_EQ(ownerHandle(s, create, res, 3000), Status::Ok);
    CHECK_EQ(liveBytes, 16u * 1024);

    // Quota reached: the next block is refused and no storage is leaked.
    create.args.create.sizeBytes = 4096;
    CHECK_EQ(ownerHandle(s, create, res, 3000), Status::QuotaExceeded);
    CHECK_EQ(liveBytes, 16u * 1024);

    ownerShutdown(s);
    CHECK_EQ(liveBytes, 0u);
    CHECK_EQ(peakBytes, 16u * 1024);
}

int main() {
    testLayoutAndOpNames();
    testDisabledServiceRefusesWork();
    testAbiRefusals();
    testEndToEndLoopback();
    testOwnershipAndBounds();
    testStorageBounds();
    testSurfaceImport();
    if (failures) {
        std::fprintf(stderr, "wexbridge_owner_service: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("wexbridge_owner_service: ok\n");
    return 0;
}
