// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaHAL/NativeVp9Decoder.hpp>

#if defined(__APPLE__)
#include <IntelMediaCore/Vp9Decode.hpp>
#include <CoreMedia/CoreMedia.h>
#include <IOKit/IOKitLib.h>
#include <VideoToolbox/VideoToolbox.h>
#include <atomic>
#include <limits>
#include <new>
#include <utility>

namespace imb::hal {
namespace detail {
// Consumes one PCI ancestor's property snapshot. This is also exercised with
// real CF values in native_vp9_tests; registry ancestry remains an OS boundary.
bool nativeVp9PCIIdentity(CFDictionaryRef properties, NativeVp9Device &result) noexcept {
    result = {};
    if (!properties || CFGetTypeID(properties) != CFDictionaryGetTypeID()) return false;
    const auto data32 = [properties](CFStringRef key, std::uint32_t &value) noexcept {
        const auto property = CFDictionaryGetValue(properties, key);
        if (!property || CFGetTypeID(property) != CFDataGetTypeID()) return false;
        const auto data = static_cast<CFDataRef>(property);
        if (CFDataGetLength(data) != 4) return false;
        const auto *bytes = CFDataGetBytePtr(data);
        if (!bytes) return false;
        value = std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8) |
            (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
        return true;
    };
    std::uint32_t vendor = 0, policyDevice = 0, classCode = 0;
    if (!data32(CFSTR("vendor-id"), vendor) || !data32(CFSTR("device-id"), policyDevice) ||
        !data32(CFSTR("class-code"), classCode) || vendor != 0x8086 || (classCode >> 16) != 3)
        return false;
    std::uint32_t reportedIdentity = 0;
    if (const auto property = CFDictionaryGetValue(properties, CFSTR("N97PhysicalIdentity"))) {
        if (CFGetTypeID(property) != CFNumberGetTypeID()) return false;
        const auto number = static_cast<CFNumberRef>(property);
        std::int64_t value = 0;
        if (CFNumberIsFloatType(number) ||
            !CFNumberGetValue(number, kCFNumberSInt64Type, &value) ||
            value < 0 || static_cast<std::uint64_t>(value) > UINT32_MAX ||
            value != 0x46a38086) return false;
        reportedIdentity = static_cast<std::uint32_t>(value);
        // kern_xelp_platform.hpp admits these two policy IDs for physical
        // 46A3. adlnBootstrap publishes configRead32(0) on that same PCI node,
        // including the ADL-P Display13 route. A present conflict never falls
        // back to device-id. This observation grants no owner capability.
        if (policyDevice != 0x46a3 && policyDevice != 0x9a49) return false;
    } else if (policyDevice != 0x46a3) return false;
    result.vendorID = vendor;
    result.deviceID = 0x46a3;
    result.registryDeviceID = policyDevice;
    result.whateverXeIdentity = reportedIdentity;
    return true;
}
bool sameNativeVp9Device(const NativeVp9Device &a, const NativeVp9Device &b) noexcept {
    return a.gpuRegistryID == b.gpuRegistryID && a.pciRegistryID == b.pciRegistryID &&
        a.vendorID == b.vendorID && a.deviceID == b.deviceID &&
        a.registryDeviceID == b.registryDeviceID && a.whateverXeIdentity == b.whateverXeIdentity;
}
} // namespace detail
namespace {
constexpr std::size_t MaxPacketBytes = 32U * 1024U * 1024U;
constexpr std::uint32_t MaxExports = 8;
constexpr std::uint64_t MaxExportBytes = 256ULL * 1024ULL * 1024ULL;

template <typename T> struct CFHandle {
    T value = nullptr;
    ~CFHandle() { if (value) CFRelease(value); }
    CFHandle() noexcept = default;
    CFHandle(const CFHandle &) = delete;
    CFHandle &operator=(const CFHandle &) = delete;
};
struct IOHandle {
    io_object_t value = IO_OBJECT_NULL;
    ~IOHandle() { if (value) IOObjectRelease(value); }
    IOHandle() noexcept = default;
    IOHandle(const IOHandle &) = delete;
    IOHandle &operator=(const IOHandle &) = delete;
};
NativeVp9Result failure(NativeVp9Error error, OSStatus status = 0,
                        core::Result syntax = core::Result::ok) noexcept {
    return {error, status, syntax};
}
CFMutableDictionaryRef dictionary() noexcept {
    return CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
bool number(CFMutableDictionaryRef destination, CFStringRef key, std::int64_t value) noexcept {
    CFHandle<CFNumberRef> item;
    item.value = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &value);
    if (!item.value) return false;
    CFDictionarySetValue(destination, key, item.value);
    return true;
}
bool targetAncestor(io_registry_entry_t accelerator, NativeVp9Device &result) noexcept {
    io_registry_entry_t current = IO_OBJECT_NULL;
    if (IORegistryEntryGetParentEntry(accelerator, kIOServicePlane, &current) != KERN_SUCCESS)
        return false;
    // Bounded parent walk, using only public registry handles/properties. No
    // PCI device open, register access, private user client or address lookup.
    for (unsigned depth = 0; current && depth < 8; ++depth) {
        IOHandle retained;
        retained.value = current;
        current = IO_OBJECT_NULL;
        if (IOObjectConformsTo(retained.value, "IOPCIDevice")) {
            CFHandle<CFMutableDictionaryRef> properties;
            // No recursive property search: the policy ID and WhateverXe's
            // report must belong to the very same nearest PCI ancestor.
            if (IORegistryEntryCreateCFProperties(retained.value, &properties.value,
                    kCFAllocatorDefault, 0) != KERN_SUCCESS ||
                !detail::nativeVp9PCIIdentity(properties.value, result))
                return false;
            if (IORegistryEntryGetRegistryEntryID(retained.value, &result.pciRegistryID) !=
                KERN_SUCCESS || !result.pciRegistryID) return false;
            return true;
        }
        if (IORegistryEntryGetParentEntry(retained.value, kIOServicePlane, &current) != KERN_SUCCESS)
            return false;
    }
    if (current) IOObjectRelease(current);
    return false;
}

// VP Codec ISO Media File Format Binding v1.0: FullBox payload, not a box
// size/fourcc header. The 8-byte VPCodecConfigurationRecord follows version
// and flags; VP9 codecInitializationDataSize is always zero. Original code
// against https://www.webmproject.org/vp9/mp4/ (no FFmpeg source copied).
bool vpcc(std::uint8_t colorSpace, bool fullRange, std::uint8_t (&bytes)[12]) noexcept {
    std::uint8_t primaries = 2, transfer = 2, matrix = 2; // Unspecified.
    switch (colorSpace) {
        case 0: break;
        case 1: matrix = 6; break; // BT.601 matrix; primaries/transfer unspecified.
        case 3: primaries = 6; transfer = 6; matrix = 6; break;
        case 2: primaries = 1; transfer = 1; matrix = 1; break;
        case 4: primaries = 7; transfer = 7; matrix = 7; break;
        case 5: primaries = 9; transfer = 14; matrix = 9; break;
        default: return false; // Reserved and RGB do not describe Profile 0 4:2:0.
    }
    bytes[0] = 1;
    bytes[1] = 0; bytes[2] = 0; bytes[3] = 0;
    bytes[4] = 0; // Profile 0.
    bytes[5] = 0; // Undefined level, not an unmeasured throughput claim.
    // VP binding's default 4:2:0 sample position is colocated (value 1).
    bytes[6] = static_cast<std::uint8_t>((8U << 4) | (1U << 1) | (fullRange ? 1U : 0U));
    bytes[7] = primaries; bytes[8] = transfer; bytes[9] = matrix;
    bytes[10] = 0; bytes[11] = 0;
    return true;
}

NativeVp9Result verifySelection(VTDecompressionSessionRef session,
                               std::uint64_t expected) noexcept {
    CFHandle<CFTypeRef> hardware, gpu;
    auto status = VTSessionCopyProperty(session,
        kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,
        kCFAllocatorDefault, &hardware.value);
    if (status != noErr || !hardware.value || CFGetTypeID(hardware.value) != CFBooleanGetTypeID())
        return failure(NativeVp9Error::HardwareUnavailable, status);
    if (!CFBooleanGetValue(static_cast<CFBooleanRef>(hardware.value)))
        return failure(NativeVp9Error::HardwareUnavailable);
    status = VTSessionCopyProperty(session, kVTDecompressionPropertyKey_UsingGPURegistryID,
                                  kCFAllocatorDefault, &gpu.value);
    if (status != noErr || !gpu.value || CFGetTypeID(gpu.value) != CFNumberGetTypeID())
        return failure(NativeVp9Error::BindingUnavailable, status);
    std::int64_t identifier = 0;
    if (!CFNumberGetValue(static_cast<CFNumberRef>(gpu.value), kCFNumberSInt64Type, &identifier) ||
        identifier <= 0) return failure(NativeVp9Error::BindingUnavailable);
    if (static_cast<std::uint64_t>(identifier) != expected) return failure(NativeVp9Error::WrongGPU);
    return {};
}
} // namespace

// Bounds exports owned by one decoder across native session recreation. The
// decoder and every exported frame retain this budget independently. Native
// decoder-internal allocations and third-party independent CVPixelBuffer
// retains remain OS/caller owned.
struct NativeVp9ExportBudget {
    std::atomic<std::uint32_t> references {1};
    std::atomic<std::uint32_t> count {0};
    std::atomic<std::uint64_t> bytes {0};
    bool claim(std::uint64_t size) noexcept {
        if (!size || size > MaxExportBytes) return false;
        if (count.fetch_add(1, std::memory_order_acq_rel) >= MaxExports) {
            count.fetch_sub(1, std::memory_order_acq_rel);
            return false;
        }
        auto previous = bytes.load(std::memory_order_acquire);
        do {
            if (size > MaxExportBytes - previous) {
                count.fetch_sub(1, std::memory_order_acq_rel);
                return false;
            }
        } while (!bytes.compare_exchange_weak(previous, previous + size,
            std::memory_order_acq_rel, std::memory_order_acquire));
        references.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    void releaseReference() noexcept {
        if (references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete this;
    }
    void releaseFrame(std::uint64_t size) noexcept {
        bytes.fetch_sub(size, std::memory_order_acq_rel);
        count.fetch_sub(1, std::memory_order_acq_rel);
        releaseReference();
    }
};

NativeVp9Frame::~NativeVp9Frame() { reset(); }
NativeVp9Frame::NativeVp9Frame(NativeVp9Frame &&other) noexcept
    : pixels_(std::move(other.pixels_)), completion_(other.completion_),
      budget_(std::exchange(other.budget_, nullptr)) {
    other.completion_ = {};
}
NativeVp9Frame &NativeVp9Frame::operator=(NativeVp9Frame &&other) noexcept {
    if (this != &other) {
        reset();
        pixels_ = std::move(other.pixels_);
        completion_ = other.completion_;
        budget_ = std::exchange(other.budget_, nullptr);
        other.completion_ = {};
    }
    return *this;
}
void NativeVp9Frame::reset() noexcept {
    const auto bytes = pixels_.layout().allocationBytes;
    pixels_.reset();
    completion_ = {};
    if (budget_) budget_->releaseFrame(bytes);
    budget_ = nullptr;
}

struct NativeVp9Decoder::Impl {
    VTDecompressionSessionRef session = nullptr;
    CMVideoFormatDescriptionRef format = nullptr;
    NativeVp9Device target {};
    NativeVp9ExportBudget *budget = nullptr; // Borrowed from NativeVp9Decoder.
    core::Vp9Frontend frontend;
    std::uint32_t width = 0, height = 0;
    std::uint8_t colorSpace = 0;
    bool fullRange = false, ended = false, unexpectedCallback = false;
    std::uint64_t lastFrameID = 0;
    CMTime lastPresentationTime = kCMTimeInvalid;
    struct Pending {
        bool active = false;
        unsigned callbacks = 0;
        CMTime pts = kCMTimeInvalid;
        NativeVp9Result result {};
        NativeVp9Completion receipt {};
        surface::PixelBuffer pixels;
    } pending;

    ~Impl() {
        if (session) {
            VTDecompressionSessionInvalidate(session);
            CFRelease(session);
        }
        if (format) CFRelease(format);
    }
    static void callback(void *context, void *source, OSStatus status,
                         VTDecodeInfoFlags flags, CVImageBufferRef image,
                         CMTime pts, CMTime) noexcept {
        auto &state = *static_cast<Impl *>(context);
        auto &work = state.pending;
        if (!work.active || source != &work) {
            state.unexpectedCallback = true;
            return;
        }
        ++work.callbacks;
        work.receipt.callbackStatus = status;
        work.receipt.callbackFlags = flags;
        if (work.callbacks != 1 || !CMTIME_IS_NUMERIC(pts) || CMTimeCompare(pts, work.pts) != 0) {
            work.result = failure(NativeVp9Error::CallbackMismatch, status);
            return;
        }
        if (status != noErr) { work.result = failure(NativeVp9Error::NativeFailure, status); return; }
        if ((flags & kVTDecodeInfo_FrameDropped) != 0) {
            work.result = failure(NativeVp9Error::FrameDropped); return;
        }
        if (!image || CFGetTypeID(image) != CVPixelBufferGetTypeID()) {
            work.result = failure(NativeVp9Error::NoOutput); return;
        }
        const auto expectedFormat = state.fullRange ? kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
                                                   : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
        if (CVPixelBufferGetPixelFormatType(image) != expectedFormat ||
            CVPixelBufferGetWidth(image) != state.width || CVPixelBufferGetHeight(image) != state.height ||
            surface::PixelBuffer::retainCompleted(image, surface::PixelFormat::NV12, work.pixels) !=
                surface::Error::None) work.result = failure(NativeVp9Error::InvalidSurface);
    }
};

NativeVp9Decoder::NativeVp9Decoder() noexcept = default;
NativeVp9Decoder::~NativeVp9Decoder() {
    close();
    if (budget_) budget_->releaseReference();
}

NativeVp9Result NativeVp9Decoder::probeTarget(NativeVp9Device &output) noexcept {
    output = {};
    IOHandle iterator;
    auto matching = IOServiceMatching("IOGraphicsAccelerator2");
    if (!matching) return failure(NativeVp9Error::AllocationFailed);
    const auto status = IOServiceGetMatchingServices(kIOMainPortDefault, matching, &iterator.value);
    if (status != KERN_SUCCESS) return failure(NativeVp9Error::TargetUnavailable, status);
    NativeVp9Device found {};
    for (;;) {
        IOHandle accelerator;
        accelerator.value = IOIteratorNext(iterator.value);
        if (!accelerator.value) break;
        NativeVp9Device candidate {};
        if (!targetAncestor(accelerator.value, candidate)) continue;
        if (IORegistryEntryGetRegistryEntryID(accelerator.value, &candidate.gpuRegistryID) !=
            KERN_SUCCESS || !candidate.gpuRegistryID ||
            candidate.gpuRegistryID > std::uint64_t(std::numeric_limits<std::int64_t>::max())) continue;
        if (found.gpuRegistryID) return failure(NativeVp9Error::AmbiguousTarget);
        found = candidate;
    }
    if (!found.gpuRegistryID) return failure(NativeVp9Error::TargetUnavailable);
    output = found;
    return {};
}

NativeVp9Result NativeVp9Decoder::open(std::uint32_t width, std::uint32_t height,
                                      bool fullRange, std::uint8_t colorSpace) noexcept {
    if (impl_) return failure(NativeVp9Error::InvalidState);
    std::uint8_t configuration[12] {};
    if (!width || !height || width > surface::MaxWidth || height > surface::MaxHeight ||
        !vpcc(colorSpace, fullRange, configuration)) return failure(NativeVp9Error::InvalidArgument);
    NativeVp9Device target {};
    auto result = probeTarget(target);
    if (!result) return result;
    std::unique_ptr<Impl> state(new (std::nothrow) Impl);
    if (!state) return failure(NativeVp9Error::AllocationFailed);
    // Old frames can outlive close/seek and even this decoder. Reusing the
    // same budget prevents a reopened session from admitting another eight
    // exports while the preceding session's exports are still retained.
    if (!budget_) budget_ = new (std::nothrow) NativeVp9ExportBudget;
    if (!budget_) return failure(NativeVp9Error::AllocationFailed);
    state->budget = budget_;
    state->target = target; state->width = width; state->height = height;
    state->fullRange = fullRange; state->colorSpace = colorSpace;
    CFHandle<CFMutableDictionaryRef> extensions, atoms, specification, attributes, surfaceProperties;
    extensions.value = dictionary(); atoms.value = dictionary(); specification.value = dictionary();
    attributes.value = dictionary(); surfaceProperties.value = dictionary();
    CFHandle<CFDataRef> codecConfig;
    codecConfig.value = CFDataCreate(kCFAllocatorDefault, configuration, sizeof(configuration));
    if (!extensions.value || !atoms.value || !specification.value || !attributes.value ||
        !surfaceProperties.value || !codecConfig.value) return failure(NativeVp9Error::AllocationFailed);
    CFDictionarySetValue(atoms.value, CFSTR("vpcC"), codecConfig.value);
    CFDictionarySetValue(extensions.value, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms,
                         atoms.value);
    auto status = CMVideoFormatDescriptionCreate(kCFAllocatorDefault, kCMVideoCodecType_VP9,
        static_cast<std::int32_t>(width), static_cast<std::int32_t>(height), extensions.value, &state->format);
    if (status != noErr || !state->format) return failure(NativeVp9Error::NativeFailure, status);
    CFDictionarySetValue(specification.value, kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder,
                         kCFBooleanTrue);
    const auto pixelFormat = fullRange ? kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
                                      : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    if (!number(specification.value, kVTVideoDecoderSpecification_RequiredDecoderGPURegistryID,
                static_cast<std::int64_t>(target.gpuRegistryID)) ||
        !number(attributes.value, kCVPixelBufferPixelFormatTypeKey, pixelFormat) ||
        !number(attributes.value, kCVPixelBufferWidthKey, width) ||
        !number(attributes.value, kCVPixelBufferHeightKey, height))
        return failure(NativeVp9Error::AllocationFailed);
    CFDictionarySetValue(attributes.value, kCVPixelBufferIOSurfacePropertiesKey, surfaceProperties.value);
    VTDecompressionOutputCallbackRecord callback {Impl::callback, state.get()};
    status = VTDecompressionSessionCreate(kCFAllocatorDefault, state->format, specification.value,
                                         attributes.value, &callback, &state->session);
    if (status != noErr || !state->session) return failure(NativeVp9Error::HardwareUnavailable, status);
    result = verifySelection(state->session, target.gpuRegistryID);
    if (!result) return result;
    impl_ = std::move(state);
    return {};
}

NativeVp9Result NativeVp9Decoder::decode(core::ByteView packet, std::uint64_t frameID,
                                        std::int64_t presentationValue, std::int32_t timescale,
                                        NativeVp9Frame &output) noexcept {
    if (!packet.data || !packet.size || packet.size > MaxPacketBytes || !frameID || timescale <= 0)
        return failure(NativeVp9Error::InvalidArgument);
    if (!impl_ || output || !nextOperationID_ || nextOperationID_ == UINT64_MAX)
        return failure(NativeVp9Error::InvalidState);
    auto &state = *impl_;
    if (state.ended) return failure(NativeVp9Error::EndOfStream);
    if (frameID <= state.lastFrameID) return failure(NativeVp9Error::InvalidArgument);
    const CMTime pts = CMTimeMake(presentationValue, timescale);
    // CoreMedia requires distinct timestamps within one stream. This visible,
    // serial VP9 path accepts presentation order only, comparing rational time
    // values so 1/30 and 2/60 cannot describe separate completed frames.
    if (state.lastFrameID && CMTimeCompare(pts, state.lastPresentationTime) <= 0)
        return failure(NativeVp9Error::InvalidArgument);
    if (state.budget->count.load(std::memory_order_acquire) >= MaxExports)
        return failure(NativeVp9Error::ExportLimit);
    // Snapshot once into CoreMedia-owned storage before parsing. The parsed
    // bytes are exactly the bytes submitted, even if the caller later reuses
    // its input buffer. The block is retained by the sample through completion.
    CFHandle<CMBlockBufferRef> block;
    CFHandle<CMSampleBufferRef> sample;
    auto status = CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, packet.size,
        kCFAllocatorDefault, nullptr, 0, packet.size, 0, &block.value);
    if (status != noErr || !block.value) return failure(NativeVp9Error::AllocationFailed, status);
    status = CMBlockBufferReplaceDataBytes(packet.data, block.value, 0, packet.size);
    if (status != noErr) return failure(NativeVp9Error::NativeFailure, status);
    char *snapshot = nullptr;
    std::size_t contiguous = 0, total = 0;
    status = CMBlockBufferGetDataPointer(block.value, 0, &contiguous, &total, &snapshot);
    if (status != noErr || !snapshot || contiguous != packet.size || total != packet.size)
        return failure(NativeVp9Error::NativeFailure, status);
    core::Vp9Picture picture {};
    auto syntax = state.frontend.prepare(
        {reinterpret_cast<const std::uint8_t *>(snapshot), packet.size}, picture);
    if (syntax != core::Result::ok) return failure(NativeVp9Error::InvalidBitstream, 0, syntax);
    const auto reject = [&state, &picture](NativeVp9Error error) noexcept {
        state.frontend.cancel(picture.serial);
        return failure(error);
    };
    if (picture.frame.profile != 0 || picture.frame.bitDepth != 8 || !picture.frame.showFrame)
        return reject(NativeVp9Error::UnsupportedStream);
    if (!state.lastFrameID && !picture.frame.keyFrame) return reject(NativeVp9Error::NeedKeyFrame);
    if (picture.frame.width != state.width || picture.frame.height != state.height ||
        picture.frame.fullRange != state.fullRange ||
        (state.colorSpace && picture.colorSpace != state.colorSpace))
        return reject(NativeVp9Error::ConfigurationChanged);
    NativeVp9Device target {};
    auto result = probeTarget(target);
    if (!result || !detail::sameNativeVp9Device(target, state.target)) {
        state.frontend.cancel(picture.serial);
        if (result) result = failure(NativeVp9Error::WrongGPU);
        close();
        return result;
    }
    const CMSampleTimingInfo timing {kCMTimeInvalid, pts, kCMTimeInvalid};
    const std::size_t sampleBytes = packet.size;
    status = CMSampleBufferCreateReady(kCFAllocatorDefault, block.value, state.format,
        1, 1, &timing, 1, &sampleBytes, &sample.value);
    if (status != noErr || !sample.value) {
        state.frontend.cancel(picture.serial);
        return failure(NativeVp9Error::NativeFailure, status);
    }
    auto &work = state.pending;
    work.pixels.reset(); work.result = {}; work.callbacks = 0; work.pts = pts;
    work.receipt = {nextOperationID_++, frameID, state.target.gpuRegistryID,
                    presentationValue, timescale, 0, 0, false};
    state.unexpectedCallback = false;
    work.active = true;
    VTDecodeInfoFlags flags = 0;
    // Apple documents completion plus the callback before return when both
    // asynchronous and temporal-processing flags are clear. No callback is
    // synthesized, and queue/IRQ counters are never treated as a frame fence.
    status = VTDecompressionSessionDecodeFrame(state.session, sample.value, 0, &work, &flags);
    work.active = false;
    if (status != noErr) result = failure(NativeVp9Error::NativeFailure, status);
    else if (state.unexpectedCallback || work.callbacks != 1 || (flags & kVTDecodeInfo_Asynchronous) != 0)
        result = failure(NativeVp9Error::CallbackMismatch);
    else if ((flags & kVTDecodeInfo_FrameDropped) != 0) result = failure(NativeVp9Error::FrameDropped);
    else if (!work.result) result = work.result;
    else if (!work.pixels) result = failure(NativeVp9Error::NoOutput);
    else result = verifySelection(state.session, state.target.gpuRegistryID);
    if (result) {
        // Registry IDs may survive a change in the published policy/report.
        // Recheck the same evidence after the synchronous operation, before
        // committing references or exporting output. No attestation is inferred.
        NativeVp9Device completedTarget {};
        result = probeTarget(completedTarget);
        if (result && !detail::sameNativeVp9Device(completedTarget, state.target))
            result = failure(NativeVp9Error::WrongGPU);
    }
    if (!result) {
        state.frontend.cancel(picture.serial);
        close(); // Native references may already have changed: explicit resync.
        return result;
    }
    const auto bytes = work.pixels.layout().allocationBytes;
    if (!state.budget->claim(bytes)) {
        state.frontend.cancel(picture.serial);
        close();
        return failure(NativeVp9Error::ExportLimit);
    }
    syntax = state.frontend.commitSyntax(picture.serial);
    if (syntax != core::Result::ok) {
        state.budget->releaseFrame(bytes);
        close();
        return failure(NativeVp9Error::InvalidState, 0, syntax);
    }
    work.receipt.hardwareSelected = true;
    output.pixels_ = std::move(work.pixels);
    output.completion_ = work.receipt;
    output.budget_ = state.budget;
    state.lastFrameID = frameID;
    state.lastPresentationTime = pts;
    return {};
}

NativeVp9Result NativeVp9Decoder::flush() noexcept {
    if (!impl_) return failure(NativeVp9Error::InvalidState);
    const auto finish = VTDecompressionSessionFinishDelayedFrames(impl_->session);
    const auto wait = VTDecompressionSessionWaitForAsynchronousFrames(impl_->session);
    if (finish != noErr || wait != noErr || impl_->unexpectedCallback) {
        const auto result = failure(impl_->unexpectedCallback ? NativeVp9Error::CallbackMismatch
                                                              : NativeVp9Error::NativeFailure,
                                    finish != noErr ? finish : wait);
        close();
        return result;
    }
    return {};
}
NativeVp9Result NativeVp9Decoder::seek() noexcept {
    if (!impl_) return failure(NativeVp9Error::InvalidState);
    const auto width = impl_->width, height = impl_->height;
    const auto fullRange = impl_->fullRange;
    const auto colorSpace = impl_->colorSpace;
    auto result = flush();
    if (!result) return result;
    close();
    return open(width, height, fullRange, colorSpace);
}
NativeVp9Result NativeVp9Decoder::endOfStream() noexcept {
    if (!impl_) return failure(NativeVp9Error::InvalidState);
    if (impl_->ended) return failure(NativeVp9Error::EndOfStream);
    auto result = flush();
    if (!result) return result;
    const auto syntax = impl_->frontend.endOfStream();
    if (syntax != core::Result::ok) return failure(NativeVp9Error::InvalidState, 0, syntax);
    impl_->ended = true;
    return {};
}
void NativeVp9Decoder::close() noexcept { impl_.reset(); }
bool NativeVp9Decoder::isOpen() const noexcept { return impl_ && impl_->session; }
NativeVp9Device NativeVp9Decoder::device() const noexcept { return impl_ ? impl_->target : NativeVp9Device {}; }

const char *nativeVp9ErrorName(NativeVp9Error error) noexcept {
    switch (error) {
        case NativeVp9Error::None: return "ok";
        case NativeVp9Error::InvalidArgument: return "invalid_argument";
        case NativeVp9Error::InvalidState: return "invalid_state";
        case NativeVp9Error::TargetUnavailable: return "target_8086_46a3_unavailable";
        case NativeVp9Error::AmbiguousTarget: return "ambiguous_target";
        case NativeVp9Error::AllocationFailed: return "allocation_failed";
        case NativeVp9Error::HardwareUnavailable: return "native_hardware_decoder_unavailable";
        case NativeVp9Error::BindingUnavailable: return "native_gpu_binding_unavailable";
        case NativeVp9Error::WrongGPU: return "native_gpu_binding_mismatch";
        case NativeVp9Error::InvalidBitstream: return "invalid_bitstream";
        case NativeVp9Error::UnsupportedStream: return "unsupported_stream";
        case NativeVp9Error::NeedKeyFrame: return "key_frame_required";
        case NativeVp9Error::ConfigurationChanged: return "configuration_changed_reopen_required";
        case NativeVp9Error::NativeFailure: return "native_decoder_error";
        case NativeVp9Error::CallbackMismatch: return "native_callback_mismatch";
        case NativeVp9Error::FrameDropped: return "native_frame_dropped";
        case NativeVp9Error::NoOutput: return "native_output_missing";
        case NativeVp9Error::InvalidSurface: return "native_surface_invalid";
        case NativeVp9Error::ExportLimit: return "native_export_limit";
        case NativeVp9Error::EndOfStream: return "end_of_stream";
    }
    return "unknown_native_error";
}
} // namespace imb::hal
#endif
