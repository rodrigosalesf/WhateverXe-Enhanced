import Dispatch
import Foundation
import Metal

/// CPU-encoded native Metal compute commands. All active slots share the inherited pipeline.
/// Each command binds one writable buffer at shader index zero; callers guarantee the shader's layout and ranges.
/// Commands must stay within their declared output byte ranges. The runtime rejects intersecting
/// ranges of the same buffer within one submission. The caller must exclude aliasing between
/// distinct Metal resources or concurrent work outside this ICB.
public final class NativeComputeICB {
    public enum Failure: Error, Equatable {
        case invalidCapacity, invalidRange, invalidSlot, invalidGrid, invalidGroup
        case invalidBinding, overlappingBindings, wrongDevice, allocationUnavailable, pipelineUnsupported
        case emptyRange, noCommandBuffer, noEncoder
        case timedOut, unavailableAfterTimeout, execution(String)

        public var phase: String {
            switch self {
            case .allocationUnavailable: return "allocation"
            case .pipelineUnsupported: return "pipeline"
            case .noCommandBuffer, .noEncoder: return "submission"
            case .timedOut, .unavailableAfterTimeout, .execution: return "completion"
            default: return "validation"
            }
        }
    }

    private struct Slot {
        let buffer: MTLBuffer
        let group: MTLSize
        let bytes: Range<Int>
    }

    private let device: MTLDevice
    private let commands: MTLIndirectCommandBuffer
    private let mutex = NSLock()
    private var slots: [Slot?]
    private var timedOut = false
    public let capacity: Int

    public init(device: MTLDevice, capacity: Int) throws {
        try Self.validateCapacity(capacity)
        let descriptor = MTLIndirectCommandBufferDescriptor()
        descriptor.commandTypes = .concurrentDispatch
        descriptor.inheritPipelineState = true
        descriptor.inheritBuffers = false
        descriptor.maxKernelBufferBindCount = 1
        guard let allocation = device.makeIndirectCommandBuffer(descriptor: descriptor,
            maxCommandCount: capacity, options: []), allocation.size >= capacity else {
            throw Failure.allocationUnavailable
        }
        allocation.reset(0..<capacity)
        self.device = device
        commands = allocation
        slots = Array(repeating: nil, count: capacity)
        self.capacity = capacity
    }

    static func validateCapacity(_ capacity: Int) throws {
        guard (1...1024).contains(capacity) else { throw Failure.invalidCapacity }
    }

    static func validateRange(_ range: Range<Int>, capacity: Int) throws {
        guard !range.isEmpty, range.lowerBound >= 0, range.upperBound <= capacity else {
            throw Failure.invalidRange
        }
    }

    static func validateGrid(_ dimensions: MTLSize) throws {
        guard [dimensions.width, dimensions.height, dimensions.depth].allSatisfy({
            $0 > 0 && UInt32(exactly: $0) != nil
        }) else { throw Failure.invalidGrid }
    }

    static func validateBinding(length: Int, offset: Int, bytes: Int) throws {
        guard bytes > 0, bytes <= length, offset >= 0,
              offset.isMultiple(of: MemoryLayout<UInt32>.alignment),
              offset <= length - bytes else { throw Failure.invalidBinding }
    }

    static func validateGroup(_ group: MTLSize, limit: MTLSize, total: Int) throws {
        guard group.width > 0, group.height > 0, group.depth > 0,
              group.width <= limit.width, group.height <= limit.height, group.depth <= limit.depth,
              group.width <= total / group.height / group.depth else { throw Failure.invalidGroup }
    }

    static func validateDisjointBindings(_ ranges: [Range<Int>]) throws {
        let ordered = ranges.sorted { $0.lowerBound < $1.lowerBound }
        for (previous, next) in zip(ordered, ordered.dropFirst()) {
            guard previous.upperBound <= next.lowerBound else { throw Failure.overlappingBindings }
        }
    }

