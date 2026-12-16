// Independent macOS 11+ experiments. One feature per process to isolate failures.
import Foundation
import Metal

struct ProbeError: Error { let stage: String }
func need<T>(_ value: T?, _ stage: String) throws -> T {
    guard let value else { throw ProbeError(stage: stage) }
    return value
}

func run(_ gpu: MTLDevice, _ feature: String, _ count: Int) throws {
    let queue = try need(gpu.makeCommandQueue(), "queue")
    print("device=\(gpu.name) id=\(gpu.registryID) feature=\(feature) msl=2.3 tier=\(gpu.argumentBuffersSupport.rawValue + 1)")
    let argument = feature == "argument"
    let body: String
    switch feature {
    case "simd":
        body = """
        out[i] = simd_sum(i + seed);
        out[i+256u] = subgroup;
        out[i+512u] = lanes;
        """
    case "threadgroup":
        body = """
        threadgroup uint tile[256];
        tile[i] = i + seed;
        threadgroup_barrier(mem_flags::mem_threadgroup);
        out[i] = tile[255u-i];
        """
    case "argument":
        body = "out[i] = i + *args.value;"
    case "archive", "heap", "event", "fence", "array", "indirect":
        body = "out[i] = i + seed;"
    default: throw ProbeError(stage: "unknown-feature")
    }
    let input = argument ? "constant Args &args" : "constant uint &seed"
    let metadata = feature == "simd" ? ", uint subgroup [[simdgroup_index_in_threadgroup]], uint lanes [[threads_per_simdgroup]]" : ""
    let source = """
    #include <metal_stdlib>
    using namespace metal;
    struct Args { constant uint *value [[id(0)]]; };
    kernel void fillValues(device uint *out [[buffer(0)]], \(input) [[buffer(1)]],
                           uint i [[thread_position_in_grid]]\(metadata)) { \(body) }
    """
    let options = MTLCompileOptions()
    options.languageVersion = .version2_3
    let library = try gpu.makeLibrary(source: source, options: options)
    print("compiled")
    let function = try need(library.makeFunction(name: "fillValues"), "function")
    let descriptor = MTLComputePipelineDescriptor()
    descriptor.computeFunction = function
    descriptor.supportIndirectCommandBuffers = feature == "indirect"
    var flags: MTLPipelineOption = []
    if feature == "archive" {
        let archive = try gpu.makeBinaryArchive(descriptor: MTLBinaryArchiveDescriptor())
        try archive.addComputePipelineFunctions(descriptor: descriptor)
        descriptor.binaryArchives = [archive]
        flags.insert(.failOnBinaryArchiveMiss)
    }
    let pipeline = try gpu.makeComputePipelineState(descriptor: descriptor, options: flags, reflection: nil)
    print("pipeline width=\(pipeline.threadExecutionWidth)")
    guard pipeline.maxTotalThreadsPerThreadgroup >= 256 else { throw ProbeError(stage: "group-size") }
    let bytes = (feature == "simd" ? 768 : 256) * MemoryLayout<UInt32>.stride
    let output = try need(gpu.makeBuffer(length: bytes, options: .storageModeShared), "output")
    let seed = try need(gpu.makeBuffer(length: 4, options: .storageModeShared), "seed")
    var target = output
    if feature == "heap" {
        let heapDescriptor = MTLHeapDescriptor()
        heapDescriptor.storageMode = .private
        let required = gpu.heapBufferSizeAndAlign(length: bytes, options: .storageModePrivate)
        print("heap size=\(required.size) alignment=\(required.align)")
        heapDescriptor.size = max(4 * 1024 * 1024, required.size)
        let heap = try need(gpu.makeHeap(descriptor: heapDescriptor), "heap")
        target = try need(heap.makeBuffer(length: bytes, options: .storageModePrivate), "heap-buffer")
    } else if ["event", "fence", "array"].contains(feature) {
        target = try need(gpu.makeBuffer(length: bytes, options: .storageModePrivate), "private")
    }
    var binding = seed
    if argument {
        // Both reflection and explicit encoders abort inside this virtual
        // backend before returning an encoder. Keep the pipeline probe and
        // report the blocked stage separately from a verified dispatch.
        if gpu.name == "Apple Paravirtual device" && !gpu.supportsFamily(.mac2) &&
            gpu.argumentBuffersSupport == .tier1 {
            throw ProbeError(stage: "argument-encoder-blocked-after-repeated-PV-abort")
        }
        let field = MTLArgumentDescriptor()
        field.index = 0
        field.dataType = .pointer
        field.access = .readOnly
        let encoder = try need(gpu.makeArgumentEncoder(arguments: [field]), "argument-encoder")
        print("argument bytes=\(encoder.encodedLength)")
        guard encoder.encodedLength > 0 else { throw ProbeError(stage: "argument-size") }
        binding = try need(gpu.makeBuffer(length: encoder.encodedLength, options: .storageModeShared), "arguments")
        encoder.setArgumentBuffer(binding, offset: 0)
        encoder.setBuffer(seed, offset: 0, index: 0)
    }
    let fence = feature == "fence" ? try need(gpu.makeFence(), "fence") : nil
    let event = feature == "event" ? try need(gpu.makeEvent(), "event") : nil
    let group = MTLSize(width: 256, height: 1, depth: 1)
    let grid = MTLSize(width: 1, height: 1, depth: 1)
    var indirect: MTLIndirectCommandBuffer?
    if feature == "indirect" {
        let desc = MTLIndirectCommandBufferDescriptor()
        desc.commandTypes = .concurrentDispatch
        desc.inheritPipelineState = true
        desc.inheritBuffers = true
        let buffer = try need(gpu.makeIndirectCommandBuffer(descriptor: desc, maxCommandCount: 1, options: []), "icb")
        buffer.indirectComputeCommandAt(0).concurrentDispatchThreadgroups(grid, threadsPerThreadgroup: group)
        indirect = buffer
    }
    var array: MTLTexture?, view: MTLTexture?
    if feature == "array" {
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r32Uint, width: 256, height: 1, mipmapped: false)
        desc.storageMode = .private
        desc.textureType = .type2DArray
        desc.arrayLength = 2
        desc.usage = [.shaderRead, .pixelFormatView]
        array = try need(gpu.makeTexture(descriptor: desc), "array")
        view = try need(array?.makeTextureView(pixelFormat: .r32Uint, textureType: .type2D,
                                             levels: 0..<1,
                                             slices: 1..<2), "slice-view")
    }
    for iteration in 1...count {
        try autoreleasepool {
            memset(output.contents(), 255, bytes)
            seed.contents().storeBytes(of: UInt32(iteration), as: UInt32.self)
            let cmd = try need(queue.makeCommandBuffer(), "command")
            let compute = try need(cmd.makeComputeCommandEncoder(), "compute")
            compute.setComputePipelineState(pipeline)
            compute.setBuffer(target, offset: 0, index: 0)
            compute.setBuffer(binding, offset: 0, index: 1)
            if argument { compute.useResource(seed, usage: .read) }
            if let indirect {
                compute.executeCommandsInBuffer(indirect, range: 0..<1)
            } else {
                compute.dispatchThreadgroups(grid, threadsPerThreadgroup: group)
            }
            if let fence { compute.updateFence(fence) }
            compute.endEncoding()
            if let event {
                cmd.encodeSignalEvent(event, value: UInt64(iteration))
                cmd.encodeWaitForEvent(event, value: UInt64(iteration))
            }
            if target !== output {
                let blit = try need(cmd.makeBlitCommandEncoder(), "blit")
                if let fence { blit.waitForFence(fence) }
                if let array, let view {
                    blit.copy(from: target, sourceOffset: 0, sourceBytesPerRow: bytes, sourceBytesPerImage: bytes,
                              sourceSize: group, to: array, destinationSlice: 1, destinationLevel: 0, destinationOrigin: MTLOrigin())
                    blit.copy(from: view, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(), sourceSize: group,
                              to: output, destinationOffset: 0, destinationBytesPerRow: bytes, destinationBytesPerImage: bytes)
                } else {
                    blit.copy(from: target, sourceOffset: 0, to: output, destinationOffset: 0, size: bytes)
                }
                blit.endEncoding()
            }
            let done = DispatchSemaphore(value: 0)
            cmd.addCompletedHandler { _ in done.signal() }
            cmd.commit()
            if iteration == 1 { print("submitted") }
            guard done.wait(timeout: .now() + 15) == .success else { throw ProbeError(stage: "timeout") }
            if let error = cmd.error { throw error }
            guard cmd.status == .completed else { throw ProbeError(stage: "execution") }
            if iteration == 1 { print("completed") }
            let words = output.contents().assumingMemoryBound(to: UInt32.self)
            // Reconstruct membership from shader built-ins independently of
            // the reduction. Never derive a group size from the observed sum.
            var sums = [Int]()
            if feature == "simd" {
                let width = Int(words[512])
                guard (1...256).contains(width) else { throw ProbeError(stage: "simd-width") }
                if iteration == 1 { print("shader SIMD width=\(width)") }
                sums = Array(repeating: 0, count: (256 + width - 1) / width)
                var sizes = sums
                for i in 0..<256 {
                    let groupID = Int(words[256+i])
                    guard groupID < sums.count, Int(words[512+i]) == width else { throw ProbeError(stage: "simd-id") }
                    sizes[groupID] += 1
                    sums[groupID] += i + iteration
                }
                guard sizes.allSatisfy({ $0 > 0 && $0 <= width }) else { throw ProbeError(stage: "simd-membership") }
            }
            for i in 0..<256 {
                var expected = i + iteration
                if feature == "threadgroup" { expected = 255 - i + iteration }
                if feature == "simd" { expected = sums[Int(words[256+i])] }
                let actual = output.contents().load(fromByteOffset: i * 4, as: UInt32.self)
                guard actual == UInt32(expected) else { throw ProbeError(stage: "pixel-\(iteration)-\(i)-\(actual)-expected-\(expected)") }
            }
            if iteration == 1 { print("verified") }
        }
    }
    print("PASS \(feature) repetitions=\(count)")
}

let args = CommandLine.arguments
guard args.count == 3, let count = Int(args[2]), (1...1000).contains(count) else { exit(2) }
do {
    try run(need(MTLCreateSystemDefaultDevice(), "device"), args[1], count)
} catch {
    print("FAIL \(args[1]) \(error)")
    exit(1)
}
