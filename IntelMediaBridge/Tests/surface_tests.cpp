// SPDX-License-Identifier: BSD-3-Clause
#include <IntelMediaSurface/Surface.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

namespace surface = imb::surface;

#define CHECK(expression) do { if (!(expression)) { \
    std::fprintf(stderr, "surface_tests:%d: %s\n", __LINE__, #expression); \
    std::exit(1); } } while (false)

static void geometry() {
    struct Case { std::uint32_t width, height; std::uint64_t nv12Bytes; };
    for (const auto test : std::array<Case, 2>{{{1920, 1080, 3110400}, {3840, 2160, 12441600}}}) {
        for (auto format : {surface::PixelFormat::NV12, surface::PixelFormat::P010}) {
            surface::Layout layout {};
            const auto bytes = format == surface::PixelFormat::NV12 ? 1U : 2U;
            CHECK(surface::makeLinearLayout(format, test.width, test.height, 64, 64, layout) ==
                  surface::Error::None);
            CHECK(layout.allocationBytes == test.nv12Bytes * bytes);
            CHECK(layout.planes[0].offset == 0);
            CHECK(layout.planes[1].offset == std::uint64_t(test.width) * test.height * bytes);
            CHECK(layout.planes[1].width == test.width / 2);
            CHECK(layout.planes[1].height == test.height / 2);
            CHECK(layout.planes[0].rowBytes == std::uint64_t(test.width) * bytes);
            CHECK(surface::validateLayout(layout) == surface::Error::None);
        }
    }
    surface::Layout odd {};
    CHECK(surface::makeLinearLayout(surface::PixelFormat::NV12, 3, 3, 1, 1, odd) ==
          surface::Error::None);
    CHECK(odd.planes[0].rowBytes == 3 && odd.planes[0].bytesPerRow == 4);
    CHECK(odd.planes[1].width == 2 && odd.planes[1].height == 2);
    CHECK(odd.planes[1].offset == 12 && odd.allocationBytes == 20);
    CHECK(surface::makeLinearLayout(surface::PixelFormat::P010, 3, 3, 1, 1, odd) ==
          surface::Error::None);
    CHECK(odd.allocationBytes == 40);
    const auto retained = odd;
    CHECK(surface::makeLinearLayout(surface::PixelFormat::P010, 0, 3, 64, 64, odd) ==
          surface::Error::InvalidArgument);
    CHECK(odd.allocationBytes == 0);
    CHECK(surface::makeLinearLayout(surface::PixelFormat::NV12, 3841, 2160, 64, 64, odd) ==
          surface::Error::InvalidArgument);
    CHECK(surface::makeLinearLayout(surface::PixelFormat::NV12, 3840, 2161, 64, 64, odd) ==
          surface::Error::InvalidArgument);
    for (auto alignment : {0U, 3U, 8192U})
        CHECK(surface::makeLinearLayout(surface::PixelFormat::NV12, 16, 16, alignment, 64, odd) ==
              surface::Error::InvalidArgument);
    CHECK(surface::makeLinearLayout(static_cast<surface::PixelFormat>(99), 16, 16, 64, 64, odd) ==
          surface::Error::UnsupportedFormat);
    odd = retained;
    odd.planes[1].offset = odd.planes[0].storageBytes - 2;
    CHECK(surface::validateLayout(odd) == surface::Error::InvalidLayout);
    odd = retained;
    --odd.planes[1].storageBytes;
    CHECK(surface::validateLayout(odd) == surface::Error::InvalidLayout);
    odd = retained;
    odd.planes[1].offset = std::numeric_limits<std::uint64_t>::max() - 1;
    CHECK(surface::validateLayout(odd) == surface::Error::ArithmeticOverflow);
    odd = retained;
    odd.planes[0].bytesPerRow = std::numeric_limits<std::uint64_t>::max() - 1;
    CHECK(surface::validateLayout(odd) == surface::Error::ArithmeticOverflow);
    odd = retained;
    odd.planes[1].bytesPerRow = 9; // P010 samples cannot use a half-word stride.
    CHECK(surface::validateLayout(odd) == surface::Error::InvalidLayout);
}

