import Metal

/// A single-sample 2D render contract for resource-free vertices and an optional RGBA pass.
public struct AscensionRenderPSO {
    public enum Target: Sendable, Equatable {
        case rgba(fragment: String, palette: UInt32, tintIndex: Int)
        case depth
    }

    public enum Failure: Error, Equatable {
        case invalidRequirement, foreignDevice, invalidStage, reflectionMismatch
        case nativePipelineUnavailable, attachmentMismatch
    }

    public let vertex: String
    public let target: Target
    public let nativeICB: Bool

    public init(vertex: String, target: Target, nativeICB: Bool = false) throws {
        guard !vertex.isEmpty else { throw Failure.invalidRequirement }
        if case let .rgba(fragment, _, index) = target {
            guard !fragment.isEmpty, (0..<31).contains(index) else { throw Failure.invalidRequirement }
        }
        self.vertex = vertex
        self.target = target
        self.nativeICB = nativeICB
    }

    public struct Prepared {
        public let state: MTLRenderPipelineState
        public let target: Target

        private func validate(_ texture: MTLTexture, as format: MTLPixelFormat) throws {
            guard texture.device === state.device else { throw Failure.foreignDevice }
            guard texture.pixelFormat == format, texture.textureType == .type2D,
                  texture.sampleCount == 1, texture.usage.contains(.renderTarget),
                  texture.storageMode != .memoryless else { throw Failure.attachmentMismatch }
        }

        public func pass(rendering texture: MTLTexture) throws -> MTLRenderPassDescriptor {
            let pass = MTLRenderPassDescriptor()
            switch target {
            case .rgba:
                try validate(texture, as: .rgba8Unorm)
                guard let color = pass.colorAttachments[0] else { throw Failure.attachmentMismatch }
                color.texture = texture
                color.loadAction = .clear
                color.storeAction = .store
                color.clearColor = MTLClearColorMake(0, 0, 0, 1)
            case .depth:
                try validate(texture, as: .depth32Float)
                guard let depth = pass.depthAttachment else { throw Failure.attachmentMismatch }
                depth.texture = texture
                depth.loadAction = .clear
                depth.storeAction = .store
                depth.clearDepth = 1
            }
            return pass
        }
    }

    public func compile(on device: MTLDevice, library: MTLLibrary) throws -> Prepared {
        guard device === library.device else { throw Failure.foreignDevice }
        guard let vertex = library.makeFunction(name: vertex), vertex.functionType == .vertex else {
            throw Failure.invalidStage
        }
        let descriptor = MTLRenderPipelineDescriptor()
        descriptor.vertexFunction = vertex
        descriptor.supportIndirectCommandBuffers = nativeICB
        switch target {
        case let .rgba(fragment, palette, _):
            var value = palette
            let constants = MTLFunctionConstantValues()
            constants.setConstantValue(&value, type: .uint, index: 0)
            let shader = try library.makeFunction(name: fragment, constantValues: constants)
            guard shader.functionType == .fragment else { throw Failure.invalidStage }
            descriptor.fragmentFunction = shader
            descriptor.colorAttachments[0].pixelFormat = .rgba8Unorm
        case .depth:
            descriptor.depthAttachmentPixelFormat = .depth32Float
        }
        var reflection: MTLRenderPipelineReflection?
        let state = try device.makeRenderPipelineState(descriptor: descriptor,
            options: [.bindingInfo, .bufferTypeInfo], reflection: &reflection)
        if nativeICB && !state.supportIndirectCommandBuffers { throw Failure.nativePipelineUnavailable }
        guard let reflection, !reflection.vertexBindings.contains(where: \.isUsed) else {
            throw Failure.reflectionMismatch
        }
        let bindings = reflection.fragmentBindings.filter(\.isUsed)
        switch target {
        case let .rgba(_, _, tintIndex):
            guard bindings.count == 1, let tint = bindings[0] as? MTLBufferBinding,
                  tint.index == tintIndex, tint.access == .readOnly,
                  tint.bufferDataType == .float4, tint.bufferDataSize == MemoryLayout<SIMD4<Float>>.stride else {
                throw Failure.reflectionMismatch
            }
        case .depth:
            guard bindings.isEmpty else { throw Failure.reflectionMismatch }
        }
        return Prepared(state: state, target: target)
    }
}
