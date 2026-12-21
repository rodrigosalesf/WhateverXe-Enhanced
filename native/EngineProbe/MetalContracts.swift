// swiftc -O MetalContracts.swift -o MetalContracts
// Independent public Metal probe. No WEXGraphics state or pipeline cache.
import Foundation
import Metal

func reject(_ message: String) -> Never {
    FileHandle.standardError.write(Data((message + "\n").utf8))
    exit(1)
}

guard let gpu = MTLCreateSystemDefaultDevice(), let queue = gpu.makeCommandQueue(),
      let event = gpu.makeSharedEvent() else { reject("device, queue or event unavailable") }

let source = """
#include <metal_stdlib>
using namespace metal;
struct Bindings {
    device uint *output [[id(0)]];
};
kernel void produce(device uint *args [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    args[i] = (i == 0) ? 8u : 1u;
}
kernel void consume(constant Bindings &bindings [[buffer(0)]], uint i [[thread_position_in_grid]]) {
    bindings.output[i] = (i * 17u + 3u) ^ 0xabcd1234u;
}
"""
let library: MTLLibrary
do { library = try gpu.makeLibrary(source: source, options: nil) }
catch { reject("shader compilation failed: \(error)") }
guard let produce = library.makeFunction(name: "produce"),
      let consume = library.makeFunction(name: "consume") else { reject("functions unavailable") }
let writer, reader: MTLComputePipelineState
do {
    writer = try gpu.makeComputePipelineState(function: produce)
    reader = try gpu.makeComputePipelineState(function: consume)
} catch { reject("compute pipeline creation failed: \(error)") }
let descriptor = MTLHeapDescriptor()
descriptor.storageMode = .private
let layout = gpu.heapBufferSizeAndAlign(length: 12, options: .storageModePrivate)
descriptor.size = max(65536, layout.size + layout.align)
let encoder = consume.makeArgumentEncoder(bufferIndex: 0)
let count = 256
guard let heap = gpu.makeHeap(descriptor: descriptor),
      let args = heap.makeBuffer(length: 12, options: .storageModePrivate),
      let bindings = gpu.makeBuffer(length: encoder.encodedLength, options: .storageModeShared),
      let output = gpu.makeBuffer(length: (count + 1) * 4, options: .storageModeShared),
      let copied = gpu.makeBuffer(length: 12, options: .storageModeShared),
      let first = queue.makeCommandBuffer(), let second = queue.makeCommandBuffer(),
      let a = first.makeComputeCommandEncoder() else { reject("allocation failed") }
memset(output.contents(), 0xcc, output.length)
encoder.setArgumentBuffer(bindings, offset: 0)
encoder.setBuffer(output, offset: 0, index: 0)
func width(_ n: Int) -> MTLSize { MTLSize(width: n, height: 1, depth: 1) }
a.setComputePipelineState(writer)
a.setBuffer(args, offset: 0, index: 0)
a.dispatchThreadgroups(width(1), threadsPerThreadgroup: width(3))
a.endEncoding()
first.encodeSignalEvent(event, value: 1)
first.commit()
first.waitUntilCompleted()
guard first.status == .completed, event.signaledValue == 1 else { reject("producer or event failed") }
second.encodeWaitForEvent(event, value: 1)
guard let b = second.makeComputeCommandEncoder() else { reject("consumer unavailable") }
b.setComputePipelineState(reader)
b.setBuffer(bindings, offset: 0, index: 0)
b.useResource(output, usage: .write)
b.dispatchThreadgroups(indirectBuffer: args, indirectBufferOffset: 0, threadsPerThreadgroup: width(32))
b.endEncoding()
guard let blit = second.makeBlitCommandEncoder() else { reject("blit unavailable") }
blit.copy(from: args, sourceOffset: 0, to: copied, destinationOffset: 0, size: 12)
blit.endEncoding()
second.commit()
second.waitUntilCompleted()
guard second.status == .completed else { reject("consumer failed") }
let dimensions = UnsafeBufferPointer(start: copied.contents().assumingMemoryBound(to: UInt32.self), count: 3)
guard dimensions.elementsEqual([8, 1, 1]) else { reject("incorrect dispatch dimensions") }
let words = output.contents().assumingMemoryBound(to: UInt32.self)
for i in 0..<count {
    guard words[i] == ((UInt32(i) * 17 + 3) ^ 0xabcd1234) else { reject("mismatch at word \(i)") }
}
guard words[count] == 0xcccccccc else { reject("sentinel overwritten") }
print(#"{"privateHeap":true,"sharedEvent":1,"argumentBuffer":true,"indirectDispatch":[8,1,1],"verifiedWords":256,"sentinel":true}"#)
