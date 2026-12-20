import Metal

/// Replays CPU-recorded RGBA8 draws through a conventional Metal render encoder.
/// Each command draws the prepared shader's three-vertex primitive in a clipped rectangle.
/// The tint buffer is retained by the list and each encoded command buffer. Its contents
/// are live at execution time and must remain stable until the GPU completes.
public struct WexRenderCommandList {
    public enum Failure: Error, Equatable {
        case invalidCapacity, invalidSlot, invalidRange, invalidScissor
        case wrongDevice, incompatiblePipeline, invalidTint, emptyRange
        case noCommandBuffer, noRenderEncoder
    }

    private struct Draw {
        let pipeline: AscensionRenderPSO.Prepared
        let tintIndex: Int
        let tintBuffer: MTLBuffer
        let tintOffset: Int
        let scissor: MTLScissorRect
    }

    /// Portable offset alignment for the constant tint buffer, including Metal Mac2.
    public static let tintOffsetAlignment = 32

    private let device: MTLDevice
    private var slots: [Draw?]
    public var capacity: Int { slots.count }

    public init(device: MTLDevice, capacity: Int) throws {
        guard (1...1024).contains(capacity) else { throw Failure.invalidCapacity }
        self.device = device
        self.slots = Array(repeating: nil, count: capacity)
    }

    public mutating func record(at slot: Int, pipeline: AscensionRenderPSO.Prepared,
                                tintBuffer: MTLBuffer, tintOffset: Int = 0,
                                scissor: MTLScissorRect) throws {
        guard slots.indices.contains(slot) else { throw Failure.invalidSlot }
        guard pipeline.state.device === device, tintBuffer.device === device else { throw Failure.wrongDevice }
        guard case let .rgba(_, _, tintIndex) = pipeline.target else { throw Failure.incompatiblePipeline }
        let size = MemoryLayout<SIMD4<Float>>.stride
        guard tintOffset >= 0, tintOffset.isMultiple(of: Self.tintOffsetAlignment),
              tintBuffer.length >= size, tintOffset <= tintBuffer.length - size,
              tintBuffer.hazardTrackingMode != .untracked else { throw Failure.invalidTint }
        guard scissor.x >= 0, scissor.y >= 0, scissor.width > 0, scissor.height > 0 else {
            throw Failure.invalidScissor
        }
        slots[slot] = Draw(pipeline: pipeline, tintIndex: tintIndex, tintBuffer: tintBuffer,
                           tintOffset: tintOffset, scissor: scissor)
    }

    public mutating func reset(_ range: Range<Int>) throws {
        try validate(range)
        for slot in range { slots[slot] = nil }
    }

    private func validate(_ range: Range<Int>) throws {
        guard !range.isEmpty, range.lowerBound >= 0, range.upperBound <= capacity else {
            throw Failure.invalidRange
        }
    }

    /// Encodes the selected recorded slots in index order. The result is uncommitted
    /// so callers can append readbacks or other passes before submission.
    /// Clearing the whole target is part of each replay.
    public func encode(_ range: Range<Int>, on queue: MTLCommandQueue,
                       rendering texture: MTLTexture) throws -> MTLCommandBuffer {
        try validate(range)
        guard queue.device === device, texture.device === device else { throw Failure.wrongDevice }
        let draws = slots[range].compactMap { $0 }
        guard let first = draws.first else { throw Failure.emptyRange }
        guard texture.hazardTrackingMode != .untracked else { throw AscensionRenderPSO.Failure.attachmentMismatch }
        for draw in draws {
            let rect = draw.scissor
            guard rect.width <= texture.width, rect.height <= texture.height,
                  rect.x <= texture.width - rect.width, rect.y <= texture.height - rect.height else {
                throw Failure.invalidScissor
            }
        }
        let pass = try first.pipeline.pass(rendering: texture)
        guard let command = queue.makeCommandBuffer() else { throw Failure.noCommandBuffer }
        guard let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { throw Failure.noRenderEncoder }
        for draw in draws {
            encoder.setRenderPipelineState(draw.pipeline.state)
            encoder.setFragmentBuffer(draw.tintBuffer, offset: draw.tintOffset, index: draw.tintIndex)
            encoder.setScissorRect(draw.scissor)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        }
        encoder.endEncoding()
        command.addCompletedHandler { _ in
            withExtendedLifetime((draws, texture)) {}
        }
        return command
    }
}
