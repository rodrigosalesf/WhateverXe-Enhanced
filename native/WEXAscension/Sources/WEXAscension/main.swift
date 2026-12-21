import Foundation
import Metal
import QuartzCore

@main
struct WEXAscension {
    static let grid = 32
    static let repetitions = 60

    static func main() {
        guard let device = MTLCreateSystemDefaultDevice(),
              let queue = device.makeCommandQueue()
        else { fatalError("Metal device unavailable") }

        let shader = """
#include <metal_stdlib>
using namespace metal;
struct VSOut { float4 position [[position]]; float4 color; };
struct IndirectArgs { uint vertexCount; uint instanceCount; uint baseVertex; uint baseInstance; };
vertex VSOut tileVertex(uint vid [[vertex_id]], uint iid [[instance_id]]) {
    float2 c[6] = { float2(0,0), float2(1,0), float2(0,1), float2(0,1), float2(1,0), float2(1,1) };
    float2 origin = float2(iid % 32, iid / 32);
    float2 p = (origin + c[vid % 6]) / 32.0;
    VSOut o;
    o.position = float4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0, 1);
    o.color = float4(float(iid % 256)/255.0, float((iid / 256)*64)/255.0, 128.0/255.0, 1);
    return o;
}
fragment float4 tileFragment(VSOut i [[stage_in]]) { return i.color; }
kernel void generateArgs(device IndirectArgs *args [[buffer(0)]], constant uint &count [[buffer(1)]], uint id [[thread_position_in_grid]]) {
    if (id >= count) return;
    args[id].vertexCount = 6;
    args[id].instanceCount = 1;
    args[id].baseVertex = 0;
    args[id].baseInstance = id;
}
"""

        let compileOptions = MTLCompileOptions()
        let library: MTLLibrary
        do { library = try device.makeLibrary(source: shader, options: compileOptions) }
        catch { fatalError("shader compile failed: \(error)") }
        guard let vertex = library.makeFunction(name: "tileVertex"),
              let fragment = library.makeFunction(name: "tileFragment"),
              let compute = library.makeFunction(name: "generateArgs")
        else { fatalError("shader function unavailable") }
        let pipeline: MTLRenderPipelineState
        do {
            let desc = MTLRenderPipelineDescriptor()
            desc.vertexFunction = vertex
            desc.fragmentFunction = fragment
            desc.colorAttachments[0].pixelFormat = .rgba8Unorm
            pipeline = try device.makeRenderPipelineState(descriptor: desc)
        } catch { fatalError("pipeline failed: \(error)") }
        guard let computePipeline = try? device.makeComputePipelineState(function: compute) else { fatalError("compute pipeline failed") }

        let size = grid * 8
        let textureDescriptor = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: size, height: size, mipmapped: false)
        textureDescriptor.usage = [.renderTarget, .shaderRead]
        textureDescriptor.storageMode = .shared
        guard let texture = device.makeTexture(descriptor: textureDescriptor) else { fatalError("texture unavailable") }

        let argSize = grid * grid * 16
        guard let indirect = device.makeBuffer(length: argSize, options: .storageModeShared) else { fatalError("argument buffer unavailable") }
        let countBuffer = device.makeBuffer(length: 4, options: .storageModeShared)
        countBuffer?.contents().assumingMemoryBound(to: UInt32.self).pointee = UInt32(grid * grid)

        // Public Metal compute-to-buffer argument generation. This is replay, not native ICB.
        let argumentCommand = queue.makeCommandBuffer()!
        let computeEncoder = argumentCommand.makeComputeCommandEncoder()!
        computeEncoder.setComputePipelineState(computePipeline)
        computeEncoder.setBuffer(indirect, offset: 0, index: 0)
        computeEncoder.setBuffer(countBuffer, offset: 0, index: 1)
        computeEncoder.dispatchThreads(MTLSize(width: grid * grid, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 256, height: 1, depth: 1))
        computeEncoder.endEncoding()
        argumentCommand.commit()
        argumentCommand.waitUntilCompleted()

