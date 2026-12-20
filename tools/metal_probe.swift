// WhateverXe Enhanced: user-space Metal smoke test. No kernel writes.
import Foundation
import Metal
import Dispatch
import Darwin
import IOSurface
import IOKit
import CoreVideo
import AVFoundation
import VideoToolbox

// Timings measure host submission-to-completion latency, not frame rate.
struct Timing {
    let hostMs: Double
    let gpuMs: Double?
}
func summarize(_ values: [Double]) -> (min: Double, median: Double, p95: Double, p99: Double, max: Double) {
    precondition(!values.isEmpty)
    let sorted = values.sorted()
    let n = sorted.count
    let median = (sorted[(n - 1) / 2] + sorted[n / 2]) / 2
    let p95 = sorted[(95 * n + 99) / 100 - 1]
    return (sorted[0], median, p95, sorted[(99 * n + 99) / 100 - 1], sorted[n - 1])
}
func report(_ stage: String, _ id: String, _ samples: [Timing]) {
    func line(_ metric: String, _ values: [Double]) {
        guard !values.isEmpty else {
            print("TIMING registry-id=0x\(id) stage=\(stage) metric=\(metric) unavailable")
            return
        }
        let s = summarize(values)
        print("TIMING registry-id=0x\(id) stage=\(stage) metric=\(metric) samples=\(values.count) " +
              String(format: "min-ms=%.3f median-ms=%.3f p95-ms=%.3f p99-ms=%.3f max-ms=%.3f",
                     s.min, s.median, s.p95, s.p99, s.max))
    }
    line("host-submit", samples.map { $0.hostMs })
    line("gpu", samples.compactMap { $0.gpuMs })
}
func completedTiming(_ command: MTLCommandBuffer, _ timeoutMessage: String) throws -> Timing {
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    let start = DispatchTime.now().uptimeNanoseconds
    command.commit()
    guard done.wait(timeout: .now() + .seconds(15)) == .success else {
        throw NSError(domain: "WhateverXeMetalProbe", code: 1,
                      userInfo: [NSLocalizedDescriptionKey: timeoutMessage])
    }
    let end = DispatchTime.now().uptimeNanoseconds
    guard command.status == .completed else {
        throw command.error ?? NSError(domain: "WhateverXeMetalProbe", code: 2,
                      userInfo: [NSLocalizedDescriptionKey: "command-failed"])
    }
    let gpuStart = command.gpuStartTime, gpuEnd = command.gpuEndTime
    let gpu: Double? = gpuStart.isFinite && gpuEnd.isFinite && gpuStart > 0 && gpuEnd > gpuStart
        ? (gpuEnd - gpuStart) * 1000 : nil
    return Timing(hostMs: Double(end - start) / 1_000_000, gpuMs: gpu)
}

let source = """
#include <metal_stdlib>
using namespace metal;
kernel void wex_probe(device uint *output [[buffer(0)]],
                      constant uint &seed [[buffer(1)]],
                      uint index [[thread_position_in_grid]]) {
    if (index < 256u) output[index] = (index * 17u) ^ 0x5a5au ^ seed;
}
"""

private func msl23() -> MTLCompileOptions {
    let options = MTLCompileOptions()
    options.languageVersion = .version2_3
    return options
}

func probe(_ device: MTLDevice, iterations: Int) throws -> [Timing] {
    func failure(_ message: String) -> NSError {
        NSError(domain: "WhateverXeMetalProbe", code: 1,
                userInfo: [NSLocalizedDescriptionKey: message])
    }
    let count = 256
    guard let queue = device.makeCommandQueue() else { throw failure("command-queue-unavailable") }
    let library = try device.makeLibrary(source: source, options: msl23())
    guard let function = library.makeFunction(name: "wex_probe") else { throw failure("function-unavailable") }
    let pipeline = try device.makeComputePipelineState(function: function)
    guard let output = device.makeBuffer(length: count * MemoryLayout<UInt32>.stride,
                                         options: .storageModeShared) else {
        throw failure("buffer-unavailable")
    }
    let values = output.contents().bindMemory(to: UInt32.self, capacity: count)
    var samples = [Timing]()
    for iteration in 0..<iterations {
        guard let command = queue.makeCommandBuffer(),
              let encoder = command.makeComputeCommandEncoder() else {
            throw failure("encoder-unavailable iteration=\(iteration + 1)")
        }
        var seed = UInt32(iteration)
        for index in 0..<count { values[index] = UInt32.max }
        encoder.setComputePipelineState(pipeline)
        encoder.setBuffer(output, offset: 0, index: 0)
        encoder.setBytes(&seed, length: MemoryLayout<UInt32>.size, index: 1)
        let width = max(1, min(pipeline.threadExecutionWidth, pipeline.maxTotalThreadsPerThreadgroup, count))
        // Use uniform groups even on devices without nonuniform dispatch support.
        encoder.dispatchThreadgroups(MTLSize(width: (count + width - 1) / width, height: 1, depth: 1),
                                     threadsPerThreadgroup: MTLSize(width: width, height: 1, depth: 1))
        encoder.endEncoding()
        let timing = try completedTiming(command, "compute-completion-timeout iteration=\(iteration + 1)")
        for index in 0..<count {
            let expected = (UInt32(index) * 17) ^ 0x5a5a ^ seed
            guard values[index] == expected else {
                throw failure("output-mismatch-at-index-\(index) iteration=\(iteration + 1)")
            }
        }
        samples.append(timing)
    }
    return samples
}

// Exercise the graphics compiler and raster pipeline independently of the
// compute probe. A private render target plus blit also checks GPU readback.
let renderSource = """
#include <metal_stdlib>
using namespace metal;
vertex float4 wex_vertex(uint index [[vertex_id]]) {
    const float2 positions[3] = {float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0)};
    return float4(positions[index], 0.0, 1.0);
}
fragment float4 wex_fragment(float4 position [[position]], constant uint &seed [[buffer(0)]]) {
    uint2 pixel = uint2(position.xy);
    return float4(float((pixel.x ^ seed) & 1u), float((pixel.y ^ (seed >> 1)) & 1u), 1.0, 1.0);
}
"""

func renderMismatch(_ bytes: UnsafePointer<UInt8>, width: Int, height: Int,
                    stride: Int, bgra: Bool, seed: Int) -> String? {
    for y in 0..<height {
        for x in 0..<width {
            let offset = y * stride + x * 4
            let red = UInt8(((x ^ seed) & 1) * 255)
            let green = UInt8(((y ^ (seed >> 1)) & 1) * 255)
            if bytes[offset] != (bgra ? 255 : red) || bytes[offset + 1] != green ||
                bytes[offset + 2] != (bgra ? red : 255) || bytes[offset + 3] != 255 {
                return "\(x),\(y)"
            }
        }
    }
    return nil
}

func renderReadback(_ path: String, device: MTLDevice, stride: Int, mismatch: String?) {
    let id = String(device.registryID, radix: 16)
    let status = mismatch.map { "pixel-mismatch-at=\($0)" } ?? "pixels-verified"
    print("READBACK registry-id=0x\(id) path=\(path) stride=\(stride) \(status)")
}

struct RenderCommandFailure: LocalizedError {
    let underlying: Error
    var errorDescription: String? { underlying.localizedDescription }
}

