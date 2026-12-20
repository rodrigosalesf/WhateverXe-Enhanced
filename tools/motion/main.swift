import CoreVideo
import Foundation
import Metal

struct MotionProbe {
    let device: MTLDevice
    let queue: MTLCommandQueue
    let scaler: SpatialScaler
    let flow: BlockFlow

    func texture(
        _ width: Int, _ height: Int, bytes: [UInt8]? = nil, format: MTLPixelFormat = .rgba8Unorm
    ) throws -> MTLTexture {
        let descriptor = MTLTextureDescriptor.texture2DDescriptor(
            pixelFormat: format, width: width, height: height, mipmapped: false
        )
        descriptor.storageMode = device.hasUnifiedMemory ? .shared : .managed
        descriptor.usage = [.shaderRead, .shaderWrite]
        guard let result = device.makeTexture(descriptor: descriptor) else {
            throw MotionFailure("Texture allocation failed for \(width)x\(height)")
        }
        if let bytes {
            bytes.withUnsafeBytes {
                result.replace(region: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0,
                               withBytes: $0.baseAddress!, bytesPerRow: width * (format == .r8Unorm ? 1 : 4))
            }
        }
        return result
    }

    func process(
        _ filter: SpatialFilter, _ input: MTLTexture, _ output: MTLTexture,
        readback: Bool = false, intermediate: MTLTexture? = nil, sharpness: Float = 0,
        sharpening: SpatialSharpening = .adaptive
    ) throws -> (wall: Double, gpu: Double?) {
        let start = DispatchTime.now().uptimeNanoseconds
        guard let command = queue.makeCommandBuffer() else {
            throw MotionFailure("Could not create command buffer")
        }
        try scaler.encode(filter, input: input, output: output, in: command,
                          intermediate: intermediate, sharpness: sharpness, sharpening: sharpening)
        if readback && output.storageMode == .managed {
            guard let blit = command.makeBlitCommandEncoder() else {
                throw MotionFailure("Could not synchronize result texture")
            }
            blit.synchronize(resource: output)
            blit.endEncoding()
        }
        try submit(command)
        let elapsed = Double(DispatchTime.now().uptimeNanoseconds - start) / 1_000_000
        let gpu = command.gpuEndTime > command.gpuStartTime && command.gpuStartTime > 0
            ? (command.gpuEndTime - command.gpuStartTime) * 1000 : nil
        return (elapsed, gpu)
    }

    func submit(_ command: MTLCommandBuffer) throws {
        let completed = DispatchSemaphore(value: 0)
        command.addCompletedHandler { _ in completed.signal() }
        command.commit()
        guard completed.wait(timeout: .now() + .seconds(10)) == .success else {
            throw MotionFailure("Timed out waiting for Metal command buffer")
        }
        guard command.status == .completed else {
            throw MotionFailure("Metal command failed: \(String(describing: command.error))")
        }
    }

