import Darwin
import Dispatch
import Foundation
import Metal

enum ProbeError: Error { case missingObject, timeout, badOutput, wrongAdmission, missingControl }

func required<T>(_ value: T?) throws -> T {
    guard let value else { throw ProbeError.missingObject }
    return value
}

func complete(_ command: MTLCommandBuffer) throws {
    let signal = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in signal.signal() }
    command.commit()
    guard signal.wait(timeout: .now() + 12) == .success else { throw ProbeError.timeout }
    guard command.status == .completed else { throw command.error ?? ProbeError.badOutput }
}

func copy(_ texture: MTLTexture, level: Int, size: Int, to buffer: MTLBuffer, at offset: Int = 0,
          using blit: MTLBlitCommandEncoder) {
    blit.copy(from: texture, sourceSlice: 0, sourceLevel: level, sourceOrigin: MTLOrigin(),
              sourceSize: MTLSize(width: size, height: size, depth: 1),
              to: buffer, destinationOffset: offset, destinationBytesPerRow: 256, destinationBytesPerImage: 0)
}

func renderControl(_ gpu: MTLDevice, library: MTLLibrary, queue: MTLCommandQueue) throws {
    let side = 16
    let descriptor = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm,
                                                             width: side, height: side, mipmapped: false)
    descriptor.storageMode = .private
    descriptor.usage = .renderTarget
    let color = try required(gpu.makeTexture(descriptor: descriptor))
    descriptor.pixelFormat = .depth32Float
    let depth = try required(gpu.makeTexture(descriptor: descriptor))
    let read = try required(gpu.makeBuffer(length: side * 256, options: .storageModeShared))
    let args = try required(gpu.makeBuffer(length: 16, options: .storageModePrivate))
    let generator = try gpu.makeComputePipelineState(function: required(library.makeFunction(name: "drawArguments")))
    var tint = SIMD4<Float>(0.5, 0.5, 0, 1)

    for palette in UInt32(0)...1 {
        let spec = try AscensionRenderPSO(vertex: "ascensionVertex",
                target: .rgba(fragment: "ascensionFragment", palette: palette, tintIndex: 0))
        let prepared = try spec.compile(on: gpu, library: library)
        do { _ = try prepared.pass(rendering: depth); throw ProbeError.wrongAdmission }
        catch AscensionRenderPSO.Failure.attachmentMismatch {}
        for indirect in [false, true] {
            let command = try required(queue.makeCommandBuffer())
            if indirect {
                let compute = try required(command.makeComputeCommandEncoder())
                compute.setComputePipelineState(generator)
                compute.setBuffer(args, offset: 0, index: 0)
                let one = MTLSize(width: 1, height: 1, depth: 1)
                compute.dispatchThreadgroups(one, threadsPerThreadgroup: one)
                compute.endEncoding()
            }
            let render = try required(command.makeRenderCommandEncoder(descriptor: prepared.pass(rendering: color)))
            render.setRenderPipelineState(prepared.state)
            render.setFragmentBytes(&tint, length: MemoryLayout<SIMD4<Float>>.stride, index: 0)
            if indirect {
                render.drawPrimitives(type: .triangle, indirectBuffer: args, indirectBufferOffset: 0)
            } else {
                render.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
            render.endEncoding()
            let blit = try required(command.makeBlitCommandEncoder())
            copy(color, level: 0, size: side, to: read, using: blit)
            blit.endEncoding()
            try complete(command)
            for y in 0..<side {
                for x in 0..<side {
                    let pixel = read.contents().advanced(by: y * 256 + x * 4).assumingMemoryBound(to: UInt8.self)
                    guard abs(Int(pixel[Int(palette)]) - 128) <= 1, pixel[1 - Int(palette)] == 0,
                          pixel[2] == 0, pixel[3] == 255 else { throw ProbeError.badOutput }
                }
            }
            print("PASS render-rgba palette=\(palette) indirect=\(indirect) pixels=256")
        }
    }

    let depthState = try AscensionRenderPSO(vertex: "ascensionVertex", target: .depth).compile(on: gpu, library: library)
    let depthSpec = MTLDepthStencilDescriptor()
    depthSpec.depthCompareFunction = .less
    depthSpec.isDepthWriteEnabled = true
    let command = try required(queue.makeCommandBuffer())
    let render = try required(command.makeRenderCommandEncoder(descriptor: depthState.pass(rendering: depth)))
    render.setRenderPipelineState(depthState.state)
    render.setDepthStencilState(try required(gpu.makeDepthStencilState(descriptor: depthSpec)))
    render.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    render.endEncoding()
    let blit = try required(command.makeBlitCommandEncoder())
    copy(depth, level: 0, size: side, to: read, using: blit)
    blit.endEncoding()
    try complete(command)
    for y in 0..<side {
        for x in 0..<side {
            let value = read.contents().advanced(by: y * 256 + x * 4).load(as: Float.self)
            guard abs(value - 0.25) <= 0.000001 else { throw ProbeError.badOutput }
        }
    }
    print("PASS render-depth samples=256")
    do {
        let wrong = try AscensionRenderPSO(vertex: "ascensionVertex",
            target: .rgba(fragment: "ascensionFragment", palette: 0, tintIndex: 1))
        _ = try wrong.compile(on: gpu, library: library)
        throw ProbeError.wrongAdmission
    } catch AscensionRenderPSO.Failure.reflectionMismatch {
        print("PASS rejected incorrect reflected fragment binding and attachment")
    }

    let strict = try AscensionRenderPSO(vertex: "ascensionVertex",
        target: .rgba(fragment: "ascensionFragment", palette: 0, tintIndex: 0), nativeICB: true)
    do {
        _ = try strict.compile(on: gpu, library: library)
        print("NATIVE-PSO-CREATED execution=unqualified")
    } catch {
        let error = error as NSError
        print("NATIVE-PSO-REJECTED domain=\(error.domain) code=\(error.code) reason=\(error.localizedDescription)")
    }
}