func probeRender(_ device: MTLDevice, iterations: Int, format: MTLPixelFormat = .rgba8Unorm,
                 backing: String = "private", width: Int = 16, height: Int = 16,
                 inspectPaths: Bool = false) throws -> [Timing] {
    func failure(_ message: String) -> NSError {
        NSError(domain: "WhateverXeMetalRenderProbe", code: 1,
                userInfo: [NSLocalizedDescriptionKey: message])
    }
    let rowBytes = (width * 4 + 255) / 256 * 256
    let bgra = format == .bgra8Unorm
    let library: MTLLibrary
    do { library = try device.makeLibrary(source: renderSource, options: msl23()) }
    catch { throw failure("render-shader-compilation: \(error.localizedDescription)") }
    guard let vertex = library.makeFunction(name: "wex_vertex"),
          let fragment = library.makeFunction(name: "wex_fragment") else {
        throw failure("render-functions-unavailable")
    }
    let descriptor = MTLRenderPipelineDescriptor()
    descriptor.vertexFunction = vertex
    descriptor.fragmentFunction = fragment
    descriptor.colorAttachments[0].pixelFormat = format
    let pipeline: MTLRenderPipelineState
    do { pipeline = try device.makeRenderPipelineState(descriptor: descriptor) }
    catch { throw failure("render-pipeline-compilation: \(error.localizedDescription)") }

    let textureDescriptor = MTLTextureDescriptor.texture2DDescriptor(
        pixelFormat: format, width: width, height: height, mipmapped: false)
    textureDescriptor.storageMode = backing == "private" ? .private : .shared
    textureDescriptor.usage = .renderTarget
    let surface: IOSurfaceRef?
    let texture: MTLTexture?
    if backing == "iosurface" {
        let stride = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, width * 4)
        let size = IOSurfaceAlignProperty(kIOSurfaceAllocSize, stride * height)
        let properties: [CFString: Any] = [
            kIOSurfaceWidth: width, kIOSurfaceHeight: height, kIOSurfaceBytesPerElement: 4,
            kIOSurfaceBytesPerRow: stride, kIOSurfaceAllocSize: size,
            kIOSurfacePixelFormat: kCVPixelFormatType_32BGRA
        ]
        guard let allocated = IOSurfaceCreate(properties as CFDictionary) else {
            throw failure("iosurface-allocation-unavailable")
        }
        surface = allocated
        texture = device.makeTexture(descriptor: textureDescriptor, iosurface: allocated, plane: 0)
    } else {
        surface = nil
        texture = device.makeTexture(descriptor: textureDescriptor)
    }
    guard let target = texture,
          let readback = device.makeBuffer(length: rowBytes * height, options: .storageModeShared),
          let queue = device.makeCommandQueue() else {
        throw failure("render-resource-allocation")
    }
    let pixels = readback.contents().bindMemory(to: UInt8.self, capacity: rowBytes * height)
    var samples = [Timing]()
    for iteration in 0..<iterations {
        guard let command = queue.makeCommandBuffer() else {
            throw failure("render-command-buffer-unavailable iteration=\(iteration + 1)")
        }
        var seed = UInt32(iteration)
        for offset in 0..<(rowBytes * height) { pixels[offset] = 0x7b }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].clearColor = MTLClearColorMake(0, 0, 0, 0)
        pass.colorAttachments[0].storeAction = .store
        guard let render = command.makeRenderCommandEncoder(descriptor: pass) else {
            throw failure("render-encoder-unavailable")
        }
        render.setRenderPipelineState(pipeline)
        render.setFragmentBytes(&seed, length: MemoryLayout<UInt32>.size, index: 0)
        render.setCullMode(.none)
        render.setViewport(MTLViewport(originX: 0, originY: 0, width: Double(width),
                                       height: Double(height), znear: 0, zfar: 1))
        render.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        render.endEncoding()
        guard let blit = command.makeBlitCommandEncoder() else {
            throw failure("blit-encoder-unavailable")
        }
        blit.copy(from: target, sourceSlice: 0, sourceLevel: 0,
                  sourceOrigin: MTLOrigin(x: 0, y: 0, z: 0),
                  sourceSize: MTLSize(width: width, height: height, depth: 1),
                  to: readback, destinationOffset: 0, destinationBytesPerRow: rowBytes,
                  destinationBytesPerImage: rowBytes * height)
        blit.endEncoding()
        let timing: Timing
        do {
            timing = try completedTiming(command, "render-completion-timeout iteration=\(iteration + 1)")
        } catch {
            throw RenderCommandFailure(underlying: error)
        }
        let staged = renderMismatch(pixels, width: width, height: height, stride: rowBytes,
                                    bgra: bgra, seed: Int(seed))
        if inspectPaths {
            renderReadback("staged", device: device, stride: rowBytes, mismatch: staged)
        }
        if inspectPaths && backing != "private" {
            var direct = [UInt8](repeating: 0x7b, count: rowBytes * height)
            let mismatch = direct.withUnsafeMutableBufferPointer { bytes -> String? in
                target.getBytes(bytes.baseAddress!, bytesPerRow: rowBytes,
                                from: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0)
                return renderMismatch(bytes.baseAddress!, width: width, height: height,
                                      stride: rowBytes, bgra: bgra, seed: Int(seed))
            }
            renderReadback("texture-getBytes", device: device, stride: rowBytes, mismatch: mismatch)
        }
        if let surface = surface {
            let lock = IOSurfaceLock(surface, .readOnly, nil)
            guard lock == 0 else { throw failure("iosurface-lock-failed: \(lock)") }
            let stride = IOSurfaceGetBytesPerRow(surface)
            let valid = stride >= width * 4 && IOSurfaceGetAllocSize(surface) / stride >= height
            let mismatch = valid ? renderMismatch(
                IOSurfaceGetBaseAddress(surface).assumingMemoryBound(to: UInt8.self),
                width: width, height: height, stride: stride, bgra: bgra, seed: Int(seed)) : nil
            let unlock = IOSurfaceUnlock(surface, .readOnly, nil)
            guard unlock == 0 else { throw failure("iosurface-unlock-failed: \(unlock)") }
            guard valid else { throw failure("iosurface-invalid-layout") }
            renderReadback("iosurface", device: device, stride: stride, mismatch: mismatch)
            if let mismatch = mismatch { throw failure("iosurface-pixel-mismatch-at-\(mismatch)") }
        }
        if let mismatch = staged {
            throw failure("render-pixel-mismatch-at-\(mismatch) iteration=\(iteration + 1)")
        }
        samples.append(timing)
    }
    return samples
}

// Advanced diagnostics are opt-in: preserve the default E4 workload and CLI.
// Buffer-backed textures test alias visibility across CPU writes, GPU reads
// and command completion. Do not silently replace a rejected linear texture.
let linearSource = """
#include <metal_stdlib>
using namespace metal;
kernel void wex_linear(texture2d<uint, access::read> input [[texture(0)]],
                       device uint *output [[buffer(0)]],
                       uint i [[thread_position_in_grid]]) {
    if (i < 64u) output[i] = input.read(uint2(i % 8u, i / 8u)).r;
}
"""

func linearValue(_ index: Int, _ seed: UInt32) -> UInt32 {
    (UInt32(index) &* 0x10203) ^ seed ^ 0x12345678
}
func advancedFailure(_ message: String) -> NSError {
    NSError(domain: "WhateverXeAdvancedMetalProbe", code: 1,
            userInfo: [NSLocalizedDescriptionKey: message])
}
func probeLinearTexture(_ device: MTLDevice, iterations: Int) throws -> [Timing] {
    let width = 8, height = 8, count = 64
    let format = MTLPixelFormat.r32Uint
    let alignment = device.minimumLinearTextureAlignment(for: format)
    guard alignment > 0 && alignment <= 65536 else {
        throw advancedFailure("linear-texture-alignment-unavailable")
    }
    let rowBytes = ((width * 4 + alignment - 1) / alignment) * alignment
    let desc = MTLTextureDescriptor.texture2DDescriptor(
        pixelFormat: format, width: width, height: height, mipmapped: false)
    desc.storageMode = .shared
    desc.usage = .shaderRead
    guard let backing = device.makeBuffer(length: rowBytes * height, options: .storageModeShared),
          let texture = backing.makeTexture(descriptor: desc, offset: 0, bytesPerRow: rowBytes),
          let output = device.makeBuffer(length: count * 4, options: .storageModeShared),
          let queue = device.makeCommandQueue() else {
        throw advancedFailure("linear-texture-resource-unavailable")
    }
    let library = try device.makeLibrary(source: linearSource, options: msl23())
    guard let function = library.makeFunction(name: "wex_linear") else {
        throw advancedFailure("linear-texture-function-unavailable")
    }
    let pipeline = try device.makeComputePipelineState(function: function)
    let values = output.contents().bindMemory(to: UInt32.self, capacity: count)
    var samples = [Timing]()
    for iteration in 0..<iterations {
        let seed = UInt32(iteration)
        for y in 0..<height {
            let row = backing.contents().advanced(by: y * rowBytes)
            for x in 0..<width {
                row.storeBytes(of: linearValue(y * width + x, seed), toByteOffset: x * 4, as: UInt32.self)
            }
        }
        for i in 0..<count { values[i] = ~linearValue(i, seed) }
        guard let command = queue.makeCommandBuffer(),
              let encoder = command.makeComputeCommandEncoder() else {
            throw advancedFailure("linear-texture-encoder-unavailable")
        }
        encoder.setComputePipelineState(pipeline)
        encoder.setTexture(texture, index: 0)
        encoder.setBuffer(output, offset: 0, index: 0)
        let group = max(1, min(pipeline.threadExecutionWidth, pipeline.maxTotalThreadsPerThreadgroup, count))
        encoder.dispatchThreadgroups(MTLSize(width: (count + group - 1) / group, height: 1, depth: 1),
                                     threadsPerThreadgroup: MTLSize(width: group, height: 1, depth: 1))
        encoder.endEncoding()
        let timing = try completedTiming(command, "linear-texture-timeout iteration=\(iteration + 1)")
        for i in 0..<count {
            guard values[i] == linearValue(i, seed) else {
                throw advancedFailure("linear-texture-mismatch index=\(i) iteration=\(iteration + 1)")
            }
        }
        samples.append(timing)
    }
    return samples
}

// A constant RGBA8 image must survive filtering exactly at every mip level.
// Distinct iteration colors and poisoned readback prevent stale-result passes.
// One upload, mip generation and all copies are ordered on a single blit encoder.
func mipColor(_ iteration: Int) -> [UInt8] {
    [UInt8(truncatingIfNeeded: iteration), UInt8(truncatingIfNeeded: iteration >> 8), 173, 255]
}
func probeMipmaps(_ device: MTLDevice, iterations: Int) throws -> [Timing] {
    let side = 8, rowBytes = 256, levelBytes = 2048, levels = 4
    let desc = MTLTextureDescriptor.texture2DDescriptor(
        pixelFormat: .rgba8Unorm, width: side, height: side, mipmapped: true)
    desc.storageMode = .private
    desc.usage = .shaderRead
    guard let texture = device.makeTexture(descriptor: desc), texture.mipmapLevelCount == levels,
          let upload = device.makeBuffer(length: levelBytes, options: .storageModeShared),
          let readback = device.makeBuffer(length: levelBytes * levels, options: .storageModeShared),
          let queue = device.makeCommandQueue() else {
        throw advancedFailure("mipmap-resource-unavailable")
    }
    let input = upload.contents().bindMemory(to: UInt8.self, capacity: levelBytes)
    let output = readback.contents().bindMemory(to: UInt8.self, capacity: levelBytes * levels)
    var samples = [Timing]()
    for iteration in 0..<iterations {
        let color = mipColor(iteration)
        for y in 0..<side {
            for x in 0..<side {
                for channel in 0..<4 { input[y * rowBytes + x * 4 + channel] = color[channel] }
            }
        }
        for i in 0..<(levelBytes * levels) { output[i] = 0x5c }
        guard let command = queue.makeCommandBuffer(),
              let blit = command.makeBlitCommandEncoder() else {
            throw advancedFailure("mipmap-blit-unavailable")
        }
        let origin = MTLOrigin(x: 0, y: 0, z: 0)
        blit.copy(from: upload, sourceOffset: 0, sourceBytesPerRow: rowBytes,
                  sourceBytesPerImage: levelBytes,
                  sourceSize: MTLSize(width: side, height: side, depth: 1),
                  to: texture, destinationSlice: 0, destinationLevel: 0, destinationOrigin: origin)
        blit.generateMipmaps(for: texture)
        for level in 0..<levels {
            let size = side >> level
            blit.copy(from: texture, sourceSlice: 0, sourceLevel: level,
                      sourceOrigin: origin, sourceSize: MTLSize(width: size, height: size, depth: 1),
                      to: readback, destinationOffset: level * levelBytes,
                      destinationBytesPerRow: rowBytes, destinationBytesPerImage: levelBytes)
        }
        blit.endEncoding()
        let timing = try completedTiming(command, "mipmap-timeout iteration=\(iteration + 1)")
        for level in 0..<levels {
            let size = side >> level
            for y in 0..<size {
                for x in 0..<size {
                    for channel in 0..<4 {
                        let offset = level * levelBytes + y * rowBytes + x * 4 + channel
                        guard output[offset] == color[channel] else {
                            throw advancedFailure("mipmap-mismatch level=\(level) x=\(x) y=\(y) channel=\(channel) iteration=\(iteration + 1)")
                        }
                    }
                }
            }
        }
        samples.append(timing)
    }
    return samples
}