    /// Re-recording a slot resets the previous native command and replaces the retained buffer.
    public func record(at index: Int, grid: MTLSize, group: MTLSize, output: MTLBuffer,
                       offset: Int = 0, bindingBytes: Int) throws {
        mutex.lock()
        defer { mutex.unlock() }
        guard !timedOut else { throw Failure.unavailableAfterTimeout }
        guard slots.indices.contains(index) else { throw Failure.invalidSlot }
        guard output.device.registryID == device.registryID else { throw Failure.wrongDevice }
        try Self.validateBinding(length: output.length, offset: offset, bytes: bindingBytes)
        try Self.validateGrid(grid)
        try Self.validateGroup(group, limit: device.maxThreadsPerThreadgroup, total: Int.max)
        commands.reset(index..<(index + 1))
        let command = commands.indirectComputeCommandAt(index)
        command.setKernelBuffer(output, offset: offset, at: 0)
        command.concurrentDispatchThreadgroups(grid, threadsPerThreadgroup: group)
        slots[index] = Slot(buffer: output, group: group, bytes: offset..<(offset + bindingBytes))
    }

    public func reset(_ range: Range<Int>) throws {
        mutex.lock()
        defer { mutex.unlock() }
        guard !timedOut else { throw Failure.unavailableAfterTimeout }
        try Self.validateRange(range, capacity: capacity)
        commands.reset(range)
        for index in range { slots[index] = nil }
    }

    /// Performs a native submission and waits for its terminal status.
    /// A timeout quarantines this ICB. Its allocation and bindings stay retained until completion.
    public func execute(_ range: Range<Int>, on queue: MTLCommandQueue,
                        pipeline prepared: ComputePSO.Prepared) throws {
        let pipeline = prepared.pipeline
        mutex.lock()
        defer { mutex.unlock() }
        guard !timedOut else { throw Failure.unavailableAfterTimeout }
        try Self.validateRange(range, capacity: capacity)
        guard queue.device.registryID == device.registryID,
              pipeline.device.registryID == device.registryID else { throw Failure.wrongDevice }
        guard pipeline.supportIndirectCommandBuffers, prepared.output == .flat(bufferIndex: 0) else {
            throw Failure.pipelineUnsupported
        }
        let live = slots[range].compactMap { $0 }
        guard !live.isEmpty else { throw Failure.emptyRange }
        for slot in live {
            guard slot.group.width == prepared.groupWidth, slot.group.height == 1, slot.group.depth == 1 else {
                throw Failure.invalidGroup
            }
            guard slot.bytes.lowerBound.isMultiple(of: prepared.elementAlignment),
                  slot.bytes.count >= prepared.elementStride else { throw Failure.invalidBinding }
        }
        let byBuffer = Dictionary(grouping: live, by: { ObjectIdentifier($0.buffer as AnyObject) })
        for bindings in byBuffer.values { try Self.validateDisjointBindings(bindings.map(\.bytes)) }
        guard let command = queue.makeCommandBuffer() else { throw Failure.noCommandBuffer }
        guard let encoder = command.makeComputeCommandEncoder() else { throw Failure.noEncoder }
        encoder.setComputePipelineState(pipeline)
        for bindings in byBuffer.values { encoder.useResource(bindings[0].buffer, usage: prepared.outputUsage) }
        encoder.executeCommandsInBuffer(commands, range: range)
        encoder.endEncoding()
        let complete = DispatchSemaphore(value: 0)
        let allocation = commands
        command.addCompletedHandler { _ in
            withExtendedLifetime((allocation, live)) {}
            complete.signal()
        }
        command.commit()
        guard complete.wait(timeout: .now() + 15) == .success else {
            timedOut = true
            throw Failure.timedOut
        }
        guard command.status == .completed else {
            throw Failure.execution(command.error.map(String.init(describing:)) ?? "status=\(command.status.rawValue)")
        }
    }
}
