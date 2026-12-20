import Dispatch
import Foundation
import Metal
import XCTest
import WexComputeCache

// Exercise actual Metal compilation when a device is present. The fixture deliberately
// repeats function names across library instances to test ownership of cached objects.
final class ComputePipelineCacheTests: XCTestCase {
    private enum FixtureError: Error { case device, resources, execution }

    private func fixture() throws -> (MTLDevice, MTLLibrary) {
        let devices = MTLCopyAllDevices()
        let device: MTLDevice
        if let selection = ProcessInfo.processInfo.environment["WEX_CACHE_DEVICE_REGISTRY"] {
            guard selection.hasPrefix("0x"), let registry = UInt64(selection.dropFirst(2), radix: 16),
                  let match = devices.first(where: { $0.registryID == registry }) else { throw FixtureError.device }
            device = match
        } else {
            guard let first = devices.first else { throw XCTSkip("No Metal device") }
            device = first
        }
        return (device, try lib(on: device, bias: 0))
    }

    private func lib(on device: MTLDevice, bias: UInt32) throws -> MTLLibrary {
        let source = """
        #include <metal_stdlib>
        using namespace metal;
        constant uint factor [[function_constant(0)]];
        constant uint salt [[function_constant(2)]];
        kernel void cache_mix(device uint *output [[buffer(0)]], uint index [[thread_position_in_grid]]) {
            output[index] = ((index * factor) ^ salt) + \(bias)u;
        }
        """
        return try device.makeLibrary(source: source, options: nil)
    }

    private func request(_ salt: UInt32 = 0x1234) throws -> ComputePipelineCache.Request {
        try .init(function: "cache_mix", constants: [.init(index: 0, value: 37), .init(index: 2, value: salt)])
    }

    func testRequestCanonicalizationAndInvalidIndices() throws {
        let a = try request()
        let b = try ComputePipelineCache.Request(function: a.function, constants: a.constants.reversed().map { $0 })
        XCTAssertEqual(a, b)
        XCTAssertNotEqual(a, try request(9))
        XCTAssertNotEqual(a, try .init(function: a.function, constants: a.constants, usesIndirectCommands: true))
        for invalid in [[ComputePipelineCache.UInt32Constant(index: -1, value: 0)], a.constants + [a.constants[0]]] {
            XCTAssertThrowsError(try ComputePipelineCache.Request(function: a.function, constants: invalid))
        }
    }

    func testActualReuseAndLeastRecentlyUsedEviction() throws {
        let (device, library) = try fixture()
        let cache = try ComputePipelineCache(device: device, library: library, capacity: 2)
        XCTAssertThrowsError(try ComputePipelineCache(device: device, library: library, capacity: 0))
        let a = try request(1)
        let b = try request(2)
        let c = try request(3)
        let initial = try cache.pipeline(for: a)
        XCTAssertFalse(initial.reused)
        XCTAssertFalse(try cache.pipeline(for: b).reused)
        let recurring = try cache.pipeline(for: a)
        XCTAssertTrue(recurring.reused)
        XCTAssertTrue(initial.pipeline === recurring.pipeline)
        XCTAssertFalse(try cache.pipeline(for: c).reused)
        XCTAssertFalse(try cache.pipeline(for: b).reused)
    }

    func testFailureDoesNotEvictAndInvalidationForcesRebuild() throws {
        let (device, library) = try fixture()
        let cache = try ComputePipelineCache(device: device, library: library, capacity: 1)
        let key = try request()
        let original = try cache.pipeline(for: key)
        let wrong = try ComputePipelineCache.Request(function: key.function, constants: key.constants + [.init(index: 31, value: 0)])
        XCTAssertThrowsError(try cache.pipeline(for: wrong)) {
            XCTAssertEqual($0 as? ComputePipelineCache.Failure, .constantMismatch(index: 31))
        }
        XCTAssertTrue(try cache.pipeline(for: key).pipeline === original.pipeline)
        cache.invalidateAll()
        XCTAssertFalse(try cache.pipeline(for: key).reused)
    }

    func testSeparateLibraryWithSameFunctionNameHasSeparateCacheState() throws {
        let (device, library) = try fixture()
        let alternate = try lib(on: device, bias: 11)
        let first = try ComputePipelineCache(device: device, library: library)
        let another = try ComputePipelineCache(device: device, library: alternate)
        let key = try request()
        let a = try first.pipeline(for: key)
        let b = try another.pipeline(for: key)
        XCTAssertFalse(a.reused)
        XCTAssertFalse(b.reused)
        XCTAssertFalse(a.pipeline === b.pipeline)
        XCTAssertEqual(try firstWord(a.pipeline, device: device), 0x1234)
        XCTAssertEqual(try firstWord(b.pipeline, device: device), 0x1234 + 11)
    }

    private func firstWord(_ pipeline: MTLComputePipelineState, device: MTLDevice) throws -> UInt32 {
        guard let buffer = device.makeBuffer(length: 4, options: .storageModeShared),
              let queue = device.makeCommandQueue(), let command = queue.makeCommandBuffer(),
              let encoder = command.makeComputeCommandEncoder() else { throw FixtureError.resources }
        let word = buffer.contents().bindMemory(to: UInt32.self, capacity: 1)
        word.initialize(to: .max)
        encoder.setComputePipelineState(pipeline)
        encoder.setBuffer(buffer, offset: 0, index: 0)
        let one = MTLSize(width: 1, height: 1, depth: 1)
        encoder.dispatchThreadgroups(one, threadsPerThreadgroup: one)
        encoder.endEncoding()
        let complete = DispatchSemaphore(value: 0)
        command.addCompletedHandler { _ in complete.signal() }
        command.commit()
        guard complete.wait(timeout: .now() + 10) == .success,
              command.status == .completed else { throw command.error ?? FixtureError.execution }
        return word.pointee
    }

    func testConcurrentRequestsUseOnePublishedPipeline() throws {
        let (device, library) = try fixture()
        let cache = try ComputePipelineCache(device: device, library: library)
        let key = try request()
        final class Results: @unchecked Sendable {
            let lock = NSLock()
            var values: [Result<ComputePipelineCache.Lookup, Error>] = []
            func append(_ value: Result<ComputePipelineCache.Lookup, Error>) {
                lock.withLock { values.append(value) }
            }
        }
        let results = Results()
        DispatchQueue.concurrentPerform(iterations: 8) { _ in
            results.append(Result { try cache.pipeline(for: key) })
        }
        let observed = try results.values.map { try $0.get() }
        XCTAssertEqual(observed.count, 8)
        XCTAssertEqual(observed.filter { !$0.reused }.count, 1)
        XCTAssertTrue(observed.allSatisfy { $0.pipeline === observed.first?.pipeline })
    }
}