enum PlaneImport {
    case coreVideo, direct, reuse

    init(_ option: String) {
        if option.hasSuffix("-direct-reuse") { self = .reuse }
        else if option.hasSuffix("-direct") { self = .direct }
        else { self = .coreVideo }
    }
}

private struct PlaneCacheBudget {
    static let mebibyte = 1024 * 1024
    let policy: String
    private(set) var bytes: Int
    private var recent: [(id: IOSurfaceID, size: Int)] = []

    init(_ setting: String?) throws {
        policy = setting ?? "64"
        if policy == "adaptive" {
            bytes = 64 * Self.mebibyte
        } else if let size = Int(policy), [32, 64, 96, 128].contains(size) {
            bytes = size * Self.mebibyte
        } else {
            throw advancedFailure("planar-cache-budget (32, 64, 96, 128 or adaptive)")
        }
    }

    mutating func recordMiss(_ id: IOSurfaceID, size: Int) {
        let ceiling = 96 * Self.mebibyte
        guard policy == "adaptive", size > 0, size <= ceiling else { return }
        // Increase the allowance only when an evicted allocation comes back.
        // IDs guide sizing only; cached views still own the exact IOSurface.
        let repeatMiss = recent.contains { $0.id == id }
        recent.removeAll { $0.id == id }
        if recent.count == 4 { recent.removeFirst() }
        recent.append((id, size))
        if repeatMiss {
            bytes = max(bytes, min(ceiling, recent.reduce(0) { $0 + $1.size }))
        }
    }
}

// Explicit contract: completed, progressive, video-range BT.709 SDR input.
// The serial producer owns the destination, submission and presentation.
// Retain the source and both views until Metal finishes reading the planes.
final class Planar709 {
    private let cache: CVMetalTextureCache?
    private let pipeline: MTLComputePipelineState
    private let quad: Bool
    private let tuned: Bool
    private let importer: PlaneImport
    private struct Import {
        let surface: IOSurfaceRef
        let surfaceID: IOSurfaceID
        let size: Int
        let luma: MTLTexture
        let chroma: MTLTexture
    }
    // Metal views retain their IOSurfaces. Bound that residency independently
    // of command slots, without retaining decoder-owned CVPixelBuffer objects.
    private var budget: PlaneCacheBudget?
    private let entryLimit = 4
    private var imports: [Import] = []
    private var hits = 0
    private var misses = 0
    let wide: Bool
    init(_ device: MTLDevice, quad: Bool = false, tuned: Bool = false, wide: Bool = false,
         importer: PlaneImport = .coreVideo) throws {
        self.wide = wide
        self.tuned = tuned
        self.quad = quad
        var created: CVMetalTextureCache?
        self.importer = importer
        budget = importer == .reuse ?
            try PlaneCacheBudget(ProcessInfo.processInfo.environment["WEX_IOSURFACE_CACHE_MIB"]) : nil
        if importer == .coreVideo {
            guard CVMetalTextureCacheCreate(nil, nil, device, nil, &created) == kCVReturnSuccess,
                  created != nil else { throw advancedFailure("planar-cache") }
        }
        cache = created
        let source = """
        #include <metal_stdlib>
        using namespace metal;
        kernel void convert709(texture2d<float, access::read> y [[texture(0)]],
                               texture2d<float, access::read> uv [[texture(1)]],
                               device uchar4 *out [[buffer(0)]],
                               constant float &scale [[buffer(1)]],
                               constant float4 &coeff [[buffer(2)]],
                               uint2 p [[thread_position_in_grid]]) {
            if (p.x >= y.get_width() || p.y >= y.get_height()) return;
            float l = (y.read(p).r * scale - 16.0f) / 219.0f;
            float2 c = (uv.read(p / 2u).rg * scale - 128.0f) / 224.0f;
            float3 rgb = l + float3(coeff.x*c.y, coeff.y*c.x+coeff.z*c.y, coeff.w*c.x);
            out[p.y*y.get_width()+p.x] = uchar4(uchar3(round(saturate(rgb)*255.0f)), 255);
        }
        """
        let quadSource = """
        #include <metal_stdlib>
        using namespace metal;
        kernel void convert709(texture2d<float, access::read> y [[texture(0)]],
                               texture2d<float, access::read> uv [[texture(1)]],
                               device uchar4 *out [[buffer(0)]],
                               constant float &scale [[buffer(1)]],
                               constant float4 &coeff [[buffer(2)]],
                               uint2 block [[thread_position_in_grid]]) {
            if (block.x >= uv.get_width() || block.y >= uv.get_height()) return;
            float2 c = (uv.read(block).rg * scale - 128.0f) / 224.0f;
            float3 delta = float3(coeff.x*c.y, coeff.y*c.x+coeff.z*c.y, coeff.w*c.x);
            for (uint j = 0; j < 2; ++j) {
                for (uint i = 0; i < 2; ++i) {
                    uint2 p = block * 2u + uint2(i,j);
                    float l = (y.read(p).r * scale - 16.0f) / 219.0f;
                    out[p.y*y.get_width()+p.x] = uchar4(uchar3(round(saturate(l+delta)*255.0f)), 255);
                }
            }
        }
        """
        let library = try device.makeLibrary(source: quad ? quadSource : source, options: msl23())
        guard let fn = library.makeFunction(name: "convert709") else { throw advancedFailure("planar-function") }
        pipeline = try device.makeComputePipelineState(function: fn)
    }

    func encode(_ image: CVPixelBuffer, into output: MTLBuffer, on command: MTLCommandBuffer) throws {
        let width = CVPixelBufferGetWidth(image), height = CVPixelBufferGetHeight(image)
        let format = CVPixelBufferGetPixelFormatType(image)
        let ten = format == kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange
        guard ten || format == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
              command.device === pipeline.device, output.device === pipeline.device,
              command.status == .notEnqueued, let backing = CVPixelBufferGetIOSurface(image),
              CVPixelBufferGetPlaneCount(image) == 2, (2...3840).contains(width),
              (2...2160).contains(height), width % 2 == 0, height % 2 == 0,
              output.length >= width * height * 4 else { throw advancedFailure("planar-input") }
        for plane in 0..<2 {
            guard CVPixelBufferGetWidthOfPlane(image, plane) == width >> plane,
                  CVPixelBufferGetHeightOfPlane(image, plane) == height >> plane else {
                throw advancedFailure("planar-geometry-\(plane)")
            }
        }
        let surface = backing.takeUnretainedValue()
        let surfaceID = importer == .coreVideo ? 0 : IOSurfaceGetID(surface)
        func view(_ plane: Int, _ pixel: MTLPixelFormat) throws -> (CVMetalTexture?, MTLTexture) {
            let w = width >> plane, h = height >> plane
            if let cache {
                var ref: CVMetalTexture?
                guard CVMetalTextureCacheCreateTextureFromImage(nil, cache, image, nil, pixel,
                                                                w, h, plane, &ref) == kCVReturnSuccess,
                      let ref, let texture = CVMetalTextureGetTexture(ref) else {
                    throw advancedFailure("planar-view-\(plane)")
                }
                return (ref, texture)
            }

            // Bind the same Core Video allocation without a CPU mapping or upload.
            let elementBytes = (ten ? 2 : 1) << plane
            guard IOSurfaceGetPlaneCount(surface) == 2,
                  IOSurfaceGetWidthOfPlane(surface, plane) == w,
                  IOSurfaceGetHeightOfPlane(surface, plane) == h,
                  IOSurfaceGetBytesPerElementOfPlane(surface, plane) == elementBytes,
                  IOSurfaceGetBytesPerRowOfPlane(surface, plane) >= w * elementBytes else {
                throw advancedFailure("planar-iosurface-layout-\(plane)")
            }
            let desc = MTLTextureDescriptor.texture2DDescriptor(
                pixelFormat: pixel, width: w, height: h, mipmapped: false)
            desc.storageMode = .shared
            desc.usage = .shaderRead
            guard let texture = pipeline.device.makeTexture(descriptor: desc, iosurface: surface, plane: plane),
                  let imported = texture.iosurface, IOSurfaceGetID(imported) == surfaceID,
                  texture.iosurfacePlane == plane else {
                throw advancedFailure("planar-iosurface-view-\(plane)")
            }
            return (nil, texture)
        }
        let yFormat: MTLPixelFormat = ten ? .r16Unorm : .r8Unorm
        let uvFormat: MTLPixelFormat = ten ? .rg16Unorm : .rg8Unorm
        let y: (CVMetalTexture?, MTLTexture)
        let uv: (CVMetalTexture?, MTLTexture)
        if importer == .reuse,
           let index = imports.firstIndex(where: { $0.surfaceID == surfaceID }),
           imports[index].luma.width == width, imports[index].luma.height == height,
           imports[index].luma.pixelFormat == yFormat, imports[index].chroma.pixelFormat == uvFormat {
            // Both views were validated on insertion. The cached IOSurface
            // reference keeps the allocation identity live until eviction.
            let cached = imports.remove(at: index)
            imports.append(cached)
            hits += 1
            y = (nil, cached.luma)
            uv = (nil, cached.chroma)
        } else {
            y = try view(0, yFormat)
            uv = try view(1, uvFormat)
            if importer == .reuse {
                misses += 1
                let size = IOSurfaceGetAllocSize(surface)
                budget?.recordMiss(surfaceID, size: size)
                if let budget, size > 0 && size <= budget.bytes {
                    imports.removeAll { $0.surfaceID == surfaceID }
                    while imports.count >= entryLimit || imports.reduce(size, { $0 + $1.size }) > budget.bytes {
                        imports.removeFirst()
                    }
                    imports.append(Import(surface: surface, surfaceID: surfaceID, size: size,
                                          luma: y.1, chroma: uv.1))
                }
            }
        }
        guard let encoder = command.makeComputeCommandEncoder() else { throw advancedFailure("planar-encoder") }
        encoder.setComputePipelineState(pipeline)
        encoder.setTexture(y.1, index: 0)
        encoder.setTexture(uv.1, index: 1)
        encoder.setBuffer(output, offset: 0, index: 0)
        // P010 stores ten-bit codes in the high bits of each UInt16.
        var scale: Float = ten ? 65535.0 / 256.0 : 255.0
        encoder.setBytes(&scale, length: MemoryLayout<Float>.size, index: 1)
        // Limited range Y'CbCr to R'G'B' in the source primaries. No HDR or gamut conversion.
        var coefficients: SIMD4<Float> = wide ? SIMD4(1.4746, -0.164553, -0.571353, 1.8814)
                                              : SIMD4(1.5748, -0.187324, -0.468124, 1.8556)
        encoder.setBytes(&coefficients, length: MemoryLayout<SIMD4<Float>>.stride, index: 2)
        let step = quad ? 2 : 1
        let groupWidth = tuned ? min(pipeline.threadExecutionWidth, pipeline.maxTotalThreadsPerThreadgroup) : 8
        let groupHeight = tuned ? max(1, min(128, pipeline.maxTotalThreadsPerThreadgroup) / groupWidth) : 8
        let groups = MTLSize(width: (width/step+groupWidth-1)/groupWidth, height: (height/step+groupHeight-1)/groupHeight, depth: 1)
        encoder.dispatchThreadgroups(groups, threadsPerThreadgroup: MTLSize(width: groupWidth, height: groupHeight, depth: 1))
        encoder.endEncoding()
        command.addCompletedHandler { _ in withExtendedLifetime((image, y, uv, output)) {} }
    }

