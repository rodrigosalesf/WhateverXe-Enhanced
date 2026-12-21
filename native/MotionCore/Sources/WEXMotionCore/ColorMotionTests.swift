import Foundation
#if WEX_CORE_MODULE
import WEXMotionCore
#endif
import Metal
#if WEX_GRAPHICS
import WEXGraphics
#endif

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
        let direct = try MotionCore(device: device, library: library)
#if WEX_GRAPHICS
        let engine = try GraphicsEngine(device: device)
        // Keep a competing storage lease live throughout graph reuse.
        let sentinel = try engine.buffers.lease(BufferRequest(size: 256, alignment: 16, cpuAccessible: true, role: .storage), label: "sentinel")
        defer { try? engine.buffers.release(sentinel.handle) }
        sentinel.contents(as: UInt32.self)!.pointee = 999
        let pooled = try MotionCore(device: device, library: library, graphics: engine)
        let queue = engine.queue
        let variants = [direct, direct, pooled, pooled]
#else
        guard let queue = device.makeCommandQueue() else { throw MotionFailure("No Metal test queue") }
        let variants = [direct]
#endif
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
        for (before, after, beforeRGB, afterRGB, expected, expectedScene) in [
            (a, b, paint(a), paint(b), truth, UInt32(0)),
            (flatA, flatB, red, cyan, red, UInt32(1)),
            (flatA, flatA, red, red, red, UInt32(2))
        ] {
            let first = try source(device, 1, before), second = try source(device, 1, after)
            let firstColor = try source(device, 4, beforeRGB), secondColor = try source(device, 4, afterRGB)
            for rgb in [false, true] {
                var reference: [UInt8]?
                for (variant, generator) in variants.enumerated() {
                    guard let command = queue.makeCommandBuffer(),
                          let buffer = device.makeBuffer(length: alignedRow * height, options: .storageModeShared) else {
                        throw MotionFailure("Could not allocate color readback")
                    }
                    let result = try generator.encode(first: rgb ? firstColor : first, second: rgb ? secondColor : second, in: command) { a, b in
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
                    RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.01))
                    #if WEX_GRAPHICS
                    if generator === pooled, engine.textures.stats.inUse < 5 {
                        throw MotionFailure("Live workspace aliases retired textures")
                    }
                    #endif
                    guard result.cut.contents().load(as: UInt32.self) == expectedScene else {
                        throw MotionFailure("Scene classification mismatch variant \(variant), got \(result.cut.contents().load(as: UInt32.self)), expected \(expectedScene)")
                    }
                    let bytes = buffer.contents().assumingMemoryBound(to: UInt8.self)
                    let image = (0..<height).flatMap { y in
                        Array(UnsafeBufferPointer(start: bytes + y * alignedRow, count: width * 4))
                    }
                    if let reference, image != reference {
                        throw MotionFailure("BGRA A/B mismatch variant \(variant), rgb \(rgb), scene \(expectedScene), bytes \(zip(reference, image).filter { $0 != $1 }.count)")
                    }
                    reference = image
                    if rgb && expectedScene == 0 { continue } // RGB-derived luma differs from synthetic motion vectors.
                    for y in (expectedScene != 0 ? 0..<height : 12..<28) {
                        for x in (expectedScene != 0 ? 0..<width : 12..<36) {
                            for channel in 0..<4 where bytes[y * alignedRow + x * 4 + channel] != expected[(y * width + x) * 4 + channel] {
                                throw MotionFailure("Color mismatch at (\(x),\(y)), channel \(channel)")
                            }
                        }
                    }
                }
            }
        }
        print("PASS color BGRA midpoint, hard cut and sampled unchanged classification on \(device.name)")
    }

    static func testP010Precision(_ device: MTLDevice, library: MTLLibrary) throws {
        let size = MTLSize(width: 32, height: 16, depth: 1)
        func texture(_ format: MTLPixelFormat, _ word: UInt16, _ bytes: Int) throws -> MTLTexture {
            let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: 32, height: 16, mipmapped: false)
            desc.storageMode = device.hasUnifiedMemory ? .shared : .managed
            desc.usage = .shaderRead
            guard let result = device.makeTexture(descriptor: desc) else { throw MotionFailure("P010 fixture allocation") }
            let payload = Array(repeating: word, count: 32 * 16 * (bytes / 2))
            payload.withUnsafeBytes {
                result.replace(region: MTLRegionMake2D(0, 0, 32, 16), mipmapLevel: 0,
                               withBytes: $0.baseAddress!, bytesPerRow: 32 * bytes)
            }
            return result
        }
#if WEX_GRAPHICS
        let engine = try GraphicsEngine(device: device)
        let cores = [try MotionCore(device: device, library: library),
                     try MotionCore(device: device, library: library, graphics: engine)]
        let queue = engine.queue
#else
        let cores = [try MotionCore(device: device, library: library)]
        guard let queue = device.makeCommandQueue() else { throw MotionFailure("No queue") }
#endif
        let first = try texture(.r16Unorm, 512 << 6, 2), next = try texture(.r16Unorm, 513 << 6, 2)
        let a = try texture(.rgba16Float, 0x3802, 8)
        let b = try texture(.rgba16Float, 0x3806, 8)
        for core in cores {
            guard let command = queue.makeCommandBuffer(),
                  let readback = device.makeBuffer(length: 32 * 16 * 8, options: .storageModeShared) else {
                throw MotionFailure("P010 readback allocation")
            }
            let result = try core.encode(first: first, second: next, in: command) { targetA, targetB in
                guard let blit = command.makeBlitCommandEncoder() else { throw MotionFailure("P010 write fixtures") }
                for (src, dst) in [(a, targetA), (b, targetB)] {
                    blit.copy(from: src, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(), sourceSize: size,
                              to: dst, destinationSlice: 0, destinationLevel: 0, destinationOrigin: MTLOrigin())
                }
                blit.endEncoding()
            }
            guard result.texture.pixelFormat == .rgba16Float, let blit = command.makeBlitCommandEncoder() else {
                throw MotionFailure("P010 path lost float precision")
            }
            blit.copy(from: result.texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(), sourceSize: size,
                      to: readback, destinationOffset: 0, destinationBytesPerRow: 256, destinationBytesPerImage: 4096)
            blit.endEncoding()
            let done = DispatchSemaphore(value: 0)
            command.addCompletedHandler { _ in done.signal() }
            command.commit()
            guard done.wait(timeout: .now() + .seconds(15)) == .success, command.status == .completed,
                  result.cut.contents().load(as: UInt32.self) == 0 else { throw MotionFailure("P010 midpoint execution") }
            let data = readback.contents().assumingMemoryBound(to: UInt16.self)
            let expected: UInt16 = 0x3804 // IEEE binary16 midpoint, 0.501953125
            guard (0..<(32 * 16 * 4)).allSatisfy({ data[$0] == expected }) else {
                throw MotionFailure("P010 sub-8-bit distinction lost in midpoint")
            }
        }
        print("PASS P010 luma input preserves a sub-8-bit midpoint in RGBA16Float")
    }

    static func main() {
        do { try run() }
        catch {
            print("FAIL Motion: \(error)")
            exit(1)
        }
    }

    static func run() throws {
        let arguments = CommandLine.arguments
        guard arguments.count == 2 else { throw MotionFailure("Usage: ColorMotionTests Motion.metallib") }
        guard let device = MTLCreateSystemDefaultDevice() else {
            print("SKIP no Metal device")
            exit(77)
        }
        let library = try device.makeLibrary(URL: URL(fileURLWithPath: arguments[1]))
        try test(device, library: library)
        try testP010Precision(device, library: library)
    }
}
