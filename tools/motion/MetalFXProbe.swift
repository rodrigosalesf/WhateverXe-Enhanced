import Foundation
import Metal
import MetalFX

@main
struct MetalFXProbe {
    static let inputSize = 128
    static let outputSize = 256

    static func texture(
        _ device: MTLDevice, size: Int, format: MTLPixelFormat, usage: MTLTextureUsage, output: Bool = false
    ) throws -> MTLTexture {
        let descriptor = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: format, width: size, height: size, mipmapped: false
        )
        descriptor.storageMode = output ? .private : (device.hasUnifiedMemory ? .shared : .managed)
        descriptor.usage = usage
        guard let texture = device.makeTexture(descriptor: descriptor) else {
            throw MotionFailure("Could not allocate MetalFX texture \(format.rawValue)")
        }
        return texture
    }

    static func fill(_ texture: MTLTexture, bytes: [UInt8]) {
        let row = Array(repeating: bytes, count: texture.width).flatMap { $0 }
        let image = Array(repeating: row, count: texture.height).flatMap { $0 }
        image.withUnsafeBytes {
            texture.replace(
                region: MTLRegionMake2D(0, 0, texture.width, texture.height), mipmapLevel: 0,
                withBytes: $0.baseAddress!, bytesPerRow: row.count
            )
        }
    }

    static func check(
        _ queue: MTLCommandQueue, output: MTLTexture, expected: UInt8,
        encode: (MTLCommandBuffer) -> Void
    ) throws {
        let stride = outputSize * 4
        guard let command = queue.makeCommandBuffer(),
              let buffer = queue.device.makeBuffer(length: outputSize * stride, options: .storageModeShared) else {
            throw MotionFailure("Could not allocate MetalFX readback")
        }
        memset(buffer.contents(), 17, outputSize * stride)
        encode(command)
        guard let blit = command.makeBlitCommandEncoder() else {
            throw MotionFailure("Could not encode MetalFX readback")
        }
        blit.copy(from: output, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
                  sourceSize: MTLSize(width: outputSize, height: outputSize, depth: 1),
                  to: buffer, destinationOffset: 0, destinationBytesPerRow: stride,
                  destinationBytesPerImage: outputSize * stride)
        blit.endEncoding()
        let complete = DispatchSemaphore(value: 0)
        command.addCompletedHandler { _ in complete.signal() }
        let start = DispatchTime.now()
        command.commit()
        guard complete.wait(timeout: .now() + .seconds(15)) == .success,
              command.status == .completed else {
            throw MotionFailure("MetalFX submission incomplete: \(String(describing: command.error))")
        }
        let data = buffer.contents().assumingMemoryBound(to: UInt8.self)
        for y in 2..<(outputSize - 2) {
            for x in 2..<(outputSize - 2) {
                let offset = y * stride + x * 4
                guard (0..<3).allSatisfy({ abs(Int(data[offset + $0]) - Int(expected)) <= 3 }) else {
                    throw MotionFailure("MetalFX pixel (\(x), \(y)) expected \(expected), got \(data[offset])")
                }
            }
        }
        print("PASS MetalFX expected=\(expected) command-readback-ms=\(Double(DispatchTime.now().uptimeNanoseconds - start.uptimeNanoseconds) / 1_000_000)")
    }

    @available(macOS 13.0, *)
    static func spatial(_ device: MTLDevice, _ queue: MTLCommandQueue) throws {
        guard MTLFXSpatialScalerDescriptor.supportsDevice(device) else {
            throw MotionFailure("MetalFX spatial support query returned false")
        }
        let descriptor = MTLFXSpatialScalerDescriptor()
        descriptor.colorTextureFormat = .rgba8Unorm
        descriptor.outputTextureFormat = .rgba8Unorm
        descriptor.inputWidth = inputSize
        descriptor.inputHeight = inputSize
        descriptor.outputWidth = outputSize
        descriptor.outputHeight = outputSize
        guard let scaler = descriptor.makeSpatialScaler(device: device) else {
            throw MotionFailure("MetalFX spatial descriptor could not make a scaler")
        }
        scaler.inputContentWidth = inputSize
        scaler.inputContentHeight = inputSize
        let input = try texture(device, size: inputSize, format: .rgba8Unorm, usage: scaler.colorTextureUsage)
        let output = try texture(device, size: outputSize, format: .rgba8Unorm,
                                 usage: scaler.outputTextureUsage, output: true)
        scaler.colorTexture = input
        scaler.outputTexture = output
        for shade: UInt8 in [48, 160] {
            fill(input, bytes: [shade, shade, shade, 255])
            try check(queue, output: output, expected: shade) { scaler.encode(commandBuffer: $0) }
        }
    }

    @available(macOS 13.0, *)
    static func temporal(_ device: MTLDevice, _ queue: MTLCommandQueue) throws {
        guard MTLFXTemporalScalerDescriptor.supportsDevice(device) else {
            throw MotionFailure("MetalFX temporal support query returned false")
        }
        let descriptor = MTLFXTemporalScalerDescriptor()
        descriptor.colorTextureFormat = .rgba8Unorm
        descriptor.outputTextureFormat = .rgba8Unorm
        descriptor.motionTextureFormat = .rg16Float
        descriptor.depthTextureFormat = .depth32Float
        descriptor.inputWidth = inputSize
        descriptor.inputHeight = inputSize
        descriptor.outputWidth = outputSize
        descriptor.outputHeight = outputSize
        guard let scaler = descriptor.makeTemporalScaler(device: device) else {
            throw MotionFailure("MetalFX temporal descriptor could not make a scaler")
        }
        let input = try texture(device, size: inputSize, format: .rgba8Unorm, usage: scaler.colorTextureUsage)
        let motion = try texture(device, size: inputSize, format: .rg16Float, usage: scaler.motionTextureUsage)
        let depth = try texture(device, size: inputSize, format: .depth32Float,
                                usage: scaler.depthTextureUsage.union(.renderTarget), output: true)
        let output = try texture(device, size: outputSize, format: .rgba8Unorm,
                                 usage: scaler.outputTextureUsage, output: true)
        fill(motion, bytes: [0, 0, 0, 0])
        let clear = MTLRenderPassDescriptor()
        clear.depthAttachment.texture = depth
        clear.depthAttachment.loadAction = .clear
        clear.depthAttachment.storeAction = .store
        clear.depthAttachment.clearDepth = 0.5
        guard let prepare = queue.makeCommandBuffer(),
              let render = prepare.makeRenderCommandEncoder(descriptor: clear) else {
            throw MotionFailure("Could not initialize MetalFX depth")
        }
        render.endEncoding()
        prepare.commit()
        scaler.colorTexture = input
        scaler.depthTexture = depth
        scaler.motionTexture = motion
        scaler.outputTexture = output
        scaler.inputContentWidth = inputSize
        scaler.inputContentHeight = inputSize
        scaler.preExposure = 1
        scaler.motionVectorScaleX = 1
        scaler.motionVectorScaleY = 1
        for shade: UInt8 in [48, 160] {
            fill(input, bytes: [shade, shade, shade, 255])
            for reset in [true, false] {
                scaler.reset = reset
                try check(queue, output: output, expected: shade) { scaler.encode(commandBuffer: $0) }
            }
        }
    }

    static func main() {
        do {
            guard CommandLine.arguments.count == 2, let gpu = MTLCreateSystemDefaultDevice(),
                  let queue = gpu.makeCommandQueue() else {
                throw MotionFailure("Usage: metalfx inventory|spatial|temporal (Metal device required)")
            }
            print("device=\(gpu.name) registry=\(gpu.registryID)")
            switch CommandLine.arguments[1] {
            case "inventory":
                if #available(macOS 13, *) {
                    print("spatial=\(MTLFXSpatialScalerDescriptor.supportsDevice(gpu))")
                    print("temporal=\(MTLFXTemporalScalerDescriptor.supportsDevice(gpu))")
                }
                if #available(macOS 26, *) {
                    print("interpolation=\(MTLFXFrameInterpolatorDescriptor.supportsDevice(gpu))")
                }
            case "spatial":
                if #available(macOS 13, *) { try spatial(gpu, queue) }
            case "temporal":
                if #available(macOS 13, *) { try temporal(gpu, queue) }
            default:
                throw MotionFailure("Unknown MetalFX operation")
            }
        } catch {
            fputs("\(error)\n", stderr)
            exit(1)
        }
    }
}