    func reportImports() {
        switch importer {
        case .coreVideo: break
        case .direct: print("plane-import=iosurface-direct")
        case .reuse:
            print("plane-import=iosurface-direct-reuse")
            print("plane-cache hits=\(hits) misses=\(misses) retained=\(imports.count)")
            if let budget {
                let retained = imports.reduce(0) { $0 + $1.size }
                print("plane-cache-budget policy=\(budget.policy) limitBytes=\(budget.bytes) retainedBytes=\(retained)")
            }
        }
    }
}

func probePlanes(_ device: MTLDevice, iterations: Int, quad: Bool, importer: PlaneImport) throws -> [Timing] {
    let width = 130, height = 66
    let converter = try Planar709(device, quad: quad, importer: importer)
    guard let queue = device.makeCommandQueue(),
          let out = device.makeBuffer(length: width*height*4, options: .storageModeShared)
    else { throw advancedFailure("planar-output") }
    var timings: [Timing] = []
    for ten in [false, true] {
        let format = ten ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
        let attrs: [String: Any] = [kCVPixelBufferMetalCompatibilityKey as String: true,
                     kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()]
        var buffer: CVPixelBuffer?
        guard CVPixelBufferCreate(nil, width, height, format, attrs as CFDictionary, &buffer) == kCVReturnSuccess,
              let buffer else { throw advancedFailure("planar-allocation") }
        for iteration in 0..<iterations {
            // CPU writes only generate the fixture. Conversion never locks the input.
            guard CVPixelBufferLockBaseAddress(buffer, []) == kCVReturnSuccess else { throw advancedFailure("planar-lock") }
            func fill() throws {
                for plane in 0...1 {
                    guard let base = CVPixelBufferGetBaseAddressOfPlane(buffer, plane) else { throw advancedFailure("planar-address") }
                    let pitch = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane)
                    guard pitch >= width * (ten ? 2 : 1) else { throw advancedFailure("planar-pitch") }
                    for row in 0..<(height >> plane) {
                        for x in 0..<width {
                            let swap = (x/2 + row + iteration)%2 != 0
                            let chroma = ((x%2 == 0) != swap) ? 160 : 96
                            let code = plane == 0 ? ((x+row+iteration)%2 == 0 ? 64 : 180) : chroma
                            let dst = base.advanced(by: row*pitch)
                            if ten { dst.storeBytes(of: UInt16(code*256+192), toByteOffset: 2*x, as: UInt16.self) }
                            else { dst.storeBytes(of: UInt8(code), toByteOffset: x, as: UInt8.self) }
                        }
                    }
                }
            }
            do { try fill() } catch { CVPixelBufferUnlockBaseAddress(buffer, []); throw error }
            guard CVPixelBufferUnlockBaseAddress(buffer, []) == kCVReturnSuccess,
                  let command = queue.makeCommandBuffer() else { throw advancedFailure("planar-command") }
            out.contents().initializeMemory(as: UInt8.self, repeating: 0, count: out.length)
            try converter.encode(buffer, into: out, on: command)
            timings.append(try completedTiming(command, "planar-timeout"))
            let bytes = out.contents().assumingMemoryBound(to: UInt8.self)
            for i in 0..<(width*height) {
                let dark = (i%width + i/width + iteration)%2 == 0
                let swap = ((i%width)/2 + (i/width)/2 + iteration)%2 != 0
                let expected: [Int]
                if ten {
                    expected = swap ? (dark ? [115,46,0,255] : [251,181,126,255])
                                    : (dark ? [1,66,126,255] : [136,202,255,255])
                } else {
                    expected = swap ? (dark ? [113,46,0,255] : [248,181,123,255])
                                    : (dark ? [0,66,123,255] : [134,201,255,255])
                }
                for channel in 0...3 where abs(Int(bytes[i*4+channel])-expected[channel]) > 1 {
                    throw advancedFailure("planar-pixel-\(i)-\(channel)-ten-\(ten)")
                }
            }
        }
    }
    converter.reportImports()
    return timings
}

// The serial producer owns submissions. A decoder callback can run inline or
// on a VT worker. It never blocks on Metal, the reader or a second callback.
// A late duplicate must still invalidate the run after its slot was recycled.
private final class DeliveryAudit: @unchecked Sendable {
    private let lock = NSLock()
    private var duplicate = false
    func invalidate() {
        lock.lock()
        duplicate = true
        lock.unlock()
    }
    var valid: Bool {
        lock.lock()
        defer { lock.unlock() }
        return !duplicate
    }
}

private final class DecodeTicket: @unchecked Sendable {
    private let lock = NSLock()
    private var compressed: CMSampleBuffer?
    private let audit: DeliveryAudit
    init(_ input: CMSampleBuffer, audit: DeliveryAudit) {
        compressed = input
        self.audit = audit
    }
    private var arrivalNS: UInt64 = 0
    private var calls = 0
    private var image: CVPixelBuffer?
    private let ready = DispatchSemaphore(value: 0)
    func receive(_ result: CVPixelBuffer?) {
        lock.lock()
        calls += 1
        if calls == 1 {
            arrivalNS = DispatchTime.now().uptimeNanoseconds
            image = result
        } else { audit.invalidate() }
        lock.unlock()
        ready.signal()
    }
    func take() throws -> (CVPixelBuffer, UInt64) {
        guard ready.wait(timeout: .now() + 10) == .success else { throw advancedFailure("decode-timeout") }
        lock.lock()
        defer { lock.unlock() }
        guard calls == 1, let result = image else { throw advancedFailure("decode-callback") }
        image = nil
        compressed = nil
        return (result, arrivalNS)
    }
    var deliveredOnce: Bool {
        lock.lock()
        defer { lock.unlock() }
        return calls == 1 && image == nil
    }
}

// Collected only on checked frames, on the serial retirement path.
// All accepted 8-bit deltas are 0 or 1, so absolute and squared sums agree.
private final class RGBStats {
    var channels = 0, ones = 0, clipped = 0
    func report() {
        guard channels > 0 else { return }
        let mae = Double(ones) / Double(channels)
        let psnr = ones == 0 ? "infinite" : String(10 * log10(65025.0 / mae))
        print("RGB grid=9x9 channels=\(channels) abs1=\(ones) max=\(min(1, ones)) mae=\(mae) psnrDB=\(psnr) referenceOutOfRange=\(clipped)")
    }
}

// Reuse RGBA storage only after the exact command for that slot completes.
// Completion captures the semaphore alone, avoiding a command/slot cycle.
private final class VideoSlot {
    let output: MTLBuffer
    private let done = DispatchSemaphore(value: 0)
    private var last: MTLCommandBuffer?
    private(set) var lastGPUMs: Double?
    private var picture: CVPixelBuffer?
    private var wide = false
    init(device: MTLDevice, bytes: Int) throws {
        guard let storage = device.makeBuffer(length: bytes, options: .storageModeShared)
        else { throw advancedFailure("video-output") }
        output = storage
    }
    func submit(_ image: CVPixelBuffer, converter: Planar709, command: MTLCommandBuffer) throws {
        guard last == nil, command.status == .notEnqueued else { throw advancedFailure("video-busy") }
        try converter.encode(image, into: output, on: command)
        let signal = done
        command.addCompletedHandler { _ in signal.signal() }
        wide = converter.wide
        picture = image
        last = command
    }
    func finish(check: Bool, stats: RGBStats? = nil) throws -> Bool {
        guard let command = last else { return false }
        guard done.wait(timeout: .now() + 15) == .success, command.status == .completed,
              let image = picture else { throw advancedFailure("video-gpu") }
        let start = command.gpuStartTime, end = command.gpuEndTime
        lastGPUMs = start > 0 && end > start ? (end - start) * 1000 : nil
        if check { try verifyRGB(image, output, wide: wide, stats: stats) }
        last = nil
        picture = nil
        return true
    }
}

// Validation only. Never lock or read pixel storage in the throughput run.
private func verifyRGB(_ image: CVPixelBuffer, _ output: MTLBuffer, wide: Bool, stats: RGBStats?) throws {
    let kr = wide ? 0.2627 : 0.2126, kb = wide ? 0.0593 : 0.0722
    guard CVPixelBufferLockBaseAddress(image, .readOnly) == kCVReturnSuccess else {
        throw advancedFailure("video-lock")
    }
    defer { CVPixelBufferUnlockBaseAddress(image, .readOnly) }
    let ten = CVPixelBufferGetPixelFormatType(image) == kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange
    let width = CVPixelBufferGetWidth(image), height = CVPixelBufferGetHeight(image)
    let rgba = output.contents().assumingMemoryBound(to: UInt8.self)
    func code(_ plane: Int, _ x: Int, _ y: Int) throws -> Double {
        let stride = CVPixelBufferGetBytesPerRowOfPlane(image, plane)
        guard stride >= width * (ten ? 2 : 1), let base = CVPixelBufferGetBaseAddressOfPlane(image, plane)
        else { throw advancedFailure("video-stride") }
        let row = base.advanced(by: y * stride)
        if ten { return Double(row.load(fromByteOffset: x * 2, as: UInt16.self) >> 6) / 4 }
        return Double(row.load(fromByteOffset: x, as: UInt8.self))
    }
    for j in 0...8 {
        for i in 0...8 {
            let x = i * (width - 1) / 8, y = j * (height - 1) / 8
            let l = (try code(0, x, y) - 16) / 219
            let u = (try code(1, x & ~1, y/2) - 128) / 224
            let v = (try code(1, x | 1, y/2) - 128) / 224
            let red = l + 2 * (1 - kr) * v
            let blue = l + 2 * (1 - kb) * u
            let green = (l - kr * red - kb * blue) / (1 - kr - kb)
            for (c, value) in [red, green, blue, 1.0].enumerated() {
                let expected = Int((max(0.0, min(1.0, value)) * 255).rounded())
                let delta = abs(Int(rgba[4 * (y * width + x) + c]) - expected)
                if c < 3, let stats {
                    stats.channels += 1
                    stats.ones += delta
                    if value < 0 || value > 1 { stats.clipped += 1 }
                }
                guard delta <= 1 else {
                    throw advancedFailure("video-pixel-\(x)-\(y)-\(c)")
                }
            }
        }
    }
}

