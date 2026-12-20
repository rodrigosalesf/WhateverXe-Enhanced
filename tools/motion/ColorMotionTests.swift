import Foundation
import Metal

@main
struct ColorMotionTests {
    static let width = 49
    static let height = 41

    static func sample(x: Int, y: Int) -> UInt8 {
        var bits = UInt32(truncatingIfNeeded: x &* 9781 &+ y &* 162143 &+ 11213)
        bits ^= bits >> 15
        bits = bits &* 0x85ebca6b
        return UInt8(truncatingIfNeeded: bits ^ (bits >> 13))
    }

    static func source(_ device: MTLDevice, _ channels: Int, _ pixels: [UInt8]) throws -> MTLTexture {
        let descriptor = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: channels == 4 ? .bgra8Unorm : .r8Unorm, width: width, height: height, mipmapped: false
        )
        descriptor.storageMode = device.hasUnifiedMemory ? .shared : .managed
        descriptor.usage = .shaderRead
        guard let texture = device.makeTexture(descriptor: descriptor) else {
            throw MotionFailure("Could not allocate a color test fixture")
        }
        pixels.withUnsafeBytes {
            texture.replace(region: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0,
                            withBytes: $0.baseAddress!, bytesPerRow: width * channels)
        }
        return texture
    }

    static func test(_ device: MTLDevice, library: MTLLibrary) throws {
        let generator = try PlayerMotion(device: device, library: library)
        guard let queue = device.makeCommandQueue() else { throw MotionFailure("No Metal test queue") }
        func raster(_ dx: Int, _ dy: Int) -> [UInt8] {
            (0..<height).flatMap { y in (0..<width).map { x in sample(x: x - dx, y: y - dy) } }
        }
        func paint(_ luma: [UInt8]) -> [UInt8] {
            luma.flatMap { [$0, 255 - $0, $0 ^ 0x5A, 255] }
        }
        let a = raster(0, 0), b = raster(4, -2), truth = paint(raster(2, -1))
        let flatA = Array(repeating: UInt8(16), count: width * height)
        let flatB = Array(repeating: UInt8(235), count: width * height)
        let red: [UInt8] = flatA.flatMap { _ -> [UInt8] in [0, 0, 255, 255] }
        let cyan: [UInt8] = flatB.flatMap { _ -> [UInt8] in [255, 255, 0, 255] }
        let size = MTLSize(width: width, height: height, depth: 1)
        let alignedRow = (width * 4 + 255) & ~255

        // Reuse the workspace across a known translation and a hard cut.
        for (before, after, beforeRGB, afterRGB, expected, shouldCut) in [
            (a, b, paint(a), paint(b), truth, false),
            (flatA, flatB, red, cyan, red, true)
        ] {
            let first = try source(device, 1, before), second = try source(device, 1, after)
            let firstColor = try source(device, 4, beforeRGB), secondColor = try source(device, 4, afterRGB)
            guard let command = queue.makeCommandBuffer(),
                  let buffer = device.makeBuffer(length: alignedRow * height, options: .storageModeShared) else {
                throw MotionFailure("Could not allocate color readback")
            }
            let result = try generator.encode(first: first, second: second, in: command) { a, b in
                guard let copy = command.makeBlitCommandEncoder() else { throw MotionFailure("Could not copy color fixtures") }
                for (input, target) in [(firstColor, a), (secondColor, b)] {
                    copy.copy(from: input, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
                              sourceSize: size, to: target, destinationSlice: 0, destinationLevel: 0,
                              destinationOrigin: MTLOrigin())
                }
                copy.endEncoding()
            }
            guard let blit = command.makeBlitCommandEncoder() else { throw MotionFailure("Could not read color result") }
            blit.copy(from: result.texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
                      sourceSize: size, to: buffer, destinationOffset: 0, destinationBytesPerRow: alignedRow,
                      destinationBytesPerImage: alignedRow * height)
            blit.endEncoding()
            let complete = DispatchSemaphore(value: 0)
            command.addCompletedHandler { _ in complete.signal() }
            command.commit()
            guard complete.wait(timeout: .now() + .seconds(15)) == .success, command.status == .completed else {
                throw MotionFailure("Color command did not complete")
            }
            guard result.cut.contents().load(as: UInt32.self) == (shouldCut ? 1 : 0) else {
                throw MotionFailure("Scene classification mismatch")
            }
            let bytes = buffer.contents().assumingMemoryBound(to: UInt8.self)
            for y in (shouldCut ? 0..<height : 12..<28) {
                for x in (shouldCut ? 0..<width : 12..<36) {
                    for channel in 0..<4 where bytes[y * alignedRow + x * 4 + channel] != expected[(y * width + x) * 4 + channel] {
                        throw MotionFailure("Color mismatch at (\(x),\(y)), channel \(channel)")
                    }
                }
            }
        }
        print("PASS color BGRA motion-compensated midpoint and scene-cut hold on \(device.name)")
    }

    static func main() throws {
        let arguments = CommandLine.arguments
        guard arguments.count == 2 else { throw MotionFailure("Usage: ColorMotionTests Motion.metallib") }
        guard let device = MTLCreateSystemDefaultDevice() else {
            print("SKIP no Metal device")
            exit(77)
        }
        try test(device, library: device.makeLibrary(URL: URL(fileURLWithPath: arguments[1])))
    }
}
