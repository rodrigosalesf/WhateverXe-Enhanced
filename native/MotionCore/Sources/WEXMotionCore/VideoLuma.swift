import CoreVideo
import Metal

final class VideoLumaCache {
    struct View {
        let texture: MTLTexture
        fileprivate let pixelBuffer: CVPixelBuffer
        fileprivate let metalView: CVMetalTexture

        // Core Video can recycle a decoded surface once the producer releases
        // it. The completion handler keeps both owners through GPU execution.
        func retain(until command: MTLCommandBuffer) {
            command.addCompletedHandler { [pixelBuffer, metalView] _ in
                withExtendedLifetime((pixelBuffer, metalView)) {}
            }
        }
    }

    private let cache: CVMetalTextureCache

    init(device: MTLDevice) throws {
        var created: CVMetalTextureCache?
        let status = CVMetalTextureCacheCreate(kCFAllocatorDefault, nil, device, nil, &created)
        guard status == kCVReturnSuccess, let created else {
            throw MotionFailure("CVMetalTextureCacheCreate returned \(status)")
        }
        cache = created
    }

    func luma(of buffer: CVPixelBuffer) throws -> View {
        guard CVPixelBufferGetIOSurface(buffer) != nil, CVPixelBufferGetPlaneCount(buffer) == 2 else {
            throw MotionFailure("An IOSurface-backed, bi-planar pixel buffer is required")
        }
        let format: MTLPixelFormat
        switch CVPixelBufferGetPixelFormatType(buffer) {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            format = .r8Unorm
        case kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr10BiPlanarFullRange:
            format = .r16Unorm
        default:
            throw MotionFailure("Unsupported luma plane format")
        }
        let attributes = [kCVMetalTextureUsage as String: MTLTextureUsage.shaderRead.rawValue] as CFDictionary
        var view: CVMetalTexture?
        let status = CVMetalTextureCacheCreateTextureFromImage(
            kCFAllocatorDefault, cache, buffer, attributes, format,
            CVPixelBufferGetWidthOfPlane(buffer, 0), CVPixelBufferGetHeightOfPlane(buffer, 0), 0, &view
        )
        guard status == kCVReturnSuccess, let view, let texture = CVMetalTextureGetTexture(view) else {
            throw MotionFailure("CVMetalTextureCacheCreateTextureFromImage returned \(status)")
        }
        return View(texture: texture, pixelBuffer: buffer, metalView: view)
    }
}