// The scheduler is independent of the graphics APIs so the host tests can
// check actual slot ownership and drain behavior without a Metal device.
private func videoWindow(frames: Int, depth: Int,
                         decode: (Int, Int) throws -> Void,
                         convert: (Int, Int) throws -> Void) rethrows {
    // Keep one decoded picture ahead when possible. With three slots
    // a new decode can start while the first Metal command is outstanding.
    let lead = depth > 1 ? 1 : 0
    for cursor in 0..<(frames + lead) {
        if cursor < frames { try decode(cursor, cursor % depth) }
        if cursor >= lead {
            let index = cursor - lead
            try convert(index, index % depth)
        }
    }
}

// In the original coupled window, depth three leaves room for the next decode while filling a pair.
// A shorter window would wait on its own uncommitted command.
private func closeCommand(_ index: Int, _ frames: Int, _ pair: Bool) -> Bool {
    !pair || index % 2 == 1 || index + 1 == frames
}

// VT tickets and RGBA buffers have different lifetimes. Two submissions
// can be outstanding while up to three older pictures are held by Metal.
// Only block for the output when it is actually needed by the encoder.
private func splitWindow(frames: Int, depth: Int,
                         decode: (Int, Int) throws -> Void,
                         retire: (Int) throws -> Void,
                         convert: (Int, Int) throws -> Void) rethrows {
    try decode(0, 0)
    for index in 0..<frames {
        if index + 1 < frames { try decode(index + 1, (index + 1) % depth) }
        let slot = index % depth
        if index >= depth { try retire(slot) }
        try convert(index, slot)
    }
}

private func checkSplitWindow() -> Bool {
    enum Fault: Error { case ownership, stop }
    for depth in 2...3 {
        for count in [1, 2, 3, 4, 5, 59, 60, 599, 600, 999, 1000] {
            var tickets = Set<Int>(), outputs = Set<Int>()
            var submitted = 0, committed = 0, converted = 0, commands = 0
            do {
                try splitWindow(frames: count, depth: depth, decode: { i, slot in
                    guard i == submitted, slot == i % depth, tickets.insert(i).inserted,
                          tickets.count <= 2 else { throw Fault.ownership }
                    submitted += 1
                }, retire: { slot in
                    // A paired command must be committed before either half
                    // can retire. Lookahead must precede the first GPU wait.
                    let old = converted - depth
                    guard old < committed, submitted == min(count, converted + 2),
                          slot == old % depth, outputs.remove(old) != nil else { throw Fault.ownership }
                }, convert: { i, slot in
                    guard converted == i, tickets.remove(i) != nil, slot == i % depth,
                          outputs.insert(i).inserted, outputs.count <= depth else { throw Fault.ownership }
                    converted += 1
                    if closeCommand(i, count, true) {
                        committed = converted
                        commands += 1
                    }
                })
            } catch { return false }
            guard tickets.isEmpty, committed == count, commands == (count + 1)/2,
                  outputs == Set(max(0, count-depth)..<count) else { return false }
        }
    }
    var converted = 0
    do {
        try splitWindow(frames: 8, depth: 2, decode: { _, _ in },
                        retire: { _ in throw Fault.stop }, convert: { _, _ in converted += 1 })
        return false
    } catch Fault.stop { return converted == 2 }
    catch { return false }
}

private func checkWindow() -> Bool {
    enum Fault: Error { case ownership, stop }
    for depth in 1...3 {
        for count in [1, 2, 3, 4, 7, 60, 600, 1000] {
            var committed = 0, commands = 0
            var active = Array(repeating: -1, count: depth)
            var ready = Set<Int>()
            var seen: [Int] = []
            do {
                try videoWindow(frames: count, depth: depth, decode: { index, slot in
                    guard active[slot] == -1 || active[slot] == index-depth,
                          active[slot] < committed, !ready.contains(slot) else { throw Fault.ownership }
                    active[slot] = index
                    ready.insert(slot)
                }, convert: { index, slot in
                    guard active[slot] == index, ready.remove(slot) != nil else { throw Fault.ownership }
                    seen.append(index)
                    if closeCommand(index, count, depth == 3) {
                        committed = index + 1
                        commands += 1
                    }
                })
            } catch { return false }
            guard committed == count, commands == (depth == 3 ? (count+1)/2 : count), ready.isEmpty, seen == Array(0..<count) else { return false }
        }
    }
    var conversions = 0
    do {
        try videoWindow(frames: 6, depth: 3, decode: { _, _ in }, convert: { index, _ in
            if index == 2 { throw Fault.stop }
            conversions += 1
        })
        return false
    } catch Fault.stop { return conversions == 2 }
    catch { return false }
}

// One serial command producer for the file consumer and the IOSurface replay.
// Slots retain their pictures until this exact command completes.
private final class VideoBatch {
    private let queue: MTLCommandQueue
    private var pending: MTLCommandBuffer?
    private(set) var commands = 0
    init(_ queue: MTLCommandQueue) { self.queue = queue }

    func submit(_ picture: CVPixelBuffer, to slot: VideoSlot, converter: Planar709, close: Bool) throws {
        if pending == nil { pending = queue.makeCommandBuffer() }
        guard let command = pending else { throw advancedFailure("video-command") }
        try slot.submit(picture, converter: converter, command: command)
        if close {
            command.commit()
            commands += 1
            pending = nil
        }
    }

    func drained(_ frames: Int, pair: Bool) -> Bool {
        pending == nil && commands == (pair ? (frames + 1)/2 : frames)
    }
}

// Fixed, immutable 4K inputs isolate command scheduling from codec availability.
// Vary luma across more frames than either ring so stale RGBA cannot pass.
private func probeStreaming(_ device: MTLDevice, iterations: Int) throws {
    let width = 3840, height = 2160, bytes = width * height * 4
    guard let queue = device.makeCommandQueue() else { throw advancedFailure("stream-queue") }
    let converter = try Planar709(device, quad: true)
    for ten in [false, true] {
        try autoreleasepool {
            let format = ten ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
            let attrs: [String: Any] = [kCVPixelBufferMetalCompatibilityKey as String: true,
                                        kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()]
            let images = try [32, 80, 144, 200].map { luma -> CVPixelBuffer in
                var image: CVPixelBuffer?
                guard CVPixelBufferCreate(nil, width, height, format, attrs as CFDictionary, &image) == kCVReturnSuccess,
                      let image, CVPixelBufferLockBaseAddress(image, []) == kCVReturnSuccess
                else { throw advancedFailure("stream-input") }
                defer { CVPixelBufferUnlockBaseAddress(image, []) }
                for plane in 0...1 {
                    let pitch = CVPixelBufferGetBytesPerRowOfPlane(image, plane)
                    guard let base = CVPixelBufferGetBaseAddressOfPlane(image, plane),
                          pitch >= width * (ten ? 2 : 1) else { throw advancedFailure("stream-plane") }
                    let code = plane == 0 ? luma : 128
                    for y in 0..<(height >> plane) {
                        let row = base.advanced(by: y * pitch)
                        if ten {
                            row.initializeMemory(as: UInt16.self, repeating: UInt16(code * 256 + 192), count: width)
                        } else {
                            memset(row, Int32(code), width)
                        }
                    }
                }
                return image
            }
            func run(_ depth: Int, _ split: Bool, _ check: Bool) throws {
                let frames = check ? 7 : 17
                let slots = try (0..<depth).map { _ in try VideoSlot(device: device, bytes: bytes) }
                let batch = VideoBatch(queue)
                var completed = 0
                func retire(_ i: Int) throws {
                    if try slots[i].finish(check: check) { completed += 1 }
                }
                func convert(_ i: Int, _ slot: Int) throws {
                    try batch.submit(images[i % images.count], to: slots[slot], converter: converter,
                                     close: closeCommand(i, frames, true))
                }
                let before = DispatchTime.now().uptimeNanoseconds
                if split {
                    try splitWindow(frames: frames, depth: depth, decode: { _, _ in },
                                    retire: retire, convert: convert)
                } else {
                    try videoWindow(frames: frames, depth: depth, decode: { _, i in try retire(i) }, convert: convert)
                }
                guard batch.drained(frames, pair: true) else { throw advancedFailure("stream-batch") }
                for i in slots.indices { try retire(i) }
                let ns = DispatchTime.now().uptimeNanoseconds - before
                guard completed == frames else { throw advancedFailure("stream-count") }
                print("PASS synthetic-4k ten=\(ten) split=\(split) depth=\(depth) checked=\(check) frames=\(completed) commands=\(batch.commands) rgbaBytes=\(bytes*depth) elapsedNS=\(ns)")
            }
            // Warm up and validate each variant, then rotate the first
            // timed variant to distribute ordering effects across runs.
            let variants = [(3, false), (2, true), (3, true)]
            for pass in 0...iterations {
                for i in variants.indices {
                    let (depth, split) = variants[(i + pass) % variants.count]
                    try autoreleasepool { try run(depth, split, pass == 0) }
                }
            }
        }
    }
}