func runHeap(_ gpu: MTLDevice, library: MTLLibrary, queue: MTLCommandQueue) throws {
    let count = 256
    let length = count * 4
    let staging = try required(gpu.makeBuffer(length: length, options: .storageModeShared))
    let result = try required(gpu.makeBuffer(length: length, options: .storageModeShared))
    let words = staging.contents().bindMemory(to: UInt32.self, capacity: count)
    for i in 0..<count { words[i] = UInt32(i) ^ 0x400 }
    let pair = try FencedHeapBuffers(device: gpu, length: length)
    guard pair.input.heap != nil, pair.output.heap != nil,
          pair.input.hazardTrackingMode == .untracked, pair.output.hazardTrackingMode == .untracked else {
        throw ProbeError.missingControl
    }
    let pipeline = try gpu.makeComputePipelineState(function: required(library.makeFunction(name: "heapTransform")))
    let command = try required(queue.makeCommandBuffer())
    let upload = try required(command.makeBlitCommandEncoder())
    do { try pair.upload(pair.input, using: upload); throw ProbeError.wrongAdmission }
    catch FencedHeapBuffers.Failure.overlappingCopy {}
    try pair.upload(staging, using: upload)
    upload.endEncoding()
    let compute = try required(command.makeComputeCommandEncoder())
    compute.setComputePipelineState(pipeline)
    try pair.bind(using: compute)
    compute.dispatchThreadgroups(MTLSize(width: 8, height: 1, depth: 1),
                                 threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1))
    try pair.finish(using: compute)
    compute.endEncoding()
    let download = try required(command.makeBlitCommandEncoder())
    do { try pair.download(to: pair.output, using: download); throw ProbeError.wrongAdmission }
    catch FencedHeapBuffers.Failure.overlappingCopy {}
    try pair.download(to: result, using: download)
    download.endEncoding()
    try complete(command)
    let output = result.contents().bindMemory(to: UInt32.self, capacity: count)
    guard (0..<count).allSatisfy({ output[$0] == (UInt32($0) ^ 0x400) * 9 + 17 }) else {
        throw ProbeError.badOutput
    }
    do { _ = try FencedHeapBuffers(device: gpu, length: 0); throw ProbeError.wrongAdmission }
    catch FencedHeapBuffers.Failure.invalidLength {}
    print("PASS private-untracked-heap fences=2 verified_words=256")
}

