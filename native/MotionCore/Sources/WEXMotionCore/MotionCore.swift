import Metal
#if WEX_GRAPHICS
import WEXGraphics
#endif

public final class MotionCore {
    public struct Result {
        public let texture: MTLTexture
        public let cut: MTLBuffer
    }

    private struct Workspace {
        let lumaA: MTLTexture
        let lumaB: MTLTexture
        let colorA: MTLTexture
        let colorB: MTLTexture
        let output: MTLTexture
        let levels: BlockFlow.BidirectionalLevels
        let scale: Int
    }

    private let device: MTLDevice
    private let flow: BlockFlow
    private let scene: MTLComputePipelineState
    private let warp: MTLComputePipelineState
    private let prepareLuma: MTLComputePipelineState
    private var cached: Workspace?
#if WEX_GRAPHICS
    private var graphics: GraphicsEngine?
    private var rented: [TextureLease] = []
#endif

    public init(device: MTLDevice, library: MTLLibrary) throws {
        guard let classify = library.makeFunction(name: "wex_color_scene"),
              let color = library.makeFunction(name: "wex_color_interpolate"),
              let luma = library.makeFunction(name: "wex_prepare_motion_luma") else {
            throw MotionFailure("Missing color Motion Engine functions")
        }
        self.device = device
        flow = try BlockFlow(device: device, library: library)
        scene = try device.makeComputePipelineState(function: classify)
        warp = try device.makeComputePipelineState(function: color)
        prepareLuma = try device.makeComputePipelineState(function: luma)
        guard scene.maxTotalThreadsPerThreadgroup >= 32, warp.maxTotalThreadsPerThreadgroup >= 32 else {
            throw MotionFailure("Color Motion Engine requires 32 threads per group")
        }
    }

#if WEX_GRAPHICS
    /// Opt-in engine-owned texture graph. Direct Metal stays the default.
    /// Caller must encode on `graphics.queue`; one graph may be in flight.
    public init(device: MTLDevice, library: MTLLibrary, graphics: GraphicsEngine) throws {
        self.graphics = graphics
        guard let classify = library.makeFunction(name: "wex_color_scene"),
              let color = library.makeFunction(name: "wex_color_interpolate"),
              let luma = library.makeFunction(name: "wex_prepare_motion_luma") else {
            throw MotionFailure("Missing color Motion Engine functions")
        }
        self.device = device
        flow = try BlockFlow(device: device, library: library)
        scene = try device.makeComputePipelineState(function: classify)
        warp = try device.makeComputePipelineState(function: color)
        prepareLuma = try device.makeComputePipelineState(function: luma)
        guard scene.maxTotalThreadsPerThreadgroup >= 32, warp.maxTotalThreadsPerThreadgroup >= 32 else {
            throw MotionFailure("Color Motion Engine requires 32 threads per group")
        }
    }

    private func pooledWorkspace(width: Int, height: Int, scale: Int, highPrecision: Bool,
                                 graphics: GraphicsEngine) throws -> Workspace {
        let colorFormat: MTLPixelFormat = highPrecision ? .rgba16Float : .bgra8Unorm
        let lumaFormat: MTLPixelFormat = highPrecision ? .r16Unorm : .r8Unorm
        if let cached, cached.output.pixelFormat == colorFormat, cached.output.width == width,
           cached.output.height == height, cached.scale == scale { return cached }
        guard rented.isEmpty else { throw MotionFailure("Previous pooled Motion graph is still in flight") }
        var leases: [TextureLease] = []
        func lease(_ w: Int, _ h: Int, _ format: MTLPixelFormat, _ usage: MTLTextureUsage, _ name: String) throws -> TextureLease {
            let result = try graphics.textures.lease(TextureRequest(width: w, height: h,
                pixelFormat: format, usage: usage, label: name), label: name)
            leases.append(result)
            return result
        }
        do {
            let a = try lease((width + scale - 1) / scale, (height + scale - 1) / scale, lumaFormat,
                              [.shaderRead, .shaderWrite], "motion.lumaA")
            let b = try lease(a.width, a.height, lumaFormat, [.shaderRead, .shaderWrite], "motion.lumaB")
            let ca = try lease(width, height, colorFormat, [.renderTarget, .shaderRead], "motion.colorA")
            let cb = try lease(width, height, colorFormat, [.renderTarget, .shaderRead], "motion.colorB")
            let out = try lease(width, height, colorFormat, [.shaderWrite, .shaderRead], "motion.output")
            self.rented = leases
            let result = try Workspace(lumaA: a.texture, lumaB: b.texture,
                colorA: ca.texture, colorB: cb.texture, output: out.texture,
                levels: flow.makeBidirectional(source: a.texture, target: b.texture, count: 3), scale: scale)
            self.cached = result
            return result
        } catch {
            self.rented = []
            for lease in leases { try? graphics.textures.release(lease) }
            throw error
        }
    }
#endif