static void checksums() {
    surface::Layout layout {};
    // 4x5 NV12 contains exactly 32 active bytes: 20 Y and 12 UV.
    CHECK(surface::makeLinearLayout(surface::PixelFormat::NV12, 4, 5, 16, 64, layout) ==
          surface::Error::None);
    std::vector<std::uint8_t> memory(static_cast<std::size_t>(layout.allocationBytes), 0xa5);
    std::array<surface::ConstPlaneView, 2> views {};
    for (std::size_t i = 0; i < views.size(); ++i) {
        const auto &p = layout.planes[i];
        auto *base = memory.data() + p.offset;
        views[i] = {base, p.width, p.height, p.bytesPerRow, p.storageBytes};
        for (std::uint32_t y = 0; y < p.height; ++y)
            for (std::uint64_t x = 0; x < p.rowBytes; ++x) base[y * p.bytesPerRow + x] = 0;
    }
    std::uint32_t checksum = 0;
    CHECK(surface::activeRowCRC32C(layout, views, checksum) == surface::Error::None);
    // RFC 3720 B.4 / CRC-32C standard vector, 32 zero bytes.
    CHECK(checksum == 0x8a9136aaU);
    memory[4] ^= 0xff; // Padding, deliberately outside active Y width.
    memory[layout.planes[1].offset + 4] ^= 0xff; // UV row padding.
    CHECK(surface::activeRowCRC32C(layout, views, checksum) == surface::Error::None);
    CHECK(checksum == 0x8a9136aaU);
    std::uint8_t next = 0;
    for (const auto &p : layout.planes)
        for (std::uint32_t y = 0; y < p.height; ++y)
            for (std::uint64_t x = 0; x < p.rowBytes; ++x)
                memory[p.offset + y * p.bytesPerRow + x] = next++;
    CHECK(next == 32);
    CHECK(surface::activeRowCRC32C(layout, views, checksum) == surface::Error::None);
    CHECK(checksum == 0x46dd794eU); // Standard 0..31 CRC-32C vector.
    memory[0] ^= 1;
    CHECK(surface::activeRowCRC32C(layout, views, checksum) == surface::Error::None);
    CHECK(checksum != 0x46dd794eU);
    auto invalid = views;
    invalid[1].accessibleBytes = 1;
    CHECK(surface::activeRowCRC32C(layout, invalid, checksum) == surface::Error::InvalidLayout);
    CHECK(checksum == 0);
    invalid = views;
    invalid[1].data = nullptr;
    CHECK(surface::activeRowCRC32C(layout, invalid, checksum) == surface::Error::InvalidLayout);
    invalid = views;
    invalid[0].bytesPerRow = std::numeric_limits<std::uint64_t>::max();
    CHECK(surface::activeRowCRC32C(layout, invalid, checksum) == surface::Error::ArithmeticOverflow);
}

#if defined(__APPLE__)
static void retainNativeOutput() {
    // Ownership/layout tests only: these are CPU allocations, not evidence of
    // a decode completion. The decoder must establish completion separately.
    surface::PixelBuffer held;
    CHECK(surface::PixelBuffer::retainCompleted(nullptr, surface::PixelFormat::NV12, held) ==
          surface::Error::InvalidArgument);
    for (const auto format : {kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                              kCVPixelFormatType_420YpCbCr8BiPlanarFullRange}) {
        auto attributes = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        auto iosurface = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CHECK(attributes && iosurface);
        CFDictionarySetValue(attributes, kCVPixelBufferIOSurfacePropertiesKey, iosurface);
        CVPixelBufferRef buffer = nullptr;
        CHECK(CVPixelBufferCreate(kCFAllocatorDefault, 32, 24, format, attributes, &buffer) ==
              kCVReturnSuccess);
        CFRelease(iosurface);
        CFRelease(attributes);
        CHECK(buffer);
        CHECK(surface::PixelBuffer::retainCompleted(buffer, surface::PixelFormat::P010, held) ==
              surface::Error::InvalidLayout);
        CHECK(!held);
        CHECK(surface::PixelBuffer::retainCompleted(buffer, surface::PixelFormat::NV12, held) ==
              surface::Error::None);
        CHECK(surface::PixelBuffer::retainCompleted(buffer, surface::PixelFormat::NV12, held) ==
              surface::Error::InvalidState);
        CVPixelBufferRelease(buffer);
        CHECK(held.layout().width == 32 && held.layout().height == 24);
        surface::ReadLock lock;
        CHECK(lock.lock(held) == surface::Error::None);
        held.reset();
        CHECK(lock.planes()[0].data && lock.planes()[1].data);
        lock.unlock();
    }
}