// Resolve in this boot. The nearest PCI ancestor is useful only when it
// actually represents a display controller (not a bridge or a virtual bus).
private func displayPCI(_ id: UInt64) -> String {
    var node = IOServiceGetMatchingService(kIOMasterPortDefault, IORegistryEntryIDMatching(id))
    while node != 0 {
        let current = node
        defer { IOObjectRelease(current) }
        if IOObjectConformsTo(node, "IOPCIDevice") != 0 {
            func word(_ name: String) -> UInt32? {
                guard let data = IORegistryEntryCreateCFProperty(node, name as CFString, nil, 0)?
                    .takeRetainedValue() as? Data, data.count == 4 else { return nil }
                return data.reversed().reduce(UInt32(0)) { ($0 << 8) | UInt32($1) }
            }
            guard let kind = word("class-code"), kind >> 16 == 3,
                  let vendor = word("vendor-id"), let device = word("device-id") else { break }
            return String(format: "%04x:%04x", vendor, device)
        }
        var parent: io_registry_entry_t = 0
        guard IORegistryEntryGetParentEntry(node, kIOServicePlane, &parent) == KERN_SUCCESS else { break }
        node = parent
    }
    return "unknown"
}

private func runVideo(_ device: MTLDevice, file: String, frames: Int, depth: Int,
                      ten: Bool, verify: Bool, pair: Bool, quad: Bool, split: Bool, software: Bool, tuned: Bool, wide: Bool,
                      importer: PlaneImport) throws {
    let url = URL(fileURLWithPath: file)
    let info = try url.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
    guard info.isRegularFile == true, let size = info.fileSize, (1...536870912).contains(size)
    else { throw advancedFailure("video-file") }
    // Register before AVFoundation examines the file. This API returns
    // void; the same strict decode, output and RGB checks still apply.
    let env = ProcessInfo.processInfo.environment
    var expectedCodec: CMVideoCodecType?
    if let target = env["WEX_VT_EXPERIMENT_CODEC"] {
        let identifier: CMVideoCodecType
        switch target {
        case "vp9": identifier = 0x76703039 // vp09
        case "av1": identifier = 0x61763031 // av01
        default: throw advancedFailure("video-experiment-codec")
        }
        expectedCodec = identifier
        let registration = env["WEX_VT_REGISTRATION"] ?? "off"
        switch registration {
        case "off": break
        case "request":
            guard #available(macOS 11.0, *) else { throw advancedFailure("video-registration-api") }
            VTRegisterSupplementalVideoDecoderIfAvailable(identifier)
        default: throw advancedFailure("video-registration-option")
        }
        print("VT supplemental codec=\(target) mode=\(registration) reportedHW=\(VTIsHardwareDecodeSupported(identifier))")
    }
    let asset = AVURLAsset(url: url)
    let tracks = asset.tracks(withMediaType: .video)
    guard !asset.hasProtectedContent, tracks.count == 1 else { throw advancedFailure("video-track") }
    let reader = try AVAssetReader(asset: asset)
    let source = AVAssetReaderTrackOutput(track: tracks[0], outputSettings: nil)
    source.alwaysCopiesSampleData = false
    guard reader.canAdd(source) else { throw advancedFailure("video-reader") }
    reader.add(source)
    guard reader.startReading() else { throw advancedFailure("video-start") }
    defer { reader.cancelReading() }
    var demuxNS: UInt64 = 0
    func next() throws -> CMSampleBuffer {
        let before = DispatchTime.now().uptimeNanoseconds
        defer { demuxNS += DispatchTime.now().uptimeNanoseconds - before }
        for _ in 0..<8 {
            guard let sample = source.copyNextSampleBuffer() else { break }
            if CMSampleBufferGetNumSamples(sample) == 0 && CMSampleBufferGetFormatDescription(sample) == nil &&
               CMSampleBufferGetDataBuffer(sample) == nil && CMSampleBufferGetImageBuffer(sample) == nil { continue }
            guard CMSampleBufferDataIsReady(sample), CMSampleBufferGetNumSamples(sample) == 1,
                  let data = CMSampleBufferGetDataBuffer(sample),
                  (1...16777216).contains(CMBlockBufferGetDataLength(data)) else { break }
            return sample
        }
        print("demux status=\(reader.status.rawValue) error=\(String(describing: reader.error))")
        throw advancedFailure("video-incomplete")
    }
    var first: CMSampleBuffer? = try next()
    guard let format = first.flatMap({ CMSampleBufferGetFormatDescription($0) }) else {
        throw advancedFailure("video-format")
    }
    let codec = CMFormatDescriptionGetMediaSubType(format)
    if let expectedCodec, expectedCodec != codec { throw advancedFailure("video-experiment-mismatch") }
    let dim = CMVideoFormatDescriptionGetDimensions(format)
    let width = Int(dim.width), height = Int(dim.height)
    guard codec == kCMVideoCodecType_H264 || codec == kCMVideoCodecType_HEVC || codec == 0x76703039 || codec == 0x61763031,
          (2...3840).contains(width), (2...2160).contains(height), width%2 == 0, height%2 == 0,
          let queue = device.makeCommandQueue() else { throw advancedFailure("video-layout") }
    let pixel = ten ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange : kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
    let attrs: [String: Any] = [kCVPixelBufferPixelFormatTypeKey as String: pixel,
        kCVPixelBufferMetalCompatibilityKey as String: true,
        kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()]
    // Compare the same compressed sample and output constraints in separate
    // sessions. GPU hints never imply that the decoder obeyed them.
    let policy = software ? "software" : (ProcessInfo.processInfo.environment["WEX_VT_POLICY"] ?? "hardware")
    let softwareRequested = policy == "software"
    var spec = [String: Any]()
    switch policy {
    case "software", "auto":
        spec[kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String] = !softwareRequested
    case "hardware", "required", "preferred":
        spec[kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder as String] = true
        if policy != "hardware" {
            let key = policy == "required" ? kVTVideoDecoderSpecification_RequiredDecoderGPURegistryID
                                          : kVTVideoDecoderSpecification_PreferredDecoderGPURegistryID
            spec[key as String] = NSNumber(value: device.registryID)
        }
    default: throw advancedFailure("video-policy")
    }
    let enableKey = kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String
    if let enabled = spec[enableKey] as? Bool { print("VT spec enableHardware=\(enabled)") }
    print("VT create policy=\(policy) metal=\(device.registryID) pci=\(displayPCI(device.registryID)) codec=\(String(codec, radix:16)) reportedHW=\(VTIsHardwareDecodeSupported(codec)) requestedPixel=\(pixel) size=\(width)x\(height)")
    print("VT extensions=\(String(describing: CMFormatDescriptionGetExtensions(format)))")
    var opened: VTDecompressionSession?
    let creation = VTDecompressionSessionCreate(allocator: nil, formatDescription: format,
        decoderSpecification: spec as CFDictionary, imageBufferAttributes: attrs as CFDictionary,
        outputCallback: nil, decompressionSessionOut: &opened)
    guard creation == noErr, let session = opened else {
        print("VT create status=\(creation) decoderNotFound=\(creation == kVTCouldNotFindVideoDecoderErr)")
        // Repeat only session creation, keeping policy and bitstream fixed.
        // A successful control cannot satisfy the original output contract.
        if creation == kVTCouldNotFindVideoDecoderErr,
           ProcessInfo.processInfo.environment["WEX_VT_CREATION_CONTROLS"] == "1" {
            func control(_ label: String, _ output: CFDictionary?) {
                var test: VTDecompressionSession?
                let status = VTDecompressionSessionCreate(allocator: nil, formatDescription: format,
                    decoderSpecification: spec as CFDictionary, imageBufferAttributes: output,
                    outputCallback: nil, decompressionSessionOut: &test)
                print("VT creation-only output=\(label) status=\(status) session=\(test != nil) decoded=0")
                if let test { VTDecompressionSessionInvalidate(test) }
            }
            control("unconstrained", nil)
            control("pixel-only", [kCVPixelBufferPixelFormatTypeKey as String: pixel] as CFDictionary)
            var surfaceOnly = attrs
            surfaceOnly.removeValue(forKey: kCVPixelBufferPixelFormatTypeKey as String)
            control("metal-surface", surfaceOnly as CFDictionary)
        }
        throw advancedFailure("video-session-\(creation)")
    }
    defer { VTDecompressionSessionInvalidate(session) }
    var decoder = "unconfirmed"
    var firstSelection: Bool?
    var firstGPU: UInt64?
    func checkDecoder(_ stage: String) throws {
        func read(_ key: CFString, type: CFTypeID) -> NSNumber? {
            var raw: Unmanaged<CFTypeRef>?
            let status = VTSessionCopyProperty(session, key: key, allocator: nil, valueOut: &raw)
            let value = raw?.takeRetainedValue()
            guard status == noErr else {
                print("VT property=\(key) status=\(status) unsupported=\(status == kVTPropertyNotSupportedErr)")
                return nil
            }
            guard let value else {
                print("VT property=\(key) status=0 result=absent")
                return nil
            }
            guard CFGetTypeID(value) == type else {
                print("VT property=\(key) status=0 result=type-mismatch actual=\(CFGetTypeID(value)) expected=\(type)")
                return nil
            }
            return value as? NSNumber
        }
        let selected = read(kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,
                            type: CFBooleanGetTypeID())?.boolValue
        let id = read(kVTDecompressionPropertyKey_UsingGPURegistryID, type: CFNumberGetTypeID())?.uint64Value
        var match = "unknown"
        if selected == true, let id, id > 0 {
            match = String(id == device.registryID)
            print("VT decoderPCI=\(displayPCI(id))")
        }
        print("VT stage=\(stage) selectedHW=\(String(describing: selected)) registry=\(String(describing: id)) sameGPU=\(match)")
        if stage == "first" {
            firstSelection = selected
            if selected == true { firstGPU = id }
        } else if selected == true, let firstGPU, firstGPU > 0, let id, id > 0, firstGPU != id {
            // Do not pool results from distinct hardware devices.
            throw advancedFailure("video-decoder-gpu-changed")
        }
        if let selected {
            guard policy == "auto" || selected != softwareRequested,
                  firstSelection == nil || selected == firstSelection else {
                throw advancedFailure("video-decoder-selection")
            }
            if selected == firstSelection { decoder = selected ? "hardware" : "software" }
        } else {
            decoder = "unconfirmed"
            guard softwareRequested || policy == "auto" else { throw advancedFailure("video-hardware-unconfirmed") }
        }
        if policy == "required", match != "true" { throw advancedFailure("video-decoder-gpu") }
    }
    let converter = try Planar709(device, quad: quad, tuned: tuned, wide: wide, importer: importer)
    let slots = try (0..<depth).map { _ in try VideoSlot(device: device, bytes: width * height * 4) }
    let audit = DeliveryAudit()
    var tickets = [DecodeTicket?](repeating: nil, count: depth)
    let batch = VideoBatch(queue)
    var completed = 0
    let start = DispatchTime.now().uptimeNanoseconds
    var started = [UInt64](repeating: 0, count: depth)
    var latencies = [Double]()
    latencies.reserveCapacity(frames)
    var surfaces = Set<UInt32>()
    var largestSurfaceBytes = 0
    // Split scheduling can decode the next picture while the previous
    // picture in this same slot still owns its output. Keep clocks separate.
    var ticketStart = [UInt64](repeating: 0, count: depth)
    var outputStart = ticketStart
    var callbackMS = [Double]()
    var retirementMS = [Double]()
    callbackMS.reserveCapacity(frames)
    retirementMS.reserveCapacity(frames)
    var retireNS: UInt64 = 0
    var decodeNS: UInt64 = 0
    var closesCommand = [Bool](repeating: false, count: depth)
    var gpuTimes = [Double]()
    var submitNS: UInt64 = 0
    let quality = RGBStats()
    var encodeNS: UInt64 = 0
    func retire(_ index: Int) throws {
        let before = DispatchTime.now().uptimeNanoseconds
        if try slots[index].finish(check: verify, stats: quality) {
            // Paired frames share one command. Retirement may be out of
            // order, so count GPU duration only on the closing slot.
            if closesCommand[index], let gpu = slots[index].lastGPUMs { gpuTimes.append(gpu) }
            completed += 1
            let now = DispatchTime.now().uptimeNanoseconds
            latencies.append(Double(now - started[index]) / 1e6)
            retirementMS.append(Double(now - outputStart[index]) / 1e6)
        }
        retireNS += DispatchTime.now().uptimeNanoseconds - before
    }
    func decode(_ cursor: Int, _ slotIndex: Int) throws {
        try autoreleasepool {
            if !split { try retire(slotIndex) }
            let sample = try first ?? next()
            first = nil
            let pts = CMSampleBufferGetPresentationTimeStamp(sample)
            guard pts.isNumeric, let current = CMSampleBufferGetFormatDescription(sample), CFEqual(current, format)
            else { throw advancedFailure("video-format-change") }
            guard tickets[slotIndex] == nil else { throw advancedFailure("ticket-busy") }
            let ticket = DecodeTicket(sample, audit: audit)
            var flags = VTDecodeInfoFlags()
            // VTErrors.h bit 0 permits asynchronous decode. No temporal
            // processing flag: this consumer verifies samples in decode order.
            let options = VTDecodeFrameFlags(rawValue: depth > 1 && cursor > 0 ? 1 << 0 : 0)
            let before = DispatchTime.now().uptimeNanoseconds
            ticketStart[slotIndex] = before
            let status = VTDecompressionSessionDecodeFrame(session, sampleBuffer: sample, flags: options,
                                                          infoFlagsOut: &flags) { result, state, image, time, _ in
                let ok = result == noErr && !state.contains(.frameDropped) && time.isNumeric && CMTimeCompare(time, pts) == 0
                if !ok || image == nil {
                    print("VT callback frame=\(cursor) status=\(result) flags=\(state.rawValue) pts=\(time.seconds) expected=\(pts.seconds)")
                }
                ticket.receive(ok ? image : nil)
            }
            submitNS += DispatchTime.now().uptimeNanoseconds - before
            guard status == noErr, !flags.contains(.frameDropped) else { throw advancedFailure("video-decode-\(status)-flags-\(flags.rawValue)") }
            tickets[slotIndex] = ticket
        }
    }
    func convert(_ index: Int, _ slotIndex: Int) throws {
        try autoreleasepool {
            let slot = slots[slotIndex]
            guard let ticket = tickets[slotIndex] else { throw advancedFailure("ticket-missing") }
            let before = DispatchTime.now().uptimeNanoseconds
            let (picture, arrival) = try ticket.take()
            decodeNS += DispatchTime.now().uptimeNanoseconds - before
            outputStart[slotIndex] = ticketStart[slotIndex]
            callbackMS.append(Double(arrival - ticketStart[slotIndex]) / 1e6)
            if index == 0 {
                try checkDecoder("first")
                let strides = (0..<CVPixelBufferGetPlaneCount(picture)).map { CVPixelBufferGetBytesPerRowOfPlane(picture, $0) }
                print("VT output pixel=\(CVPixelBufferGetPixelFormatType(picture)) strides=\(strides) surface=\(String(describing: CVPixelBufferGetIOSurface(picture).map { IOSurfaceGetID($0.takeUnretainedValue()) }))")
            }
            if let surface = CVPixelBufferGetIOSurface(picture) {
                let backing = surface.takeUnretainedValue()
                surfaces.insert(IOSurfaceGetID(backing))
                largestSurfaceBytes = max(largestSurfaceBytes, IOSurfaceGetAllocSize(backing))
            }
            guard CVPixelBufferGetWidth(picture) == width, CVPixelBufferGetHeight(picture) == height,
                  CVPixelBufferGetPixelFormatType(picture) == pixel else { throw advancedFailure("video-size") }
            func matches(_ key: CFString, _ expected: CFString) -> Bool {
                guard let value = CVBufferGetAttachment(picture, key, nil)?.takeUnretainedValue() else { return false }
                return CFEqual(value, expected)
            }
            let matrix = wide ? kCVImageBufferYCbCrMatrix_ITU_R_2020 : kCVImageBufferYCbCrMatrix_ITU_R_709_2
            // CoreVideo documents ITU_R_709_2 as equivalent and preferred for
            // ITU_R_2020 transfer. Matrix and primaries are NOT interchangeable.
            // https://developer.apple.com/documentation/corevideo/kcvimagebuffertransferfunction_itu_r_2020
            let standardTransfer = matches(kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2)
            let wideTransfer = wide && matches(kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_2020)
            if index == 0 && wide { print("BT2020 transfer709=\(standardTransfer) transfer2020=\(wideTransfer)") }
            let primaries = wide ? kCVImageBufferColorPrimaries_ITU_R_2020 : kCVImageBufferColorPrimaries_ITU_R_709_2
            guard matches(kCVImageBufferYCbCrMatrixKey, matrix),
                  standardTransfer || wideTransfer,
                  matches(kCVImageBufferColorPrimariesKey, primaries)
            else {
                for key in [kCVImageBufferYCbCrMatrixKey, kCVImageBufferTransferFunctionKey, kCVImageBufferColorPrimariesKey] {
                    print("Rejected \(key) value=\(String(describing: CVBufferGetAttachment(picture, key, nil)?.takeUnretainedValue()))")
                }
                throw advancedFailure("video-color-tags-wide-\(wide)")
            }
            guard ticket.deliveredOnce else { throw advancedFailure("ticket-duplicate") }
            tickets[slotIndex] = nil
            started[slotIndex] = before
            let encodeStart = DispatchTime.now().uptimeNanoseconds
            closesCommand[slotIndex] = closeCommand(index, frames, pair)
            try batch.submit(picture, to: slot, converter: converter, close: closesCommand[slotIndex])
            encodeNS += DispatchTime.now().uptimeNanoseconds - encodeStart
        }
    }
    if split {
        try splitWindow(frames: frames, depth: depth, decode: decode, retire: retire, convert: convert)
    } else {
        try videoWindow(frames: frames, depth: depth, decode: decode, convert: convert)
    }
    guard VTDecompressionSessionFinishDelayedFrames(session) == noErr,
          VTDecompressionSessionWaitForAsynchronousFrames(session) == noErr,
          audit.valid, tickets.allSatisfy({ $0 == nil }), batch.drained(frames, pair: pair) else { throw advancedFailure("video-drain") }
    try checkDecoder("drain")
    for index in slots.indices { try retire(index) }
    guard completed == frames else { throw advancedFailure("video-count") }
    let elapsed = Double(DispatchTime.now().uptimeNanoseconds - start) / 1e9
    let stats = summarize(latencies)
    let mean = latencies.reduce(0, +) / Double(completed)
    let sd = sqrt(latencies.reduce(0.0) { $0 + ($1-mean)*($1-mean) } / Double(completed))
    print("take-to-retire-ms mean=\(mean) sd=\(sd) median=\(stats.median) p95=\(stats.p95) p99=\(stats.p99) uniqueSurfaceIDs=\(surfaces.count) fps=\(Double(completed)/elapsed)")
    if !gpuTimes.isEmpty {
        let gpu = summarize(gpuTimes)
        print("gpu-command-ms samples=\(gpuTimes.count)/\(batch.commands) median=\(gpu.median) p95=\(gpu.p95) p99=\(gpu.p99)")
    } else {
        print("gpu-command-ms unavailable")
    }
    quality.report()
    for (metric, values) in [("submit-to-callback", callbackMS), ("submit-to-retire", retirementMS)] {
        guard values.count == completed else { throw advancedFailure("video-timing-count") }
        let sample = summarize(values)
        print("vt-ms stage=\(metric) samples=\(values.count) median=\(sample.median) p95=\(sample.p95) p99=\(sample.p99)")
    }
    // Nominal image payload, excluding padding, caches, validation and decoder internals.
    let inputBytes = width * height * 3 / 2 * (ten ? 2 : 1)
    print("resources peakSingleSurfaceBytes=\(largestSurfaceBytes) repeatedIDs=\(completed-surfaces.count) planeViews=\(completed*2) rgbaBuffers=\(slots.count) nominalInputBytesPerFrame=\(inputBytes) rgbaWriteBytesPerFrame=\(width*height*4)")
    print("host-ns demuxSamples=\(demuxNS) decodeSubmit=\(submitNS) metalEncodeSubmit=\(encodeNS) explicitBlits=0 decoderCopies=unknown")
    converter.reportImports()
    print("PASS VT \(decoder) → Metal presentation=none wide=\(wide) msl=2.3 rgbaBytes=\(width*height*4*depth) id=\(device.registryID) \(width)x\(height) frames=\(completed) depth=\(depth) checked=\(verify) seconds=\(elapsed) commands=\(batch.commands) split=\(split) decodeTakeNS=\(decodeNS) retireNS=\(retireNS)")
}