    private func workspace(width: Int, height: Int, scale: Int, highPrecision: Bool) throws -> Workspace {
#if WEX_GRAPHICS
        if let graphics { return try pooledWorkspace(width: width, height: height, scale: scale,
            highPrecision: highPrecision, graphics: graphics) }
#endif
        let colorFormat: MTLPixelFormat = highPrecision ? .rgba16Float : .bgra8Unorm
        let lumaFormat: MTLPixelFormat = highPrecision ? .r16Unorm : .r8Unorm
        if let cached, cached.output.pixelFormat == colorFormat, cached.output.width == width, cached.output.height == height, cached.scale == scale { return cached }
        func texture(_ format: MTLPixelFormat, _ usage: MTLTextureUsage, width: Int = width, height: Int = height) throws -> MTLTexture {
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

        let a = try texture(lumaFormat, [.shaderRead, .shaderWrite],
                            width: (width + scale - 1) / scale, height: (height + scale - 1) / scale)
        let b = try texture(lumaFormat, [.shaderRead, .shaderWrite], width: a.width, height: a.height)
        let result = try Workspace(lumaA: a, lumaB: b,
                                   colorA: texture(colorFormat, [.renderTarget, .shaderRead]),
                                   colorB: texture(colorFormat, [.renderTarget, .shaderRead]),
                                   output: texture(colorFormat, [.shaderWrite, .shaderRead]),
                                   levels: flow.makeBidirectional(source: a, target: b, count: 3), scale: scale)
        cached = result
        return result
    }

    // The caller dispatches all invocations on the same MTLCommandQueue.
    // Default tracked textures order reuse across submissions. A per-command
    // cut buffer belongs to the presentation callback for that drawable.
    public func encode(
        first: MTLTexture, second: MTLTexture, in command: MTLCommandBuffer, scale: Int = 1,
        convert: (MTLTexture, MTLTexture) throws -> Void
    ) throws -> Result {
        let w = first.width, h = first.height
        guard (1...2).contains(scale), w == second.width, h == second.height, w <= 1920, h <= 1080,
              first.device === device, second.device === device, command.device === device,
              first.pixelFormat == second.pixelFormat, [.r8Unorm, .r16Unorm, .bgra8Unorm].contains(first.pixelFormat) else {
            throw MotionFailure("Frame generation requires matching SDR textures up to 1080p")
        }
#if WEX_GRAPHICS
        if let graphics, command.commandQueue !== graphics.queue {
            throw MotionFailure("Pooled Motion requires device encoding on the GraphicsEngine queue")
        }
#endif
        let pair = try workspace(width: w, height: h, scale: scale, highPrecision: first.pixelFormat == .r16Unorm)
        let rgb = first.pixelFormat == .bgra8Unorm
        var sampling: SIMD2<UInt32> = SIMD2(UInt32(scale), rgb ? 1 : 0)
        guard let prep = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not prepare motion luma")
        }
        prep.setComputePipelineState(prepareLuma)
        prep.setBytes(&sampling, length: MemoryLayout.size(ofValue: sampling), index: 0)
        for (source, target) in [(first, pair.lumaA), (second, pair.lumaB)] {
            prep.setTexture(source, index: 0)
            prep.setTexture(target, index: 1)
            prep.dispatchThreadgroups(MTLSize(width: (target.width + 7) / 8, height: (target.height + 3) / 4, depth: 1),
                                      threadsPerThreadgroup: MTLSize(width: 8, height: 4, depth: 1))
        }
        prep.endEncoding()
        if !rgb { try convert(pair.colorA, pair.colorB) }
        var flowScale = Float(scale)
        try flow.encode(pair.levels, in: command)

#if WEX_GRAPHICS
        let pooled: BufferSlice?
        do {
            pooled = try graphics?.buffers.lease(BufferRequest(size: MemoryLayout<UInt32>.size,
                alignment: 16, cpuAccessible: true, role: .storage), label: "motion.scene-cut")
        } catch {
            if let graphics { for lease in rented { try? graphics.textures.release(lease) } }
            rented = []
            throw error
        }
        let cut: MTLBuffer
        if let pooled {
            cut = pooled.buffer
            guard let contents = pooled.contents(as: UInt32.self) else {
                if let graphics { for lease in rented { try? graphics.textures.release(lease) } }
                rented = []
                try? graphics?.buffers.release(pooled.handle)
                throw MotionFailure("Scene-cut lease is not CPU writable")
            }
            contents.pointee = UInt32.max
        } else {
            guard let fresh = device.makeBuffer(length: MemoryLayout<UInt32>.size, options: .storageModeShared) else {
                throw MotionFailure("Could not allocate scene-cut readout")
            }
            fresh.contents().storeBytes(of: UInt32.max, as: UInt32.self)
            cut = fresh
        }
#else
        guard let cut = device.makeBuffer(length: MemoryLayout<UInt32>.size, options: .storageModeShared) else {
            throw MotionFailure("Could not allocate scene-cut readout")
        }
        cut.contents().storeBytes(of: UInt32.max, as: UInt32.self)
#endif
        let textures = [rgb ? first : pair.colorA, rgb ? second : pair.colorB, pair.levels.forward[0].field, pair.levels.reverse[0].field]
        guard let classification = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not classify scene cut")
        }
        classification.setComputePipelineState(scene)
        #if WEX_GRAPHICS
        classification.setBuffer(cut, offset: pooled?.offset ?? 0, index: 0)
#else
        classification.setBuffer(cut, offset: 0, index: 0)
#endif
        classification.setBytes(&flowScale, length: MemoryLayout<Float>.size, index: 1)
        for (index, texture) in textures.enumerated() { classification.setTexture(texture, index: index) }
        classification.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1),
                                            threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1))
        classification.endEncoding()

        guard let synthesize = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not encode color interpolation")
        }
        synthesize.setComputePipelineState(warp)
        #if WEX_GRAPHICS
        synthesize.setBuffer(cut, offset: pooled?.offset ?? 0, index: 0)
#else
        synthesize.setBuffer(cut, offset: 0, index: 0)
#endif
        synthesize.setBytes(&flowScale, length: MemoryLayout<Float>.size, index: 1)
        for (index, texture) in textures.enumerated() { synthesize.setTexture(texture, index: index) }
        synthesize.setTexture(pair.output, index: 4)
        synthesize.dispatchThreadgroups(MTLSize(width: (w + 7) / 8, height: (h + 3) / 4, depth: 1),
                                        threadsPerThreadgroup: MTLSize(width: 8, height: 4, depth: 1))
        synthesize.endEncoding()
#if WEX_GRAPHICS
        if let graphics, let pooled {
            let handles = rented
            let buffer = pooled.handle
            command.addCompletedHandler { [weak self] _ in
                DispatchQueue.main.async {
                    for lease in handles { try? graphics.textures.release(lease) }
                    try? graphics.buffers.release(buffer)
                    self?.rented = []
                }
            }
        }
#endif
        return Result(texture: pair.output, cut: cut)
    }
}
