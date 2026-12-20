import Metal

final class BlockFlow {
    enum Encoding: String {
        case separate, batched
    }

    fileprivate enum Dispatch {
        case downsample(input: MTLTexture, output: MTLTexture)
        case match(level: Level, parent: MTLTexture?)
    }

    struct Level {
        let source: MTLTexture
        let target: MTLTexture
        let field: MTLTexture

        fileprivate init(source: MTLTexture, target: MTLTexture, field: MTLTexture) {
            self.source = source
            self.target = target
            self.field = field
        }
    }

    let encoding: Encoding
    private let device: MTLDevice
    private let downsample: MTLComputePipelineState
    private let match: MTLComputePipelineState
    private let interpolate: MTLComputePipelineState

    init(device: MTLDevice, library: MTLLibrary, encoding: Encoding = .separate) throws {
        guard let half = library.makeFunction(name: "wex_flow_half"),
              let blocks = library.makeFunction(name: "wex_flow_match"),
              let warp = library.makeFunction(name: "wex_flow_interpolate") else {
            throw MotionFailure("Missing Metal flow kernels")
        }
        self.device = device
        self.encoding = encoding
        downsample = try device.makeComputePipelineState(function: half)
        match = try device.makeComputePipelineState(function: blocks)
        interpolate = try device.makeComputePipelineState(function: warp)
        guard match.maxTotalThreadsPerThreadgroup >= 32 else {
            throw MotionFailure("Block flow requires 32 threads per threadgroup")
        }
    }

