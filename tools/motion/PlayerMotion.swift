import Metal

final class PlayerMotion {
    struct Result {
        let texture: MTLTexture
        let cut: MTLBuffer
    }

    private struct Workspace {
        let lumaA: MTLTexture
        let lumaB: MTLTexture
        let colorA: MTLTexture
        let colorB: MTLTexture
        let output: MTLTexture
        let levels: BlockFlow.BidirectionalLevels
    }

    private let device: MTLDevice
    private let flow: BlockFlow
    private let scene: MTLComputePipelineState
    private let warp: MTLComputePipelineState
    private var cached: Workspace?

    init(device: MTLDevice, library: MTLLibrary) throws {
        guard let classify = library.makeFunction(name: "wex_color_scene"),
              let color = library.makeFunction(name: "wex_color_interpolate") else {
            throw MotionFailure("Missing color Motion Engine functions")
        }
        self.device = device
        flow = try BlockFlow(device: device, library: library)
        scene = try device.makeComputePipelineState(function: classify)
        warp = try device.makeComputePipelineState(function: color)
        guard scene.maxTotalThreadsPerThreadgroup >= 32, warp.maxTotalThreadsPerThreadgroup >= 32 else {
            throw MotionFailure("Color Motion Engine requires 32 threads per group")
        }
    }

    private func workspace(width: Int, height: Int) throws -> Workspace {
        if let cached, cached.output.width == width, cached.output.height == height { return cached }
        func texture(_ format: MTLPixelFormat, _ usage: MTLTextureUsage) throws -> MTLTexture {
            let descriptor = MTLTextureDescriptor.texture2DDescriptor(
                pixelFormat: format, width: width, height: height, mipmapped: false
            )
            descriptor.storageMode = .private
            descriptor.usage = usage
            guard let result = device.makeTexture(descriptor: descriptor) else {
                throw MotionFailure("Could not allocate color Motion Engine texture")
            }
            return result
        }

        let a = try texture(.r8Unorm, .shaderRead)
        let b = try texture(.r8Unorm, .shaderRead)
        let result = try Workspace(lumaA: a, lumaB: b,
                                   colorA: texture(.bgra8Unorm, [.renderTarget, .shaderRead]),
                                   colorB: texture(.bgra8Unorm, [.renderTarget, .shaderRead]),
                                   output: texture(.bgra8Unorm, [.shaderWrite, .shaderRead]),
                                   levels: flow.makeBidirectional(source: a, target: b, count: 3))
        cached = result
        return result
    }

    // The caller dispatches all invocations on the same MTLCommandQueue.
    // Default tracked textures order reuse across submissions. A per-command
    // cut buffer belongs to the presentation callback for that drawable.
    func encode(
        first: MTLTexture, second: MTLTexture, in command: MTLCommandBuffer,
        convert: (MTLTexture, MTLTexture) throws -> Void
    ) throws -> Result {
        let w = first.width, h = first.height
        guard w == second.width, h == second.height, w <= 1920, h <= 1080,
              first.pixelFormat == .r8Unorm, second.pixelFormat == .r8Unorm else {
            throw MotionFailure("Color frame generation requires two equal-size NV12 frames up to 1080p")
        }
        let pair = try workspace(width: w, height: h)
        guard let copy = command.makeBlitCommandEncoder() else {
            throw MotionFailure("Could not encode luma copies")
        }
        let size = MTLSize(width: w, height: h, depth: 1)
        for (source, target) in [(first, pair.lumaA), (second, pair.lumaB)] {
            copy.copy(from: source, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
                      sourceSize: size, to: target, destinationSlice: 0, destinationLevel: 0,
                      destinationOrigin: MTLOrigin())
        }
        copy.endEncoding()
        try convert(pair.colorA, pair.colorB)
        try flow.encode(pair.levels, in: command)

        guard let cut = device.makeBuffer(length: MemoryLayout<UInt32>.size, options: .storageModeShared) else {
            throw MotionFailure("Could not allocate scene-cut readout")
        }
        cut.contents().storeBytes(of: UInt32.max, as: UInt32.self)
        let textures = [pair.colorA, pair.colorB, pair.levels.forward[0].field, pair.levels.reverse[0].field]
        guard let classification = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not classify scene cut")
        }
        classification.setComputePipelineState(scene)
        classification.setBuffer(cut, offset: 0, index: 0)
        for (index, texture) in textures.enumerated() { classification.setTexture(texture, index: index) }
        classification.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1),
                                            threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1))
        classification.endEncoding()

        guard let synthesize = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not encode color interpolation")
        }
        synthesize.setComputePipelineState(warp)
        synthesize.setBuffer(cut, offset: 0, index: 0)
        for (index, texture) in textures.enumerated() { synthesize.setTexture(texture, index: index) }
        synthesize.setTexture(pair.output, index: 4)
        synthesize.dispatchThreadgroups(MTLSize(width: (w + 7) / 8, height: (h + 3) / 4, depth: 1),
                                        threadsPerThreadgroup: MTLSize(width: 8, height: 4, depth: 1))
        synthesize.endEncoding()
        return Result(texture: pair.output, cut: cut)
    }
}