        func encode(direct: Bool, indirectReplay: Bool, batch: Bool) -> (MTLCommandBuffer, [Double]) {
            var times: [Double] = []
            for _ in 0..<repetitions {
                let begin = CACurrentMediaTime()
                let command = queue.makeCommandBuffer()!
                let pass = MTLRenderPassDescriptor()
                pass.colorAttachments[0].texture = texture
                pass.colorAttachments[0].loadAction = .clear
                pass.colorAttachments[0].storeAction = .store
                pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 1)
                let encoder = command.makeRenderCommandEncoder(descriptor: pass)!
                encoder.setRenderPipelineState(pipeline)
                if batch {
                    encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: grid * grid)
                } else if indirectReplay {
                    for i in 0..<grid * grid {
                        encoder.drawPrimitives(type: .triangle, indirectBuffer: indirect, indirectBufferOffset: i * 16)
                    }
                } else {
                    for i in 0..<grid * grid {
                        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: 1, baseInstance: i)
                    }
                }
                encoder.endEncoding()
                command.commit()
                command.waitUntilCompleted()
                times.append((CACurrentMediaTime() - begin) * 1000)
            }
            return (queue.makeCommandBuffer()!, times)
        }

        func summarize(_ name: String, _ values: [Double]) {
            let sorted = values.sorted()
            func percentile(_ p: Double) -> Double { sorted.min(by: { abs($0-p) < abs($1-p) }) ?? 0 }
            let p50 = sorted[Int(Double(sorted.count - 1) * 0.50)]
            let p95 = sorted[Int(Double(sorted.count - 1) * 0.95)]
            let p99 = sorted[Int(Double(sorted.count - 1) * 0.99)]
            print(String(format: "%@ P50=%.3fms P95=%.3fms P99=%.3fms", name as NSString, p50, p95, p99))
        }

        func readPixels() -> [UInt8] {
            let bytesPerRow = size * 4
            var pixels = [UInt8](repeating: 0, count: bytesPerRow * size)
            pixels.withUnsafeMutableBytes { raw in
                texture.getBytes(raw.baseAddress!, bytesPerRow: bytesPerRow, from: MTLRegionMake2D(0, 0, size, size), mipmapLevel: 0)
            }
            return pixels
        }

        func hash(_ bytes: [UInt8]) -> UInt64 {
            var value: UInt64 = 1469598103934665603
            for byte in bytes {
                value ^= UInt64(byte)
                value &*= 1099511628211
            }
            return value
        }

        print("DEVICE:\t\(device.name)")
        print("REGIONS:\t\(grid * grid)")
        print("TEXTURE:\t\(size)x\(size)")

        summarize("DIRECT", encode(direct: true, indirectReplay: false, batch: false).1)
        let directPixels = readPixels()
        summarize("BATCH", encode(direct: false, indirectReplay: false, batch: true).1)
        let batchPixels = readPixels()
        summarize("GPU_INDIRECT_REPLAY", encode(direct: false, indirectReplay: true, batch: false).1)
        let indirectPixels = readPixels()

        let differingDirectBatch = zip(directPixels, batchPixels).filter { $0 != $1 }.count
        let differingDirectIndirect = zip(directPixels, indirectPixels).filter { $0 != $1 }.count
        print(String(format: "HASH_DIRECT=%016llx", hash(directPixels)))
        print(String(format: "HASH_BATCH=%016llx", hash(batchPixels)))
        print(String(format: "HASH_GPU_INDIRECT_REPLAY=%016llx", hash(indirectPixels)))
        print("DIFFERING_BYTES_DIRECT_BATCH:\t\(differingDirectBatch)/\(directPixels.count)")
        print("DIFFERING_BYTES_DIRECT_INDIRECT:\t\(differingDirectIndirect)/\(indirectPixels.count)")
    }
}