    private func make(_ width: Int, _ height: Int, _ format: MTLPixelFormat, cpuReadable: Bool = false) throws -> MTLTexture {
        let descriptor = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: format, width: width, height: height, mipmapped: false
        )
        descriptor.storageMode = cpuReadable ? (device.hasUnifiedMemory ? .shared : .managed) : .private
        descriptor.usage = [.shaderRead, .shaderWrite]
        guard let texture = device.makeTexture(descriptor: descriptor) else {
            throw MotionFailure("Could not allocate a flow texture")
        }
        return texture
    }

    private func field(for image: MTLTexture, cpuReadable: Bool) throws -> MTLTexture {
        try make((image.width + 7) / 8, (image.height + 7) / 8, .rgba32Float, cpuReadable: cpuReadable)
    }

    // Allocate once per resolution. Each invocation needs its own writable
    // levels until the command buffer completes. Flow is source -> target.
    func makeLevels(source: MTLTexture, target: MTLTexture, count: Int) throws -> [Level] {
        func valid(_ texture: MTLTexture) -> Bool {
            texture.device === device && texture.textureType == .type2D
                && [.r8Unorm, .r16Unorm].contains(texture.pixelFormat)
                && texture.usage.contains(.shaderRead)
        }
        guard valid(source), valid(target), source.pixelFormat == target.pixelFormat,
              source.width == target.width,
              source.height == target.height, (1...4).contains(count) else {
            throw MotionFailure("Invalid block flow inputs")
        }
        var levels: [Level] = []
        var a = source
        var b = target
        for index in 0..<count {
            let field = try field(for: a, cpuReadable: index == 0)
            levels.append(Level(source: a, target: b, field: field))
            if index + 1 < count {
                a = try make((a.width + 1) / 2, (a.height + 1) / 2, a.pixelFormat)
                b = try make((b.width + 1) / 2, (b.height + 1) / 2, b.pixelFormat)
            }
        }
        return levels
    }

    struct BidirectionalLevels {
        let forward: [Level]
        let reverse: [Level]

        fileprivate let stages: [[Dispatch]]

        fileprivate init(forward: [Level], reverse: [Level]) {
            self.forward = forward
            self.reverse = reverse
            stages = BlockFlow.pyramidStages(forward) + BlockFlow.matchStages(forward) + BlockFlow.matchStages(reverse)
        }
    }

    func makeBidirectional(source: MTLTexture, target: MTLTexture, count: Int) throws -> BidirectionalLevels {
        let forward = try makeLevels(source: source, target: target, count: count)
        let reverse = try forward.enumerated().map { index, level in
            try Level(source: level.target, target: level.source,
                      field: field(for: level.target, cpuReadable: index == 0))
        }
        return BidirectionalLevels(forward: forward, reverse: reverse)
    }

    func encode(_ levels: [Level], in command: MTLCommandBuffer) throws {
        try encode(Self.pyramidStages(levels) + Self.matchStages(levels), in: command)
    }

    func encode(_ levels: BidirectionalLevels, in command: MTLCommandBuffer) throws {
        try encode(levels.stages, in: command)
    }

    private static func pyramidStages(_ levels: [Level]) -> [[Dispatch]] {
        levels.indices.dropFirst().map { index in
            let previous = levels[index - 1]
            let next = levels[index]
            return [
                .downsample(input: previous.source, output: next.source),
                .downsample(input: previous.target, output: next.target),
            ]
        }
    }

    private static func matchStages(_ levels: [Level]) -> [[Dispatch]] {
        levels.indices.reversed().map { index in
            let parent = index + 1 < levels.count ? levels[index + 1].field : nil
            return [.match(level: levels[index], parent: parent)]
        }
    }

    private func encode(_ stages: [[Dispatch]], in command: MTLCommandBuffer) throws {
        guard command.device === device else {
            throw MotionFailure("Block flow command buffer belongs to another Metal device")
        }
        guard !stages.isEmpty else { return }
        switch encoding {
        case .separate:
            for step in stages.joined() {
                guard let encoder = command.makeComputeCommandEncoder() else {
                    throw MotionFailure("Could not encode block flow dispatch")
                }
                dispatch(step, with: encoder)
                encoder.endEncoding()
            }
        case .batched:
            guard let encoder = command.makeComputeCommandEncoder() else {
                throw MotionFailure("Could not encode batched block flow")
            }
            encoder.label = "WEX Motion block flow"
            for (index, stage) in stages.enumerated() {
                // Each pyramid pair writes two disjoint textures. Later stages
                // read the previous luma level or their parent motion field.
                if index != 0 { encoder.memoryBarrier(scope: .textures) }
                for step in stage { dispatch(step, with: encoder) }
            }
            encoder.endEncoding()
        }
    }

    private func dispatch(_ step: Dispatch, with encoder: MTLComputeCommandEncoder) {
        switch step {
        case let .downsample(input, output):
            encoder.setComputePipelineState(downsample)
            encoder.setTexture(input, index: 0)
            encoder.setTexture(output, index: 1)
            encoder.dispatchThreadgroups(
                MTLSize(width: (output.width + 7) / 8, height: (output.height + 3) / 4, depth: 1),
                threadsPerThreadgroup: MTLSize(width: 8, height: 4, depth: 1)
            )
        case let .match(level, parent):
            var hasParent: UInt32 = parent == nil ? 0 : 1
            encoder.setComputePipelineState(match)
            encoder.setTexture(level.source, index: 0)
            encoder.setTexture(level.target, index: 1)
            encoder.setTexture(parent ?? level.source, index: 2)
            encoder.setTexture(level.field, index: 3)
            encoder.setBytes(&hasParent, length: MemoryLayout<UInt32>.size, index: 0)
            encoder.dispatchThreadgroups(
                MTLSize(width: level.field.width, height: level.field.height, depth: 1),
                threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1)
            )
        }
    }

    func encodeInterpolation(
        forward: Level, reverse: Level, output: MTLTexture, time: Float,
        cut: Bool, in command: MTLCommandBuffer
    ) throws {
        guard (0...1).contains(time), forward.source === reverse.target, forward.target === reverse.source,
              output !== forward.source, output !== forward.target, output.device === device,
              output.textureType == .type2D, output.pixelFormat == forward.source.pixelFormat,
              output.width == forward.source.width, output.height == forward.source.height,
              output.usage.contains(.shaderWrite) else {
            throw MotionFailure("Invalid flow interpolation resources or time")
        }
        guard let encoder = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not encode flow interpolation")
        }
        var fraction = time
        var sceneCut: UInt32 = cut ? 1 : 0
        var p010: UInt32 = output.pixelFormat == .r16Unorm ? 1 : 0
        encoder.setComputePipelineState(interpolate)
        encoder.setTexture(forward.source, index: 0)
        encoder.setTexture(forward.target, index: 1)
        encoder.setTexture(forward.field, index: 2)
        encoder.setTexture(reverse.field, index: 3)
        encoder.setTexture(output, index: 4)
        encoder.setBytes(&fraction, length: MemoryLayout<Float>.size, index: 0)
        encoder.setBytes(&sceneCut, length: MemoryLayout<UInt32>.size, index: 1)
        encoder.setBytes(&p010, length: MemoryLayout<UInt32>.size, index: 2)
        encoder.dispatchThreadgroups(
            MTLSize(width: (output.width + 7) / 8, height: (output.height + 3) / 4, depth: 1),
            threadsPerThreadgroup: MTLSize(width: 8, height: 4, depth: 1)
        )
        encoder.endEncoding()
    }
}
