import Foundation
import Metal

/// An in-process cache of compute pipeline objects scoped to one immutable Metal library.
/// For a different compiled library or Metal device, construct a separate cache.
public final class ComputePipelineCache: @unchecked Sendable {
    public struct UInt32Constant: Hashable, Sendable {
        public let index: Int
        public let value: UInt32

        public init(index: Int, value: UInt32) {
            self.index = index
            self.value = value
        }
    }

    public struct Request: Hashable, Sendable {
        public let function: String
        public let constants: [UInt32Constant]
        public let usesIndirectCommands: Bool

        public init(function: String, constants: [UInt32Constant] = [], usesIndirectCommands: Bool = false) throws {
            let normalized = constants.sorted { $0.index < $1.index }
            guard !function.isEmpty, normalized.allSatisfy({ UInt32(exactly: $0.index) != nil }),
                  Set(normalized.map(\.index)).count == normalized.count else { throw Failure.invalidRequest }
            self.function = function
            self.constants = normalized
            self.usesIndirectCommands = usesIndirectCommands
        }
    }

    public enum Failure: Error, Equatable {
        case invalidCapacity, invalidRequest, libraryDeviceMismatch
        case functionMissing, notComputeFunction, constantMismatch(index: Int)
        case indirectCommandsUnavailable
    }

    public struct Lookup {
        public let pipeline: MTLComputePipelineState
        public let reused: Bool
    }

    public let capacity: Int
    private let device: MTLDevice
    private let library: MTLLibrary
    private let lock = NSLock()
    private var entries: [Request: MTLComputePipelineState] = [:]
    private var recency: [Request] = []

    public init(device: MTLDevice, library: MTLLibrary, capacity: Int = 16) throws {
        guard (1...256).contains(capacity) else { throw Failure.invalidCapacity }
        guard device === library.device else { throw Failure.libraryDeviceMismatch }
        self.device = device
        self.library = library
        self.capacity = capacity
    }

    /// Builds one state per key under the cache lock. Unrelated misses on this cache are serialized.
    public func pipeline(for request: Request) throws -> Lookup {
        try lock.withLock {
            if let previous = entries[request], let index = recency.firstIndex(of: request) {
                recency.remove(at: index)
                recency.append(request)
                return Lookup(pipeline: previous, reused: true)
            }
            let pipeline = try buildUncached(request)
            if recency.count == capacity {
                entries.removeValue(forKey: recency.removeFirst())
            }
            entries[request] = pipeline
            recency.append(request)
            return Lookup(pipeline: pipeline, reused: false)
        }
    }

    /// Removes retained states after any in-progress cache fill. Existing client references remain valid.
    public func invalidateAll() {
        lock.withLock {
            entries.removeAll(keepingCapacity: true)
            recency.removeAll(keepingCapacity: true)
        }
    }

    /// Builds with the same validation as a cache miss, for callers who need an uncached state.
    public func buildUncached(_ request: Request) throws -> MTLComputePipelineState {
        guard let base = library.makeFunction(name: request.function) else { throw Failure.functionMissing }
        guard base.functionType == .kernel else { throw Failure.notComputeFunction }
        let declared = base.functionConstantsDictionary.values
        let values = MTLFunctionConstantValues()
        for constant in request.constants {
            guard declared.contains(where: { $0.index == constant.index && $0.type == .uint }) else {
                throw Failure.constantMismatch(index: constant.index)
            }
            var value = constant.value
            values.setConstantValue(&value, type: .uint, index: constant.index)
        }
        // Always use the specialization entry point for a function that declares constants.
        // Metal validates any required values missing from the request.
        let function = declared.isEmpty ? base : try library.makeFunction(name: request.function, constantValues: values)
        let descriptor = MTLComputePipelineDescriptor()
        descriptor.computeFunction = function
        descriptor.supportIndirectCommandBuffers = request.usesIndirectCommands
        let pipeline = try device.makeComputePipelineState(descriptor: descriptor, options: [], reflection: nil)
        if request.usesIndirectCommands && !pipeline.supportIndirectCommandBuffers {
            throw Failure.indirectCommandsUnavailable
        }
        return pipeline
    }
}
