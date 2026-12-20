import Metal

/// CPU-recorded, independent compute commands sharing a single pipeline and slots.
/// Index zero is either a writable output buffer or a read-only argument buffer
/// with all indirect write targets declared. Additional indirect read targets are outside this API.
/// The declared binding span is validated against the allocation. Kernel layout and memory
/// access behavior remain the caller's responsibility.
/// The caller also selects grid and group dimensions satisfying pipeline-specific requirements,
/// including fixed group size, the execution width and the accessible resource ranges.
/// No command may read or write another command's write range, including indirect resources.
public struct ComputeCommandList {
    public enum Transport: String {
        case translated, native

        public func checkAllocation(on device: MTLDevice, capacity: Int) throws {
            try ComputeCommandList.checkCapacity(capacity)
            if self == .native {
                _ = try ComputeCommandList.allocateNative(on: device, capacity: capacity)
            }
        }
    }

    public enum Failure: Error, Equatable {
        case invalidCapacity, invalidIndex, invalidGrid, invalidBinding, wrongDevice
        case invalidThreadgroup, emptyList, nativeAllocationUnavailable, nativePipelineRequired
        case noArgumentBuffer, noCommandBuffer, noEncoder
    }

    private struct Command {
        let grid: MTLSize
        let buffer: MTLBuffer
        let offset: Int
        let indirectWrites: [MTLBuffer]
    }

    private let device: MTLDevice
    private var slots: [Command?]
    public var capacity: Int { slots.count }

    public init(device: MTLDevice, capacity: Int) throws {
        try Self.checkCapacity(capacity)
        self.device = device
        slots = Array(repeating: nil, count: capacity)
    }

    private static func checkCapacity(_ capacity: Int) throws {
        guard (1...1024).contains(capacity) else { throw Failure.invalidCapacity }
    }

    private static func allocateNative(on device: MTLDevice, capacity: Int) throws -> MTLIndirectCommandBuffer {
        let descriptor = MTLIndirectCommandBufferDescriptor()
        descriptor.commandTypes = .concurrentDispatch
        descriptor.inheritPipelineState = true
        descriptor.inheritBuffers = false
        descriptor.maxKernelBufferBindCount = 1
        guard let commands = device.makeIndirectCommandBuffer(descriptor: descriptor,
                maxCommandCount: capacity, options: []), commands.size >= capacity else {
            throw Failure.nativeAllocationUnavailable
        }
        return commands
    }

    public mutating func record(at index: Int, threadgroups: MTLSize, buffer: MTLBuffer,
                                offset: Int = 0, bindingBytes: Int,
                                indirectWrites: [MTLBuffer] = []) throws {
        guard slots.indices.contains(index) else { throw Failure.invalidIndex }
        guard [threadgroups.width, threadgroups.height, threadgroups.depth].allSatisfy({
            $0 > 0 && UInt32(exactly: $0) != nil
        }) else { throw Failure.invalidGrid }
        guard buffer.device.registryID == device.registryID,
              indirectWrites.allSatisfy({ $0.device.registryID == device.registryID }) else {
            throw Failure.wrongDevice
        }
        guard bindingBytes > 0, bindingBytes <= buffer.length,
              offset >= 0, offset.isMultiple(of: MemoryLayout<UInt32>.alignment),
              offset <= buffer.length - bindingBytes else { throw Failure.invalidBinding }
        slots[index] = Command(grid: threadgroups, buffer: buffer, offset: offset, indirectWrites: indirectWrites)
    }

    public mutating func reset(_ range: Range<Int>) throws {
        guard range.lowerBound >= 0, range.upperBound <= slots.count else { throw Failure.invalidIndex }
        for index in range { slots[index] = nil }
    }

    /// Returns an encoded, uncommitted command buffer retaining its snapshot until completion.
    public func encode(queue: MTLCommandQueue, pipeline: MTLComputePipelineState,
                       threadsPerThreadgroup group: MTLSize, via transport: Transport) throws -> MTLCommandBuffer {
        guard queue.device.registryID == device.registryID,
              pipeline.device.registryID == device.registryID else { throw Failure.wrongDevice }
        let maximum = device.maxThreadsPerThreadgroup
        let budget = pipeline.maxTotalThreadsPerThreadgroup
        guard group.width > 0, group.height > 0, group.depth > 0,
              group.width <= maximum.width, group.height <= maximum.height, group.depth <= maximum.depth,
              group.width <= budget / group.height / group.depth else { throw Failure.invalidThreadgroup }
        let jobs = slots.compactMap { $0 }
        guard !jobs.isEmpty else { throw Failure.emptyList }

        let argumentBuffer: MTLBuffer?
        let indirectCommands: MTLIndirectCommandBuffer?
        switch transport {
        case .translated:
            let words = jobs.flatMap { [UInt32($0.grid.width), UInt32($0.grid.height), UInt32($0.grid.depth)] }
            guard let buffer = words.withUnsafeBytes({ bytes in
                bytes.baseAddress.flatMap { address in
                    device.makeBuffer(bytes: address, length: bytes.count, options: .storageModeShared)
                }
            }) else { throw Failure.noArgumentBuffer }
            argumentBuffer = buffer
            indirectCommands = nil
        case .native:
            guard pipeline.supportIndirectCommandBuffers else { throw Failure.nativePipelineRequired }
            let commands = try Self.allocateNative(on: device, capacity: jobs.count)
            for (index, job) in jobs.enumerated() {
                let entry = commands.indirectComputeCommandAt(index)
                entry.setKernelBuffer(job.buffer, offset: job.offset, at: 0)
                entry.concurrentDispatchThreadgroups(job.grid, threadsPerThreadgroup: group)
            }
            indirectCommands = commands
            argumentBuffer = nil
        }
        guard let command = queue.makeCommandBuffer() else { throw Failure.noCommandBuffer }
        guard let encoder = command.makeComputeCommandEncoder() else { throw Failure.noEncoder }
        encoder.setComputePipelineState(pipeline)
        for (index, job) in jobs.enumerated() {
            for resource in job.indirectWrites { encoder.useResource(resource, usage: .write) }
            if let argumentBuffer {
                encoder.setBuffer(job.buffer, offset: job.offset, index: 0)
                encoder.dispatchThreadgroups(indirectBuffer: argumentBuffer,
                    indirectBufferOffset: index * 3 * MemoryLayout<UInt32>.stride, threadsPerThreadgroup: group)
            } else {
                encoder.useResource(job.buffer, usage: job.indirectWrites.isEmpty ? .write : .read)
            }
        }
        if let indirectCommands { encoder.executeCommandsInBuffer(indirectCommands, range: 0..<jobs.count) }
        encoder.endEncoding()
        command.addCompletedHandler { _ in
            withExtendedLifetime((jobs, argumentBuffer, indirectCommands)) {}
        }
        return command
    }
}