static void nativePool() {
    for (const auto width : {1920U, 3840U}) {
        for (auto format : {surface::PixelFormat::NV12, surface::PixelFormat::P010}) {
            surface::PoolConfig config;
            config.width = width;
            config.height = width == 1920 ? 1080 : 2160;
            config.format = format;
            config.requestedCapacity = 2;
            config.byteBudget = 64ULL * 1024 * 1024;
            std::unique_ptr<surface::PixelBufferPool> pool;
            CHECK(surface::PixelBufferPool::create(config, pool) == surface::Error::None);
            CHECK(pool && pool->capacity() == 2 && pool->bytesPerBuffer() != 0);
            CHECK(pool->maximumAllocationBytes() <= config.byteBudget);
            surface::PixelBuffer first, second, third;
            CHECK(pool->acquire(first) == surface::Error::None);
            CHECK(pool->acquire(second) == surface::Error::None);
            CHECK(pool->acquire(third) == surface::Error::PoolExhausted);
            CHECK(!third);
            CHECK(pool->acquire(first) == surface::Error::InvalidState);
            // A renderer's independent native retain must prevent reuse.
            const auto rendererReference = CVPixelBufferRetain(first.native());
            first.reset();
            CHECK(pool->acquire(third) == surface::Error::PoolExhausted);
            CVPixelBufferRelease(rendererReference);
            CHECK(pool->acquire(third) == surface::Error::None);
            CHECK(CVPixelBufferLockBaseAddress(third.native(), 0) == kCVReturnSuccess);
            for (std::size_t i = 0; i < 2; ++i) {
                const auto &plane = third.layout().planes[i];
                auto *data = static_cast<std::uint8_t *>(CVPixelBufferGetBaseAddressOfPlane(third.native(), i));
                CHECK(data);
                for (std::uint32_t row = 0; row < plane.height; ++row)
                    for (std::uint64_t byte = 0; byte < plane.bytesPerRow; ++byte)
                        data[row * plane.bytesPerRow + byte] = byte < plane.rowBytes ? 0 : 0xa5;
            }
            CHECK(CVPixelBufferUnlockBaseAddress(third.native(), 0) == kCVReturnSuccess);
            surface::ReadLock lock;
            CHECK(lock.lock(third) == surface::Error::None);
            CHECK(lock.lock(third) == surface::Error::InvalidState);
            std::uint32_t checksum = 0;
            CHECK(lock.checksum(checksum) == surface::Error::None);
            const auto initialChecksum = checksum;
            third.reset();
            CHECK(pool->acquire(first) == surface::Error::PoolExhausted);
            // ReadLock pins the allocation across lease and pool teardown.
            second.reset();
            pool.reset();
            CHECK(lock.checksum(checksum) == surface::Error::None);
            CHECK(checksum == initialChecksum);
            lock.unlock();
            CHECK(lock.checksum(checksum) == surface::Error::InvalidState);
            std::printf("native IOSurface pool: %ux%u %s allocation/lifetime verified; GPU untested\n",
                        config.width, config.height,
                        format == surface::PixelFormat::NV12 ? "NV12" : "P010");
        }
    }
    surface::PoolConfig invalid;
    invalid.width = 3840;
    invalid.height = 2160;
    invalid.byteBudget = 1;
    std::unique_ptr<surface::PixelBufferPool> pool;
    CHECK(surface::PixelBufferPool::create(invalid, pool) == surface::Error::BudgetExceeded);
    CHECK(!pool);
    invalid.byteBudget = surface::MaxPoolBytes + 1;
    CHECK(surface::PixelBufferPool::create(invalid, pool) == surface::Error::InvalidArgument);
}
#endif

int main() {
    geometry();
    checksums();
#if defined(__APPLE__)
    retainNativeOutput();
    nativePool();
#endif
    std::puts("PASS: surface geometry, overflow rejection and active-row checksums; no decode performed");
}