    func verifyVideoLuma() throws {
        let cache = try VideoLumaCache(device: device)
        for (format, metal, code) in [
            (kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange, MTLPixelFormat.r8Unorm, UInt16(73)),
            (kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange, MTLPixelFormat.r16Unorm, UInt16(303 << 6)),
        ] {
            let attributes = [
                kCVPixelBufferIOSurfacePropertiesKey as String: [:],
                kCVPixelBufferMetalCompatibilityKey as String: true,
                kCVPixelBufferPixelFormatTypeKey as String: format,
                kCVPixelBufferWidthKey as String: 32,
                kCVPixelBufferHeightKey as String: 32,
            ] as CFDictionary
            var pool: CVPixelBufferPool?
            guard CVPixelBufferPoolCreate(kCFAllocatorDefault, nil, attributes, &pool) == kCVReturnSuccess,
                  let pool else {
                throw MotionFailure("Could not create Core Video pool")
            }
            func makeBuffer(_ value: UInt16) throws -> CVPixelBuffer {
                var buffer: CVPixelBuffer?
                guard CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &buffer) == kCVReturnSuccess,
                      let buffer, CVPixelBufferLockBaseAddress(buffer, []) == kCVReturnSuccess else {
                    throw MotionFailure("Could not allocate and lock a pooled video buffer")
                }
                defer { CVPixelBufferUnlockBaseAddress(buffer, []) }
                guard let base = CVPixelBufferGetBaseAddressOfPlane(buffer, 0) else {
                    throw MotionFailure("Pooled video buffer has no luma base address")
                }
                let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, 0)
                if metal == .r8Unorm {
                    memset(base, Int32(value), stride * 32)
                } else {
                    base.assumingMemoryBound(to: UInt16.self).update(repeating: value, count: stride * 16)
                }
                return buffer
            }
            let step: UInt16 = metal == .r8Unorm ? 4 : 64
            let first = try cache.luma(of: makeBuffer(code))
            let second = try cache.luma(of: makeBuffer(code + step))
            let forward = try flow.makeLevels(source: first.texture, target: second.texture, count: 2)
            let reverse = try flow.makeLevels(source: second.texture, target: first.texture, count: 2)
            let midpoint = try texture(32, 32, format: metal)
            guard let command = queue.makeCommandBuffer() else {
                throw MotionFailure("Could not create command buffer for luma validation")
            }
            first.retain(until: command)
            second.retain(until: command)
            try flow.encode(forward, in: command)
            try flow.encode(reverse, in: command)
            try flow.encodeInterpolation(forward: forward[0], reverse: reverse[0], output: midpoint,
                                         time: 0.5, cut: false, in: command)
            if midpoint.storageMode == .managed {
                guard let blit = command.makeBlitCommandEncoder() else {
                    throw MotionFailure("Could not synchronize luma readback")
                }
                blit.synchronize(resource: midpoint)
                blit.endEncoding()
            }
            try submit(command)
            if metal == .r8Unorm {
                guard pixels(midpoint, channels: 1).allSatisfy({ $0 == UInt8(code + step / 2) }) else {
                    throw MotionFailure("Zero-copy NV12 luma input mismatch")
                }
            } else {
                let expected = code + step
                let packed = pixels(midpoint, channels: 2)
                guard stride(from: 0, to: packed.count, by: 2).allSatisfy({
                    let value = UInt16(packed[$0]) | UInt16(packed[$0 + 1]) << 8
                    return value == expected
                }) else {
                    throw MotionFailure("Zero-copy P010 luma input or packing mismatch")
                }
            }
        }
        print("PASS IOSurface-backed NV12 and P010 luma through CVMetalTextureCache and pool")
    }

    func verifyFlow() throws {
        let width = 49, height = 41
        let shiftX = 4, shiftY = -2
        func sample(_ x: Int, _ y: Int) -> UInt8 {
            var bits = UInt32(truncatingIfNeeded: x &* 9781 &+ y &* 162143 &+ 11213)
            bits ^= bits >> 15
            bits = bits &* 0x85ebca6b
            bits ^= bits >> 13
            return UInt8(truncatingIfNeeded: bits)
        }
        func raster(_ dx: Int, _ dy: Int) -> [UInt8] {
            (0..<height).flatMap { y in (0..<width).map { x in sample(x - dx, y - dy) } }
        }
        let a = try texture(width, height, bytes: raster(0, 0), format: .r8Unorm)
        let b = try texture(width, height, bytes: raster(shiftX, shiftY), format: .r8Unorm)
        let forward = try flow.makeLevels(source: a, target: b, count: 2)
        let reverse = try flow.makeLevels(source: b, target: a, count: 2)
        let midpoint = try texture(width, height, format: .r8Unorm)
        let cut = try texture(width, height, format: .r8Unorm)
        guard let command = queue.makeCommandBuffer() else {
            throw MotionFailure("Could not create command buffer for optical flow")
        }
        try flow.encode(forward, in: command)
        try flow.encode(reverse, in: command)
        try flow.encodeInterpolation(forward: forward[0], reverse: reverse[0], output: midpoint,
                                     time: 0.5, cut: false, in: command)
        try flow.encodeInterpolation(forward: forward[0], reverse: reverse[0], output: cut,
                                     time: 0.5, cut: true, in: command)
        if forward[0].field.storageMode == .managed {
            guard let blit = command.makeBlitCommandEncoder() else {
                throw MotionFailure("Could not synchronize flow readback")
            }
            blit.synchronize(resource: forward[0].field)
            blit.synchronize(resource: reverse[0].field)
            blit.synchronize(resource: midpoint)
            blit.synchronize(resource: cut)
            blit.endEncoding()
        }
        try submit(command)
        for (field, dx, dy) in [(forward[0].field, shiftX, shiftY), (reverse[0].field, -shiftX, -shiftY)] {
            var value = [Float](repeating: .nan, count: 4)
            value.withUnsafeMutableBytes {
                field.getBytes($0.baseAddress!, bytesPerRow: 16,
                               from: MTLRegionMake2D(2, 2, 1, 1), mipmapLevel: 0)
            }
            guard value[0] == Float(dx), value[1] == Float(dy), value[2] < 0.001,
                  (0.5...1).contains(value[3]) else {
                throw MotionFailure("Flow mismatch for (\(dx), \(dy)): \(value)")
            }
        }
        let truth = raster(shiftX / 2, shiftY / 2)
        let result = pixels(midpoint, channels: 1)
        for y in 12..<28 {
            for x in 12..<36 {
                guard result[y * width + x] == truth[y * width + x] else {
                    throw MotionFailure("Interpolation mismatch at (\(x), \(y))")
                }
            }
        }
        guard pixels(cut, channels: 1) == raster(shiftX, shiftY) else {
            throw MotionFailure("Scene cut did not produce the nearest original")
        }
        print("PASS bidirectional GPU block flow, integer translation synthesis and cut fallback")

    }

    func pixels(_ texture: MTLTexture, channels: Int = 4) -> [UInt8] {
        var values = [UInt8](repeating: 0, count: texture.width * texture.height * channels)
        values.withUnsafeMutableBytes {
            texture.getBytes($0.baseAddress!, bytesPerRow: texture.width * channels,
                             from: MTLRegionMake2D(0, 0, texture.width, texture.height), mipmapLevel: 0)
        }
        return values
    }

    func verify() throws {
        func check(_ actual: [UInt8], _ expected: [UInt8], _ name: String) throws {
            guard actual.count == expected.count, zip(actual, expected).allSatisfy({ abs(Int($0) - Int($1)) <= 1 }) else {
                throw MotionFailure("Pixel mismatch in \(name)")
            }
        }
        let tile: [UInt8] = [32, 80, 160, 255]
        let one = try texture(1, 1, bytes: tile)
        let odd = try texture(17, 13)
        let scratch = try texture(17, 13)
        let samples: [UInt8] = [0, 51, 102, 204]
        let small = try texture(2, 2, bytes: samples.flatMap { [$0, $0, $0, 255] })
        let same = try texture(2, 2)
        for filter in SpatialFilter.allCases {
            _ = try process(filter, one, odd, readback: true, intermediate: scratch, sharpness: 0.5)
            try check(pixels(odd), Array(repeating: tile, count: 17 * 13).flatMap { $0 },
                      "\(filter) constant with sharpening")
            if filter != .easu {
                _ = try process(filter, small, same, readback: true)
                try check(pixels(same), samples.flatMap { [$0, $0, $0, 255] }, "\(filter) identity")
            }
        }
        let upscaled = try texture(3, 3)
        _ = try process(.bilinear, small, upscaled, readback: true)
        let expected: [UInt8] = [0, 26, 51, 51, 89, 128, 102, 153, 204]
        try check(pixels(upscaled), expected.flatMap { [$0, $0, $0, 255] }, "bilinear center and borders")
        let corner = try texture(2, 2, bytes: ([0, 255, 127, 0] as [UInt8]).flatMap {
            [$0, $0, $0, 255]
        })
        _ = try process(.edge, corner, upscaled, readback: true)
        try check(Array(pixels(upscaled)[16..<20]), [0, 0, 0, 255], "edge diagonal center")
        _ = try process(.bilinear, corner, upscaled, readback: true)
        try check(Array(pixels(upscaled)[16..<20]), [96, 96, 96, 255], "edge control")

        let boundary = try texture(4, 1, bytes: ([25, 25, 225, 225] as [UInt8]).flatMap {
            [$0, $0, $0, 255]
        })
        let edgeOutput = try texture(13, 1)
        _ = try process(.easu, boundary, edgeOutput, readback: true)
        let edgePixels = pixels(edgeOutput)
        try check(Array(edgePixels[0..<4]), [25, 25, 25, 255], "EASU dark edge")
        try check(Array(edgePixels[48..<52]), [225, 225, 225, 255], "EASU bright edge")
        guard stride(from: 0, to: edgePixels.count, by: 4).allSatisfy({ (25...225).contains(edgePixels[$0]) }) else {
            throw MotionFailure("EASU exceeded the source sample range")
        }

        let steps = try texture(4, 1, bytes: ([0, 50, 150, 255] as [UInt8]).flatMap {
            [$0, $0, $0, 255]
        })
        let sharpened = try texture(4, 1)
        let sharpenScratch = try texture(4, 1)
        _ = try process(.bilinear, steps, sharpened, readback: true,
                        intermediate: sharpenScratch, sharpness: 0.5)
        try check(pixels(sharpened), ([0, 44, 149, 255] as [UInt8]).flatMap {
            [$0, $0, $0, 255]
        }, "local envelope sharpening")
        let contrast = try texture(4, 1, bytes: ([40, 80, 140, 180] as [UInt8]).flatMap {
            [$0, $0, $0, 255]
        })
        _ = try process(.bilinear, contrast, sharpened, readback: true,
                        intermediate: sharpenScratch, sharpness: 1, sharpening: .rcas)
        try check(pixels(sharpened), ([30, 78, 144, 199] as [UInt8]).flatMap {
            [$0, $0, $0, 255]
        }, "RCAS contrast limits")
        do {
            _ = try process(.bilinear, small, small)
        } catch let error as MotionFailure where error.description == "Invalid spatial scaling resources or parameters" {
            print("PASS spatial pixel fixtures and alias rejection")
            return
        }
        throw MotionFailure("Aliased resources were accepted")
    }

    func reconstructSequence(
        input: URL, destination: URL, width: Int, height: Int, frames: Int
    ) throws {
        let handle = try FileHandle(forReadingFrom: input)
        defer { try? handle.close() }
        let output = try texture(width, height, format: .r8Unorm)
        let frameSize = width * height
        func next() throws -> [UInt8] {
            guard let data = try handle.read(upToCount: frameSize), data.count == frameSize else {
                throw MotionFailure("Truncated 8-bit luma sequence")
            }
            return Array(data)
        }

        var start = try next()
        var predicted = Data()
        let a = try texture(width, height, bytes: start, format: .r8Unorm)
        let b = try texture(width, height, format: .r8Unorm)
        let forward = try flow.makeLevels(source: a, target: b, count: 3)
        let reverse = try flow.makeLevels(source: b, target: a, count: 3)
        let region = MTLRegionMake2D(0, 0, width, height)
        for _ in 0..<(frames / 2) {
            _ = try next()
            let end = try next()
            for (texture, bytes) in [(a, start), (b, end)] {
                bytes.withUnsafeBytes {
                    texture.replace(region: region, mipmapLevel: 0,
                                    withBytes: $0.baseAddress!, bytesPerRow: width)
                }
            }
            guard let command = queue.makeCommandBuffer() else {
                throw MotionFailure("Could not create sequence command buffer")
            }
            try flow.encode(forward, in: command)
            try flow.encode(reverse, in: command)
            try flow.encodeInterpolation(forward: forward[0], reverse: reverse[0], output: output,
                                         time: 0.5, cut: false, in: command)
            if output.storageMode == .managed {
                guard let blit = command.makeBlitCommandEncoder() else {
                    throw MotionFailure("Could not synchronize reconstructed sequence")
                }
                blit.synchronize(resource: output)
                blit.endEncoding()
            }
            try submit(command)
            predicted.append(contentsOf: pixels(output, channels: 1))
            start = end
        }
        try predicted.write(to: destination, options: .withoutOverwriting)
    }

    func benchmarkFlow(iterations: Int) throws {
        print("input_width,input_height,sample,wall_ms,gpu_ms")
        for (width, height) in [(480, 270), (960, 540), (1920, 1080)] {
            func pattern(shift: Int) -> [UInt8] {
                (0..<(width * height)).map { i in
                    let x = (i % width) - shift
                    let y = i / width
                    return UInt8(truncatingIfNeeded: (x &* 197) ^ (y &* 81) ^ ((x &* y) >> 5))
                }
            }
            let a = try texture(width, height, bytes: pattern(shift: 0), format: .r8Unorm)
            let b = try texture(width, height, bytes: pattern(shift: 4), format: .r8Unorm)
            let output = try texture(width, height, format: .r8Unorm)
            let forward = try flow.makeLevels(source: a, target: b, count: 3)
            let reverse = try flow.makeLevels(source: b, target: a, count: 3)
            for sample in 0...iterations {
                let start = DispatchTime.now().uptimeNanoseconds
                guard let command = queue.makeCommandBuffer() else {
                    throw MotionFailure("Could not allocate flow benchmark command buffer")
                }
                try flow.encode(forward, in: command)
                try flow.encode(reverse, in: command)
                try flow.encodeInterpolation(forward: forward[0], reverse: reverse[0], output: output,
                                             time: 0.5, cut: false, in: command)
                try submit(command)
                let wall = Double(DispatchTime.now().uptimeNanoseconds - start) / 1_000_000
                let gpu = command.gpuEndTime > command.gpuStartTime && command.gpuStartTime > 0
                    ? String((command.gpuEndTime - command.gpuStartTime) * 1000) : ""
                if sample > 0 {
                    print("\(width),\(height),\(sample),\(wall),\(gpu)")
                }
            }
        }
    }

    func benchmark(iterations: Int) throws {
        let output = try texture(1920, 1080)
        print("filter,input_width,input_height,output_width,output_height,sample,wall_ms,gpu_ms")
        for (width, height) in [(960, 540), (1280, 720), (1600, 900)] {
            var data = [UInt8](repeating: 255, count: width * height * 4)
            for y in 0..<height {
                for x in 0..<width {
                    let i = (y * width + x) * 4
                    data[i] = UInt8(truncatingIfNeeded: x ^ y)
                    data[i + 1] = UInt8(truncatingIfNeeded: y)
                    data[i + 2] = UInt8(truncatingIfNeeded: x)
                }
            }
            let input = try texture(width, height, bytes: data)
            for filter in SpatialFilter.allCases {
                _ = try process(filter, input, output)
                for sample in 1...iterations {
                    let time = try process(filter, input, output)
                    let gpu = time.gpu.map { String($0) } ?? ""
                    print("\(filter.rawValue),\(width),\(height),1920,1080,\(sample),\(time.wall),\(gpu)")
                }
            }
        }
    }
}

