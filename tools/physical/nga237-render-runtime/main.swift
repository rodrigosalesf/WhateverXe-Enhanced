import Darwin
import Dispatch
import Foundation
import Metal
import WexRenderRuntime

private enum ProbeFailure: Error {
    case missingResource, completion, wrongAdmission, wrongPixel(x: Int, y: Int, actual: SIMD4<UInt8>, expected: SIMD4<UInt8>)
}

private func required<T>(_ value: T?) throws -> T {
    guard let value else { throw ProbeFailure.missingResource }
    return value
}

private func appendReadback(_ command: MTLCommandBuffer, texture: MTLTexture,
                            device: MTLDevice) throws -> MTLBuffer {
    let bytesPerRow = 256
    let buffer = try required(device.makeBuffer(length: bytesPerRow * texture.height, options: .storageModeShared))
    let blit = try required(command.makeBlitCommandEncoder())
    blit.copy(from: texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
              sourceSize: MTLSize(width: texture.width, height: texture.height, depth: 1),
              to: buffer, destinationOffset: 0, destinationBytesPerRow: bytesPerRow, destinationBytesPerImage: 0)
    blit.endEncoding()
    return buffer
}

private func verify(_ command: MTLCommandBuffer, _ buffer: MTLBuffer, side: Int,
                    colorAt: (Int, Int) -> SIMD4<UInt8>) throws {
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    command.commit()
    guard done.wait(timeout: .now() + 15) == .success, command.status == .completed else {
        throw command.error ?? ProbeFailure.completion
    }
    for y in 0..<side {
        for x in 0..<side {
            let color = buffer.contents().advanced(by: 256 * y + 4 * x).load(as: SIMD4<UInt8>.self)
            let expected = colorAt(x, y)
            guard color == expected else {
                throw ProbeFailure.wrongPixel(x: x, y: y, actual: color, expected: expected)
            }
        }
    }
}

private func run(on gpu: MTLDevice, library: MTLLibrary) throws {
    let queue = try required(gpu.makeCommandQueue())
    let side = 16
    let format = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: side,
                                                           height: side, mipmapped: false)
    format.usage = .renderTarget
    format.storageMode = .private
    let target = try required(gpu.makeTexture(descriptor: format))
    let replayTarget = try required(gpu.makeTexture(descriptor: format))
    let afterReset = try required(gpu.makeTexture(descriptor: format))
    let palettes = try (0...1).map { palette in
        try AscensionRenderPSO(
            vertex: "ascensionVertex",
            target: .rgba(fragment: "ascensionFragment", palette: UInt32(palette), tintIndex: 0)
        ).compile(on: gpu, library: library)
    }
    let tintOffset = WexRenderCommandList.tintOffsetAlignment
    let tint = try required(gpu.makeBuffer(length: tintOffset + MemoryLayout<SIMD4<Float>>.stride,
                                           options: .storageModeShared))
    tint.contents().storeBytes(of: SIMD4<Float>(1, 0, 0, 1), as: SIMD4<Float>.self)
    tint.contents().advanced(by: tintOffset).storeBytes(of: SIMD4<Float>(0, 1, 0, 1), as: SIMD4<Float>.self)
    var list = try WexRenderCommandList(device: gpu, capacity: 3)
    let full = MTLScissorRect(x: 0, y: 0, width: side, height: side)
    let overlap = MTLScissorRect(x: 4, y: 3, width: 8, height: 10)
    try list.record(at: 0, pipeline: palettes[0], tintBuffer: tint, scissor: full)
    try list.record(at: 2, pipeline: palettes[1], tintBuffer: tint,
                    tintOffset: tintOffset, scissor: overlap)

    do {
        try list.record(at: 2, pipeline: palettes[1], tintBuffer: tint, tintOffset: 16, scissor: full)
        throw ProbeFailure.wrongAdmission
    } catch WexRenderCommandList.Failure.invalidTint {}
    do {
        _ = try list.encode(1..<2, on: queue, rendering: target)
        throw ProbeFailure.wrongAdmission
    } catch WexRenderCommandList.Failure.emptyRange {}

    let first = try list.encode(0..<3, on: queue, rendering: target)
    let replay = try list.encode(0..<3, on: queue, rendering: replayTarget)
    let firstRead = try appendReadback(first, texture: target, device: gpu)
    let replayRead = try appendReadback(replay, texture: replayTarget, device: gpu)
    try list.reset(2..<3)
    let red = SIMD4<UInt8>(255, 0, 0, 255)
    let green = SIMD4<UInt8>(0, 255, 0, 255)
    for (command, read) in [(first, firstRead), (replay, replayRead)] {
        try verify(command, read, side: side) { x, y in
            (4..<12).contains(x) && (3..<13).contains(y) ? green : red
        }
    }

    let cleared = try list.encode(0..<3, on: queue, rendering: afterReset)
    let clearedRead = try appendReadback(cleared, texture: afterReset, device: gpu)
    try verify(cleared, clearedRead, side: side) { _, _ in red }
    let outOfBounds = MTLScissorRect(x: Int.max, y: 0, width: 2, height: 1)
    try list.record(at: 1, pipeline: palettes[1], tintBuffer: tint, scissor: outOfBounds)
    do {
        _ = try list.encode(0..<3, on: queue, rendering: target)
        throw ProbeFailure.wrongAdmission
    } catch WexRenderCommandList.Failure.invalidScissor {}

    print("PASS render-list transport=metal-render-encoder submissions=3 pixels=768 registry=0x\(String(gpu.registryID, radix: 16))")
}

let arguments = CommandLine.arguments
guard arguments.count == 3, let registry = UInt64(arguments[1].replacingOccurrences(of: "^0x", with: "",
    options: .regularExpression), radix: 16), registry > 0 else {
    fputs("usage: wex_render_list registry-id Ascension.metallib\n", stderr)
    exit(2)
}
do {
    let gpu = try required(MTLCopyAllDevices().first { $0.registryID == registry })
    try run(on: gpu, library: gpu.makeLibrary(URL: URL(fileURLWithPath: arguments[2])))
} catch {
    fputs("FAIL \(error)\n", stderr)
    exit(1)
}
