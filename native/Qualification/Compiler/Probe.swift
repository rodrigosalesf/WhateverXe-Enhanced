import Foundation
import Metal

// Keep descriptor allocation independent of compiler acceptance.
let args = CommandLine.arguments
guard args.count == 3, let id = UInt64(args[1].dropFirst(2), radix: 16),
      let device = MTLCopyAllDevices().first(where: { $0.registryID == id }) else { exit(2) }
let mode = args[2]
if mode == "draw" || mode == "dispatch" {
    let desc = MTLIndirectCommandBufferDescriptor()
    desc.commandTypes = mode == "draw" ? .draw : .concurrentDispatch
    desc.inheritBuffers = true
    desc.inheritPipelineState = true
    guard let icb = device.makeIndirectCommandBuffer(descriptor: desc,
                                                     maxCommandCount: 1, options: []) else {
        print("allocation nil")
        exit(1)
    }
    print("allocated commands=\(icb.size)")
    exit(icb.size == 1 ? 0 : 1)
}

let versions: [String: MTLLanguageVersion] = ["2.3": .version2_3, "3.0": .version3_0, "4.0": .version4_0]
guard let version = versions[mode] else { exit(2) }
let options = MTLCompileOptions()
options.languageVersion = version
let source = """
#include <metal_stdlib>
using namespace metal;
constant uint factor [[function_constant(0)]];
kernel void transform(device uint *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    out[i] = i * factor + 11;
}
"""
do {
    let library = try device.makeLibrary(source: source, options: options)
    print("library ok")
    for var factor: UInt32 in [3, 17] {
        let constants = MTLFunctionConstantValues()
        constants.setConstantValue(&factor, type: .uint, index: 0)
        let fn = try library.makeFunction(name: "transform", constantValues: constants)
        let pso = try device.makeComputePipelineState(function: fn)
        guard let queue = device.makeCommandQueue(), let cb = queue.makeCommandBuffer(),
              let enc = cb.makeComputeCommandEncoder(),
              let buf = device.makeBuffer(length: 256, options: .storageModeShared) else { exit(1) }
        memset(buf.contents(), 0xff, 256)
        enc.setComputePipelineState(pso)
        enc.setBuffer(buf, offset: 0, index: 0)
        enc.dispatchThreadgroups(MTLSize(width: 2, height: 1, depth: 1),
                                 threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1))
        enc.endEncoding()
        cb.commit()
        cb.waitUntilCompleted()
        guard cb.status == .completed else { exit(1) }
        for i in 0..<64 {
            guard buf.contents().load(fromByteOffset: 4 * i, as: UInt32.self) == UInt32(i) * factor + 11
            else { print("mismatch at \(i)"); exit(1) }
        }
        print("verified factor=\(factor)")
    }
} catch {
    print("failure \(error.localizedDescription)")
    exit(1)
}