do {
    let arguments = CommandLine.arguments
    let flowBenchmark = arguments.count == 4 && arguments[2] == "--flow-benchmark"
    let sequence = arguments.count == 8 && arguments[2] == "--luma-sequence"
    guard (2...3).contains(arguments.count) || flowBenchmark || sequence else {
        throw MotionFailure("Usage: spatial spatial.metallib [[--flow-benchmark] iterations: 1...200]")
    }
    var iterations: Int?
    if arguments.count >= 3 && !sequence {
        guard let count = Int(arguments[arguments.count - 1]), (1...200).contains(count) else {
            throw MotionFailure("Benchmark iterations must be an integer from 1 to 200")
        }
        iterations = count
    }
    guard let device = MTLCreateSystemDefaultDevice() else {
        fputs("SKIP no Metal device visible\n", stderr)
        exit(77)
    }
    guard let queue = device.makeCommandQueue() else {
        throw MotionFailure("Could not create Metal queue")
    }
    fputs("Metal device: \(device.name), registry ID: \(device.registryID)\n", stderr)
    let library = try device.makeLibrary(URL: URL(fileURLWithPath: arguments[1]))
    let flowEncoding: BlockFlow.Encoding = ProcessInfo.processInfo.environment["WEX_MOTION_BATCHED"] == "1"
        ? .batched : .separate
    fputs("Block flow encoding: \(flowEncoding.rawValue)\n", stderr)
    let probe = MotionProbe(device: device, queue: queue,
                            scaler: try SpatialScaler(device: device, library: library),
                            flow: try BlockFlow(device: device, library: library, encoding: flowEncoding))
    if sequence {
        guard let width = Int(arguments[4]), let height = Int(arguments[5]), let frames = Int(arguments[6]),
              (1...1920).contains(width), (1...1080).contains(height),
              (3...121).contains(frames), frames % 2 == 1 else {
            throw MotionFailure("Use --luma-sequence input.gray width height odd-frame-count output.gray")
        }
        try probe.reconstructSequence(input: URL(fileURLWithPath: arguments[3]),
                                      destination: URL(fileURLWithPath: arguments[7]),
                                      width: width, height: height, frames: frames)
    } else if let iterations {
        if flowBenchmark {
            try probe.benchmarkFlow(iterations: iterations)
        } else {
            try probe.benchmark(iterations: iterations)
        }
    } else {
        try probe.verify()
        try probe.verifyFlow()
        try probe.verifyVideoLuma()
    }
} catch {
    fputs("\(error)\n", stderr)
    exit(1)
}