let args = Array(CommandLine.arguments.dropFirst())
if args == ["--select-device"] {
    let selected: MTLDevice?
    if let value = ProcessInfo.processInfo.environment["WEX_METAL_REGISTRY_ID"] {
        guard value.hasPrefix("0x"), let id = UInt64(value.dropFirst(2), radix: 16) else { exit(2) }
        selected = MTLCopyAllDevices().first { $0.registryID == id }
    } else {
        selected = MTLCreateSystemDefaultDevice()
    }
    guard let gpu = selected else { exit(1) }
    print("0x\(String(gpu.registryID, radix: 16))")
    exit(0)
}
if let rawMode = args.first, rawMode.hasPrefix("--video709") || rawMode.hasPrefix("--video2020") {
    let wide = rawMode.hasPrefix("--video2020")
    let prefix = wide ? "--video2020" : "--video709"
    let software = rawMode.hasPrefix(prefix + "-software")
    let mode = "--video709" + String(rawMode.dropFirst(prefix.count + (software ? "-software".count : 0)))
    guard ["--video709-tuned-quad-split", "--video709-tuned-quad-split-pair", "--video709", "--video709-direct", "--video709-direct-reuse", "--video709-pair", "--video709-quad", "--video709-quad-pair",
                           "--video709-split-pair", "--video709-quad-split-pair"].contains(mode) else { exit(2) }
    let pair = mode.hasSuffix("-pair")
    let split = mode.contains("-split")
    guard args.count == 7, let registry = UInt64(args[1].hasPrefix("0x") ? String(args[1].dropFirst(2)) : args[1], radix: 16),
          let frames = Int(args[2]), (1...36000).contains(frames),
          let depth = Int(args[3]), (1...3).contains(depth), (!split || depth >= 2), (!pair || depth == 3 || (split && depth == 2)),
          ["nv12", "p010"].contains(args[4]), ["check", "timed"].contains(args[5]) else {
        fputs("Usage: metal_probe --video709[-direct|-direct-reuse] hexRegistryID frames depth nv12|p010 check|timed file\n", stderr)
        exit(2)
    }
    guard let gpu = MTLCopyAllDevices().first(where: { $0.registryID == registry }) else { exit(1) }
    DispatchQueue.global().asyncAfter(deadline: .now() + .seconds(frames > 1000 ? 1200 : 90)) { _exit(124) }
    do {
        try runVideo(gpu, file: args[6], frames: frames, depth: depth,
                     ten: args[4] == "p010", verify: args[5] == "check", pair: pair, quad: mode.contains("-quad"), split: split, software: software, tuned: mode.contains("-tuned"), wide: wide, importer: PlaneImport(mode))
        exit(0)
    } catch {
        print("FAIL video709 \(error.localizedDescription)")
        exit(1)
    }
}
if args == ["--self-test"] {
    do {
        let mb = PlaneCacheBudget.mebibyte
        var adaptive = try PlaneCacheBudget("adaptive")
        for id in 1...4 { adaptive.recordMiss(IOSurfaceID(id), size: 24 * mb) }
        guard adaptive.bytes == 64 * mb else { exit(1) }
        adaptive.recordMiss(1, size: 24 * mb)
        guard adaptive.bytes == 96 * mb, try PlaneCacheBudget(nil).bytes == 64 * mb,
              (try? PlaneCacheBudget("129")) == nil else { exit(1) }
        print("PASS IOSurface cache budget and repeat-miss sizing")
    } catch { exit(1) }
    guard checkWindow(), checkSplitWindow() else { exit(1) }
    print("PASS coupled and split VT scheduling, paired command ordering and retirement failure")
    let a = summarize([3, 1, 2, 4])
    let b = summarize([7])
    let c = summarize((1...100).map { Double($0) })
    guard a.min == 1 && a.median == 2.5 && a.p95 == 4 && a.max == 4 &&
          b.min == 7 && b.median == 7 && b.p95 == 7 && b.max == 7 &&
          c.median == 50.5 && c.p95 == 95 && c.p99 == 99 else { exit(1) }
    guard linearValue(0, 0) == 0x12345678,
          linearValue(1, 0) == 0x1235547b,
          linearValue(0, 1) == 0x12345679,
          mipColor(0) == [0, 0, 173, 255],
          mipColor(256) == [0, 1, 173, 255],
          mipColor(999) == [231, 3, 173, 255] else { exit(1) }
    let padded: [UInt8] = [
        255, 0, 0, 255, 255, 0, 255, 255, 17, 17, 17, 17,
        255, 255, 0, 255, 255, 255, 255, 255, 17, 17, 17, 17
    ]
    guard padded.withUnsafeBufferPointer({ bytes in
        renderMismatch(bytes.baseAddress!, width: 2, height: 2, stride: 12, bgra: true, seed: 0) == nil &&
        renderMismatch(bytes.baseAddress!, width: 2, height: 2, stride: 12, bgra: false, seed: 0) == "0,0" &&
        renderMismatch(bytes.baseAddress!, width: 2, height: 2, stride: 8, bgra: true, seed: 0) == "0,1"
    }) else { exit(1) }
    print("PASS host-only timing, stride, channel order and advanced expected-value fixtures")
    exit(0)
}
func usage() -> Never {
    fputs("Usage: metal_probe [--registry-id decimal-or-0xhex] [--iterations 1...1000] [--suite standard|advanced|readback|planar|planar-direct|planar-direct-reuse|quad|stream]\n", stderr)
    exit(2)
}
var requested: UInt64? = nil
var iterations = 1
var suite = "standard"
var seen = Set<String>()
var index = 0
while index < args.count {
    let option = args[index]
    guard index + 1 < args.count, seen.insert(option).inserted else { usage() }
    let value = args[index + 1]
    switch option {
    case "--registry-id":
        requested = value.hasPrefix("0x") ? UInt64(value.dropFirst(2), radix: 16) : UInt64(value)
        guard requested != nil else { usage() }
    case "--iterations":
        guard let n = Int(value), (1...1000).contains(n) else { usage() }
        iterations = n
    case "--suite":
        guard ["standard", "advanced", "readback", "planar", "planar-direct", "planar-direct-reuse", "quad", "stream"].contains(value) else { usage() }
        suite = value
    default: usage()
    }
    index += 2
}
if suite == "stream" && iterations > 10 { usage() }
if suite == "readback" && iterations != 1 { usage() }
let devices = MTLCopyAllDevices()
if suite == "advanced" {
    var encoders: CFArray?
    let status = VTCopyVideoEncoderList(nil, &encoders)
    print("VT encoder inventory status=\(status) entries=\(String(describing: encoders))")
}
for device in devices {
    print("CAP msl-request=2.3 mac2=\(device.supportsFamily(.mac2)) argumentTier=\(device.argumentBuffersSupport == .tier2 ? 2 : 1) threadgroupBytes=\(device.maxThreadgroupMemoryLength)")
    for codec: UInt32 in [kCMVideoCodecType_H264, kCMVideoCodecType_HEVC, 0x76703039, 0x76703038, 0x61763031] {
        print("CAP VT codec=\(String(codec, radix: 16)) hardwareReported=\(VTIsHardwareDecodeSupported(codec))")
    }
    print("DEVICE registry-id=0x\(String(device.registryID, radix: 16)) name=\(device.name) low-power=\(device.isLowPower) unified-memory=\(device.hasUnifiedMemory)")
}
let selected = devices.filter { requested == nil || $0.registryID == requested }
guard !selected.isEmpty else {
    print("FAIL no matching Metal device")
    exit(1)
}
var failures = 0
for device in selected {
    let id = String(device.registryID, radix: 16)
    if suite == "stream" {
        do { try probeStreaming(device, iterations: iterations) }
        catch {
            failures += 1
            print("FAIL registry-id=\(id) stream \(error.localizedDescription)")
        }
        continue
    }
    if ["planar", "planar-direct", "planar-direct-reuse", "quad"].contains(suite) {
        do {
            let samples = try probePlanes(device, iterations: iterations, quad: suite == "quad",
                                          importer: PlaneImport(suite))
            report("\(suite)-709", id, samples)
            print("PASS registry-id=\(id) NV12 and P010 pixels verified")
        } catch {
            failures += 1
            print("FAIL registry-id=\(id) planar \(error.localizedDescription)")
        }
        continue
    }
    if suite == "readback" {
        // One bounded run per case. Stop this device after a command failure or timeout.
        let cases: [(MTLPixelFormat, String, String)] = [
            (.rgba8Unorm, "rgba8", "private"), (.rgba8Unorm, "rgba8", "shared"),
            (.bgra8Unorm, "bgra8", "private"), (.bgra8Unorm, "bgra8", "shared"),
            (.bgra8Unorm, "bgra8", "iosurface")
        ]
        for (format, name, backing) in cases {
            print("CASE registry-id=0x\(id) format=\(name) backing=\(backing) width=67 height=35")
            do {
                let samples = try probeRender(device, iterations: 1, format: format, backing: backing,
                                              width: 67, height: 35, inspectPaths: true)
                report("\(name)-\(backing)", id, samples)
            } catch {
                failures += 1
                print("FAIL registry-id=0x\(id) stage=readback \(error.localizedDescription)")
                if error is RenderCommandFailure { break }
            }
        }
        continue
    }
    do {
        let samples = try probe(device, iterations: iterations)
        print("PASS registry-id=0x\(id) compute-output-verified iterations=\(iterations)")
        report("compute", id, samples)
    } catch {
        failures += 1
        print("FAIL registry-id=0x\(id) stage=compute \(error.localizedDescription)")
        print("SKIP registry-id=0x\(id) stage=render after-compute-failure")
        continue
    }
    do {
        let samples = try probeRender(device, iterations: iterations)
        print("PASS registry-id=0x\(id) render-pixels-verified iterations=\(iterations)")
        report("render", id, samples)
    } catch {
        failures += 1
        print("FAIL registry-id=0x\(id) stage=render \(error.localizedDescription)")
        if suite == "advanced" { continue }
    }
    if suite == "advanced" {
        // A timed-out command may still be running: stop this device's suite
        // on a failure rather than enqueue additional advanced GPU work.
        do {
            let samples = try probeLinearTexture(device, iterations: iterations)
            print("PASS registry-id=0x\(id) linear-texture-output-verified iterations=\(iterations)")
            report("linear-texture", id, samples)
            let mipSamples = try probeMipmaps(device, iterations: iterations)
            print("PASS registry-id=0x\(id) mipmap-pixels-verified levels=4 iterations=\(iterations)")
            report("mipmap", id, mipSamples)
        } catch {
            failures += 1
            print("FAIL registry-id=0x\(id) stage=advanced \(error.localizedDescription)")
        }
    }
}
exit(failures == 0 ? 0 : 1)
