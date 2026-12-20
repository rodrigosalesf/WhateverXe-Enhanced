import Metal

/// Owns a mipmapped RGBA texture and makes level views over the same allocation.
public struct TexturePyramid {
    public enum Failure: Error { case invalidDimensions, allocation, invalidView, wrongDevice }

    public let texture: MTLTexture

    public init(device: MTLDevice, width: Int, height: Int) throws {
        guard width > 0, height > 0, max(width, height) > 1 else { throw Failure.invalidDimensions }
        let descriptor = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm,
                                                                 width: width, height: height, mipmapped: true)
        descriptor.storageMode = .private
        descriptor.usage = [.shaderRead, .renderTarget, .pixelFormatView]
        guard let texture = device.makeTexture(descriptor: descriptor) else { throw Failure.allocation }
        self.texture = texture
    }

    public func generate(using blit: MTLBlitCommandEncoder) throws {
        guard blit.device === texture.device else { throw Failure.wrongDevice }
        blit.generateMipmaps(for: texture)
    }

    public func view(of levels: Range<Int>) throws -> MTLTexture {
        guard levels.lowerBound >= 0, !levels.isEmpty, levels.upperBound <= texture.mipmapLevelCount,
              let view = texture.makeTextureView(pixelFormat: texture.pixelFormat, textureType: .type2D,
                                                 levels: levels, slices: 0..<1) else { throw Failure.invalidView }
        return view
    }
}