func runPyramid(_ gpu: MTLDevice, queue: MTLCommandQueue) throws {
    let side = 8
    let upload = try required(gpu.makeBuffer(length: 256 * side, options: .storageModeShared))
    let allLevels = try required(gpu.makeBuffer(length: 4 * 256 * side, options: .storageModeShared))
    let viewResult = try required(gpu.makeBuffer(length: 4 * 256, options: .storageModeShared))
    let pyramid = try TexturePyramid(device: gpu, width: side, height: side)
    let view = try pyramid.view(of: 1..<2)
    guard pyramid.texture.mipmapLevelCount == 4, view.width == 4, view.height == 4,
          view.parent === pyramid.texture else { throw ProbeError.missingControl }
    do { _ = try pyramid.view(of: 4..<5); throw ProbeError.wrongAdmission }
    catch TexturePyramid.Failure.invalidView {}
    for y in 0..<side {
        for x in 0..<side {
            let pixel = upload.contents().advanced(by: y * 256 + x * 4).assumingMemoryBound(to: UInt8.self)
            pixel[0] = UInt8((x / 4 + 2 * (y / 4)) * 64)
            pixel[1] = 0
            pixel[2] = 0
            pixel[3] = 255
        }
    }
    let command = try required(queue.makeCommandBuffer())
    let blit = try required(command.makeBlitCommandEncoder())
    blit.copy(from: upload, sourceOffset: 0, sourceBytesPerRow: 256, sourceBytesPerImage: 0,
              sourceSize: MTLSize(width: side, height: side, depth: 1),
              to: pyramid.texture, destinationSlice: 0, destinationLevel: 0, destinationOrigin: MTLOrigin())
    try pyramid.generate(using: blit)
    for level in 0..<4 {
        copy(pyramid.texture, level: level, size: side >> level, to: allLevels, at: level * 256 * side, using: blit)
    }
    copy(view, level: 0, size: 4, to: viewResult, using: blit)
    blit.endEncoding()
    try complete(command)
    for level in 0..<4 {
        let size = side >> level
        for y in 0..<size {
            for x in 0..<size {
                let offset = y * 256 + x * 4
                let pixel = allLevels.contents().advanced(by: level * 256 * side + offset)
                    .assumingMemoryBound(to: UInt8.self)
                let expected = level == 3 ? 96 : (x / (size / 2) + 2 * (y / (size / 2))) * 64
                guard abs(Int(pixel[0]) - expected) <= 1, pixel[1] == 0, pixel[2] == 0, pixel[3] == 255 else {
                    throw ProbeError.badOutput
                }
                if level == 1, pixel.withMemoryRebound(to: UInt32.self, capacity: 1, { $0[0] }) !=
                    viewResult.contents().advanced(by: offset).load(as: UInt32.self) { throw ProbeError.badOutput }
            }
        }
    }
    print("PASS mipmap-levels=4 readback_pixels=85 view_alias_pixels=16")
}

let args = CommandLine.arguments
guard args.count == 4, let registry = UInt64(args[1].hasPrefix("0x") ? String(args[1].dropFirst(2)) : args[1], radix: 16),
      ["render", "heap", "pyramid"].contains(args[3]) else {
    print("usage: wex_ascension registry-id Ascension.metallib render|heap|pyramid")
    exit(2)
}
do {
    let gpu = try required(MTLCopyAllDevices().first(where: { $0.registryID == registry }))
    let queue = try required(gpu.makeCommandQueue())
    let library = try gpu.makeLibrary(URL: URL(fileURLWithPath: args[2]))
    switch args[3] {
    case "render": try renderControl(gpu, library: library, queue: queue)
    case "heap": try runHeap(gpu, library: library, queue: queue)
    default: try runPyramid(gpu, queue: queue)
    }
} catch {
    print("FAIL \(error)")
    exit(1)
}
