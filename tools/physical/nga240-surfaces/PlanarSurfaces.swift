import CoreVideo
import IOSurface
import Metal

/// Imports a Core Video allocation by identity and encodes raw bi-planar copies.
/// The caller orders producers and consumers, and waits for command completion
/// before CPU access. The transfer only copies sample codes, not color attachments.
public final class PlanarSurfaces {
    public enum Failure: Error, Equatable {
        case pixelFormat, missingSurface, planeLayout, textureImport
        case wrongDevice, wrongCommandState, sameAllocation, differentLayout, encoderUnavailable
    }

    public struct Frame {
        public let surfaceID: UInt32
        public let pixelFormat: OSType
        public let luma: MTLTexture
        public let chroma: MTLTexture
        // The owner also holds the decoder's CVPixelBuffer pool slot.
        fileprivate let owner: CVPixelBuffer
    }

    public let device: MTLDevice

    public init(device: MTLDevice) {
        self.device = device
    }

    public func importFrame(_ buffer: CVPixelBuffer) throws -> Frame {
        let format = CVPixelBufferGetPixelFormatType(buffer)
        let tenBit: Bool
        switch format {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr8BiPlanarFullRange:
            tenBit = false
        case kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange, kCVPixelFormatType_420YpCbCr10BiPlanarFullRange:
            tenBit = true
        default:
            throw Failure.pixelFormat
        }
        guard let surface = CVPixelBufferGetIOSurface(buffer)?.takeUnretainedValue() else {
            throw Failure.missingSurface
        }
        let width = CVPixelBufferGetWidth(buffer)
        let height = CVPixelBufferGetHeight(buffer)
        guard width > 0, height > 0, CVPixelBufferGetPlaneCount(buffer) == 2,
              IOSurfaceGetPlaneCount(surface) == 2 else { throw Failure.planeLayout }
        let surfaceID = IOSurfaceGetID(surface)

        func texture(_ index: Int, format: MTLPixelFormat, elementBytes: Int) throws -> MTLTexture {
            let w = index == 0 ? width : width / 2 + width % 2
            let h = index == 0 ? height : height / 2 + height % 2
            let (rowBytes, overflow) = w.multipliedReportingOverflow(by: elementBytes)
            let pitch = IOSurfaceGetBytesPerRowOfPlane(surface, index)
            guard !overflow, pitch >= rowBytes,
                  CVPixelBufferGetWidthOfPlane(buffer, index) == w,
                  CVPixelBufferGetHeightOfPlane(buffer, index) == h,
                  CVPixelBufferGetBytesPerRowOfPlane(buffer, index) == pitch,
                  IOSurfaceGetWidthOfPlane(surface, index) == w,
                  IOSurfaceGetHeightOfPlane(surface, index) == h,
                  IOSurfaceGetBytesPerElementOfPlane(surface, index) == elementBytes else {
                throw Failure.planeLayout
            }
            let descriptor = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: w, height: h,
                                                                      mipmapped: false)
            descriptor.storageMode = .shared
            descriptor.usage = .shaderRead
            guard let texture = device.makeTexture(descriptor: descriptor, iosurface: surface, plane: index),
                  let returned = texture.iosurface, IOSurfaceGetID(returned) == surfaceID,
                  texture.iosurfacePlane == index else { throw Failure.textureImport }
            return texture
        }

        return Frame(surfaceID: surfaceID, pixelFormat: format,
                     luma: try texture(0, format: tenBit ? .r16Unorm : .r8Unorm, elementBytes: tenBit ? 2 : 1),
                     chroma: try texture(1, format: tenBit ? .rg16Unorm : .rg8Unorm, elementBytes: tenBit ? 4 : 2),
                     owner: buffer)
    }

    /// Encodes into a command buffer that has not been enqueued. Holds both
    /// decoder/pool owners and their texture views until Metal signals completion.
    public func encodeCopy(from source: Frame, to destination: Frame, on command: MTLCommandBuffer) throws {
        guard command.device === device, source.luma.device === device,
              destination.luma.device === device else { throw Failure.wrongDevice }
        guard command.status == .notEnqueued else { throw Failure.wrongCommandState }
        guard source.surfaceID != destination.surfaceID else { throw Failure.sameAllocation }
        guard source.pixelFormat == destination.pixelFormat,
              source.luma.width == destination.luma.width, source.luma.height == destination.luma.height,
              source.chroma.width == destination.chroma.width,
              source.chroma.height == destination.chroma.height else { throw Failure.differentLayout }
        guard let encoder = command.makeBlitCommandEncoder() else { throw Failure.encoderUnavailable }
        let start = MTLOrigin(x: 0, y: 0, z: 0)
        for (input, output) in [(source.luma, destination.luma), (source.chroma, destination.chroma)] {
            encoder.copy(from: input, sourceSlice: 0, sourceLevel: 0, sourceOrigin: start,
                         sourceSize: MTLSize(width: input.width, height: input.height, depth: 1),
                         to: output, destinationSlice: 0, destinationLevel: 0, destinationOrigin: start)
        }
        encoder.endEncoding()
        command.addCompletedHandler { _ in withExtendedLifetime((source, destination)) {} }
    }
}
