// Independent macOS 11+ experiments. One feature per process to isolate failures.
import Foundation
import Metal
import CryptoKit

let started = DispatchTime.now().uptimeNanoseconds
func ms(_ since: UInt64) -> Double {
    Double(DispatchTime.now().uptimeNanoseconds - since) / 1e6
}

func finish(_ command: MTLCommandBuffer, log: Bool = true) throws {
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    if log { print("submitted") }
    command.commit()
    guard done.wait(timeout: .now() + 15) == .success else { throw ProbeError(stage: "timeout") }
    if let error = command.error { throw error }
    guard command.status == .completed else { throw ProbeError(stage: "execution") }
}

// Control for allocation and submission costs. Identical dispatches, distinct
// seeds and disjoint 1 KiB slices. Recycle only after completion and readback.
func benchmark(_ gpu: MTLDevice, _ queue: MTLCommandQueue, _ pipeline: MTLComputePipelineState,
               _ feature: String, _ count: Int) throws {
    let depth = feature == "ring" ? 3 : 1
    let batch = ["batch", "ring"].contains(feature) ? 16 : 1
    let begin = DispatchTime.now().uptimeNanoseconds
    let arena = feature == "fresh" ? nil : gpu.makeBuffer(length: depth * batch * 1024, options: .storageModeShared)
    if feature != "fresh" && arena == nil { throw ProbeError(stage: "arena") }
    let loop = DispatchTime.now().uptimeNanoseconds
    var cpu = 0.0
    var waitMS = 0.0
    var pending: [(command: MTLCommandBuffer, done: DispatchSemaphore,
                   buffer: MTLBuffer, offset: Int, first: Int, n: Int)] = []
    func retire() throws {
        let job = pending.removeFirst()
        let waiting = DispatchTime.now().uptimeNanoseconds
        guard job.done.wait(timeout: .now() + 15) == .success else { throw ProbeError(stage: "timeout") }
        waitMS += ms(waiting)
        if let error = job.command.error { throw error }
        guard job.command.status == .completed else { throw ProbeError(stage: "execution") }
        let words = job.buffer.contents().advanced(by: job.offset).assumingMemoryBound(to: UInt32.self)
        for dispatch in 0..<job.n {
            let seed = UInt32(job.first + dispatch + 1)
            for lane in 0..<256 where words[dispatch * 256 + lane] != seed + UInt32(lane) {
                throw ProbeError(stage: "pixel-\(seed)-\(lane)")
            }
        }
    }
    for first in stride(from: 0, to: count, by: batch) {
        try autoreleasepool {
            // FIFO retirement protects this slot against both CPU overwrite and early read.
            if pending.count == depth { try retire() }
            let offset = ((first / batch) % depth) * batch * 1024
            let encoding = DispatchTime.now().uptimeNanoseconds
            let buffer = try need(arena ?? gpu.makeBuffer(length: 1024, options: .storageModeShared), "output")
            let n = min(batch, count - first)
            memset(buffer.contents().advanced(by: offset), 255, n * 1024)
            let command = try need(queue.makeCommandBuffer(), "command")
            let compute = try need(command.makeComputeCommandEncoder(), "encoder")
            compute.setComputePipelineState(pipeline)
            for j in 0..<n {
                var seed = UInt32(first + j + 1)
                compute.setBytes(&seed, length: 4, index: 1)
                compute.setBuffer(buffer, offset: offset + j * 1024, index: 0)
                compute.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1),
                                             threadsPerThreadgroup: MTLSize(width: 256, height: 1, depth: 1))
            }
            compute.endEncoding()
            cpu += ms(encoding)
            let done = DispatchSemaphore(value: 0)
            command.addCompletedHandler { _ in done.signal() }
            if first == 0 { print("submitted") }
            command.commit()
            pending.append((command, done, buffer, offset, first, n))
        }
    }
    while !pending.isEmpty { try retire() }
    print("PASS \(feature) dispatches=\(count) commands=\((count+batch-1)/batch) outputAllocations=\(arena == nil ? count : 1) depthLimit=\(depth) outputBytes=\(depth * batch * 1024) waitMS=\(waitMS) setupMS=\(Double(loop-begin)/1e6) encodeMS=\(cpu) loopMS=\(ms(loop))")
}

// Render ICB uses no indirect resources. Exercise private texture heaps
// independently with the same render pass, plus an ordinary draw control.
func render(_ gpu: MTLDevice, _ queue: MTLCommandQueue, _ feature: String) throws {
    let options = MTLCompileOptions()
    options.languageVersion = .version2_3
    let library = try gpu.makeLibrary(source: """
        #include <metal_stdlib>
        using namespace metal;
        vertex float4 triangle(uint i [[vertex_id]]) {
            return float4(i == 1 ? 3.f : -1.f, i == 2 ? 3.f : -1.f, 0.f, 1.f);
        }
        fragment float4 red() { return float4(1.f, 0.f, 0.f, 1.f); }
        """, options: options)
    let pipeline = MTLRenderPipelineDescriptor()
    pipeline.vertexFunction = library.makeFunction(name: "triangle")
    pipeline.fragmentFunction = library.makeFunction(name: "red")
    pipeline.colorAttachments[0].pixelFormat = .rgba8Unorm
    pipeline.supportIndirectCommandBuffers = feature == "renderICB" || feature == "renderFlag"
    print("render-pipeline icbFlag=\(pipeline.supportIndirectCommandBuffers) icbDraw=\(feature == "renderICB")")
    let state = try gpu.makeRenderPipelineState(descriptor: pipeline)
    let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: 64, height: 64, mipmapped: false)
    desc.storageMode = .private
    desc.usage = .renderTarget
    let target: MTLTexture
    if feature == "heapTexture" {
        let sizes = gpu.heapTextureSizeAndAlign(descriptor: desc)
        let hd = MTLHeapDescriptor()
        hd.storageMode = .private
        hd.hazardTrackingMode = .tracked
        print("heap texture size=\(sizes.size) alignment=\(sizes.align)")
        guard sizes.size > 0, sizes.align > 0 else { throw ProbeError(stage: "heap-size") }
        hd.size = ((sizes.size - 1) / sizes.align + 1) * sizes.align
        let heap = try need(gpu.makeHeap(descriptor: hd), "heap")
        target = try need(heap.makeTexture(descriptor: desc), "heap-texture")
        print("heap used=\(heap.usedSize) maxAvailable=\(heap.maxAvailableSize(alignment: sizes.align))")
    } else {
        target = try need(gpu.makeTexture(descriptor: desc), "render-target")
    }
    let pass = MTLRenderPassDescriptor()
    pass.colorAttachments[0].texture = target
    pass.colorAttachments[0].loadAction = .clear
    pass.colorAttachments[0].storeAction = .store
    let cmd = try need(queue.makeCommandBuffer(), "command")
    var indirect: MTLIndirectCommandBuffer?
    if feature == "renderICB" {
        let icd = MTLIndirectCommandBufferDescriptor()
        icd.commandTypes = .draw
        icd.inheritBuffers = true
        icd.inheritPipelineState = true
        print("render-icb")
        let icb = try need(gpu.makeIndirectCommandBuffer(descriptor: icd, maxCommandCount: 1, options: []), "render-icb")
        icb.indirectRenderCommandAt(0).drawPrimitives(.triangle, vertexStart: 0, vertexCount: 3, instanceCount: 1, baseInstance: 0)
        indirect = icb
    }
    let encoder = try need(cmd.makeRenderCommandEncoder(descriptor: pass), "render-encoder")
    encoder.setRenderPipelineState(state)
    if let indirect {
        encoder.executeCommandsInBuffer(indirect, range: 0..<1)
    } else {
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    }
    encoder.endEncoding()
    let out = try need(gpu.makeBuffer(length: 16384, options: .storageModeShared), "readback")
    let blit = try need(cmd.makeBlitCommandEncoder(), "blit")
    blit.copy(from: target, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
              sourceSize: MTLSize(width: 64, height: 64, depth: 1), to: out,
              destinationOffset: 0, destinationBytesPerRow: 256, destinationBytesPerImage: 16384)
    blit.endEncoding()
    try finish(cmd)
    for i in 0..<4096 where out.contents().load(fromByteOffset: i * 4, as: UInt32.self) != 0xff0000ff {
        throw ProbeError(stage: "pixel-\(i)")
    }
    print("PASS \(feature) pixels=4096")
}


struct ProbeError: Error { let stage: String }
func need<T>(_ value: T?, _ stage: String) throws -> T {
    guard let value else { throw ProbeError(stage: stage) }
    return value
}

func run(_ gpu: MTLDevice, _ feature: String, _ count: Int) throws {
    let queue = try need(gpu.makeCommandQueue(), "queue")
    print("device=\(gpu.name) id=\(gpu.registryID) feature=\(feature) msl=2.3 tier=\(gpu.argumentBuffersSupport.rawValue + 1)")
    if ["render", "renderICB", "renderFlag", "heapTexture"].contains(feature) {
        return try render(gpu, queue, feature)
    }
    let minimal = feature == "minimalCompute" || feature == "minimalFlag"
    let argument = feature == "argument" || feature == "argumentSample"
    let direct = feature == "directSample"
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
    case "directSample":
        body = "out[i] = i + seed + uint(round(tex.sample(s, float2((float(i)+0.5f)/256.f, 0.5f)).r * 255.f));"
    case "argumentSample":
        body = "out[i] = i + *args.value + uint(round(args.tex.sample(args.s, float2((float(i)+0.5f)/256.f, 0.5f)).r * 255.f));"
    case "minimalCompute", "minimalFlag":
        body = "out[i] = i + 17u;"
    case "computeFlag", "warmPipeline", "repeatedPipeline", "archiveWrite", "archiveRead", "archiveMiss", "fresh", "pool", "batch", "ring",
         "archive", "heap", "event", "fence", "array", "indirect", "sharedEvent", "dispatchBuffer", "shared", "managed", "private":
        body = "out[i] = i + seed;"
    default: throw ProbeError(stage: "unknown-feature")
    }
    let input = argument ? "constant Args &args" : "constant uint &seed"
    let param = minimal ? "" : ", \(input) [[buffer(1)]]"
    let directInputs = direct ? ", texture2d<float> tex [[texture(0)]], sampler s [[sampler(0)]]" : ""
    let metadata = feature == "simd" ? ", uint subgroup [[simdgroup_index_in_threadgroup]], uint lanes [[threads_per_simdgroup]]" : ""
    let fields = feature == "argumentSample" ? "texture2d<float> tex [[id(1)]]; sampler s [[id(2)]];" : ""
    let source = """
    #include <metal_stdlib>
    using namespace metal;
    struct Args { constant uint *value [[id(0)]]; \(fields) };
    kernel void fillValues(device uint *out [[buffer(0)]]\(param)\(directInputs),
                           uint i [[thread_position_in_grid]]\(metadata)) { \(body) }
    kernel void negative(device uint *out [[buffer(0)]], constant uint &seed [[buffer(1)]],
                         uint i [[thread_position_in_grid]]) { out[i] = i + seed + 37u; }
    """
    let options = MTLCompileOptions()
    options.fastMathEnabled = true
    options.languageVersion = .version2_3
    let compileStart = DispatchTime.now().uptimeNanoseconds
    let library = try gpu.makeLibrary(source: source, options: options)
    print("compiled libraryMS=\(ms(compileStart))")
    let function = try need(library.makeFunction(name: feature == "archiveMiss" ? "negative" : "fillValues"), "function")
    let descriptor = MTLComputePipelineDescriptor()
    descriptor.computeFunction = function
    descriptor.supportIndirectCommandBuffers = ["computeFlag", "indirect", "minimalFlag"].contains(feature)
    print("pipeline icbFlag=\(descriptor.supportIndirectCommandBuffers) minimal=\(minimal) icbDispatch=\(feature == "indirect")")
    var flags: MTLPipelineOption = []
    let creation = DispatchTime.now().uptimeNanoseconds
    if ["archiveWrite", "archiveRead", "archiveMiss"].contains(feature) {
        // CI886 job 153517032335. Archive population works in memory,
        // but the PV loader traps when deriving a target slice for disk.
        if gpu.name.lowercased().contains("paravirt") && !gpu.supportsFamily(.mac2) &&
            gpu.argumentBuffersSupport == .tier1 {
            throw ProbeError(stage: "archive-disk-blocked-PV-nil-target-architecture")
        }
        let root = try need(ProcessInfo.processInfo.environment["WEX_ARCHIVE_DIR"], "archive-directory")
        // The kit fingerprints the probe binary (including its linked SDK)
        // and the filtered list of loaded graphics drivers for this boot.
        let context = ProcessInfo.processInfo.environment["WEX_ARCHIVE_ENV"] ?? "local"
        let key = "v2|\(context)|fillValues-u32-u32|\(gpu.registryID)|\(gpu.name)|\(ProcessInfo.processInfo.operatingSystemVersionString)|msl2.3|fast|\(source)"
        let digest = SHA256.hash(data: Data(key.utf8)).map { String(format: "%02x", $0) }.joined()
        let url = URL(fileURLWithPath: root).appendingPathComponent(digest + ".metalar")
        let ad = MTLBinaryArchiveDescriptor()
        print("archive key=\(digest) pid=\(getpid())")
        if feature != "archiveWrite" { ad.url = url }
        let archive = try gpu.makeBinaryArchive(descriptor: ad)
        if feature == "archiveWrite" {
            try archive.addComputePipelineFunctions(descriptor: descriptor)
            print("serialize")
            try archive.serialize(to: url)
            print("serialized")
        }
        descriptor.binaryArchives = [archive]
        flags.insert(.failOnBinaryArchiveMiss)
    } else if feature == "archive" {
        let archive = try gpu.makeBinaryArchive(descriptor: MTLBinaryArchiveDescriptor())
        try archive.addComputePipelineFunctions(descriptor: descriptor)
        descriptor.binaryArchives = [archive]
        flags.insert(.failOnBinaryArchiveMiss)
    }
    let pipelineStart = DispatchTime.now().uptimeNanoseconds
    let pipeline: MTLComputePipelineState
    if feature == "archiveMiss" {
        // Prove this process can read the archive before attributing rejection
        // to a missing entry. Only the requested function changes here.
        descriptor.computeFunction = try need(library.makeFunction(name: "fillValues"), "positive-function")
        _ = try gpu.makeComputePipelineState(descriptor: descriptor, options: flags, reflection: nil)
        descriptor.computeFunction = function
        var rejected = false
        do {
            _ = try gpu.makeComputePipelineState(descriptor: descriptor, options: flags, reflection: nil)
        } catch {
            print("strict-negative-rejected error=\(error as NSError)")
            rejected = true
        }
        guard rejected else { throw ProbeError(stage: "unexpected-cache-hit") }
        // Keep the same archive and descriptor. Change only the strict flag,
        // then require successful compilation, dispatch and numerical readback.
        pipeline = try gpu.makeComputePipelineState(descriptor: descriptor, options: [], reflection: nil)
    } else {
        pipeline = try gpu.makeComputePipelineState(descriptor: descriptor, options: flags, reflection: nil)
    }
    print("pipelineMS=\(ms(pipelineStart)) includingArchiveMS=\(ms(creation))")
    if ["fresh", "pool", "batch", "ring"].contains(feature) {
        guard pipeline.maxTotalThreadsPerThreadgroup >= 256 else { throw ProbeError(stage: "group-size") }
        return try benchmark(gpu, queue, pipeline, feature, count)
    }
    print("pipeline width=\(pipeline.threadExecutionWidth)")
    guard pipeline.maxTotalThreadsPerThreadgroup >= 256 else { throw ProbeError(stage: "group-size") }
    let bytes = (feature == "simd" ? 768 : 256) * MemoryLayout<UInt32>.stride
    let allocation = DispatchTime.now().uptimeNanoseconds
    let output = try need(gpu.makeBuffer(length: bytes, options: feature == "managed" ? .storageModeManaged : .storageModeShared), "output")
    let seed = try need(gpu.makeBuffer(length: 4, options: .storageModeShared), "seed")
    var target = output
    if feature == "heap" {
        let heapDescriptor = MTLHeapDescriptor()
        heapDescriptor.storageMode = .private
        let required = gpu.heapBufferSizeAndAlign(length: bytes, options: .storageModePrivate)
        print("heap size=\(required.size) alignment=\(required.align)")
        guard required.size > 0, required.align > 0 else { throw ProbeError(stage: "heap-size") }
        heapDescriptor.size = ((required.size - 1) / required.align + 1) * required.align
        heapDescriptor.hazardTrackingMode = .tracked
        let heap = try need(gpu.makeHeap(descriptor: heapDescriptor), "heap")
        target = try need(heap.makeBuffer(length: bytes, options: .storageModePrivate), "heap-buffer")
    } else if ["event", "fence", "array", "sharedEvent", "private"].contains(feature) {
        target = try need(gpu.makeBuffer(length: bytes, options: .storageModePrivate), "private")
    }
    print("allocationMS=\(ms(allocation)) deviceAllocatedBytes=\(gpu.currentAllocatedSize)")
    var binding = seed
    var sampled: MTLTexture?
    var sampler: MTLSamplerState?
    defer { withExtendedLifetime((sampler, sampled)) {} }
    if argument {
        // Both reflection and explicit encoders abort inside this virtual
        // backend before returning an encoder. Keep the pipeline probe and
        // report the blocked stage separately from a verified dispatch.
        if gpu.name.lowercased().contains("paravirt") && !gpu.supportsFamily(.mac2) &&
            gpu.argumentBuffersSupport == .tier1 {
            throw ProbeError(stage: "argument-encoder-blocked-after-repeated-PV-abort")
        }
    }
    if direct || feature == "argumentSample" {
        // Same nonuniform input for both paths. A private upload avoids reliance
        // on managed texture CPU coherency on the paravirtualized device.
        let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: 256, height: 1, mipmapped: false)
        td.storageMode = .private
        td.usage = .shaderRead
        let texture = try need(gpu.makeTexture(descriptor: td), "sample-texture")
        let staging = try need(gpu.makeBuffer(length: 256, options: .storageModeShared), "staging")
        for i in 0..<256 {
            staging.contents().storeBytes(of: UInt8(i ^ 0x55), toByteOffset: i, as: UInt8.self)
        }
        let upload = try need(queue.makeCommandBuffer(), "upload")
        let blit = try need(upload.makeBlitCommandEncoder(), "upload-blit")
        blit.copy(from: staging, sourceOffset: 0, sourceBytesPerRow: 256, sourceBytesPerImage: 256,
                  sourceSize: MTLSize(width: 256, height: 1, depth: 1), to: texture,
                  destinationSlice: 0, destinationLevel: 0, destinationOrigin: MTLOrigin())
        blit.endEncoding()
        try finish(upload, log: false)
        sampled = texture
        let sd = MTLSamplerDescriptor()
        sd.supportArgumentBuffers = argument
        sampler = try need(gpu.makeSamplerState(descriptor: sd), "sampler")
    }
    if argument {
        let field = MTLArgumentDescriptor()
        field.index = 0
        field.dataType = .pointer
        field.access = .readOnly
        print("argument-encoder")
        let encoder: MTLArgumentEncoder
        if feature == "argumentSample" {
            encoder = function.makeArgumentEncoder(bufferIndex: 1)
        } else {
            encoder = try need(gpu.makeArgumentEncoder(arguments: [field]), "argument-encoder")
        }
        print("alignment=\(encoder.alignment)")
        print("argument bytes=\(encoder.encodedLength)")
        guard encoder.encodedLength > 0 else { throw ProbeError(stage: "argument-size") }
        binding = try need(gpu.makeBuffer(length: encoder.encodedLength, options: .storageModeShared), "arguments")
        encoder.setArgumentBuffer(binding, offset: 0)
        encoder.setBuffer(seed, offset: 0, index: 0)
        if feature == "argumentSample" {
            encoder.setTexture(sampled, index: 1)
            encoder.setSamplerState(sampler, index: 2)
        }
    }
    let fence = feature == "fence" ? try need(gpu.makeFence(), "fence") : nil
    let event = feature == "event" ? try need(gpu.makeEvent(), "event") : nil
    let group = MTLSize(width: 256, height: 1, depth: 1)
    let grid = MTLSize(width: 1, height: 1, depth: 1)
    var indirect: MTLIndirectCommandBuffer?
    let shared = feature == "sharedEvent" ? try need(gpu.makeSharedEvent(), "shared-event") : nil
    let consumer = feature == "sharedEvent" ? try need(gpu.makeCommandQueue(), "consumer-queue") : nil
    var dispatchBuffer: MTLBuffer?
    if feature == "dispatchBuffer" {
        // MTLDispatchThreadgroupsIndirectArguments contains three uint32_t values.
        let args = try need(gpu.makeBuffer(length: 12, options: .storageModeShared), "dispatch-args")
        for i in 0..<3 { args.contents().storeBytes(of: UInt32(1), toByteOffset: i * 4, as: UInt32.self) }
        dispatchBuffer = args
    }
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
    // The cache is process-local and scoped to this device, source, function
    // and descriptor. Compare the same workload requesting a fresh PSO each time.
    var cache = [String: MTLComputePipelineState]()
    if feature == "warmPipeline" { cache[function.name] = pipeline }
    var requestMS = 0.0
    var gpuMS = 0.0, encodedMS = 0.0, timed = 0
    let loop = DispatchTime.now().uptimeNanoseconds
    for iteration in 1...count {
        try autoreleasepool {
            memset(output.contents(), 255, bytes)
            if feature == "managed" { output.didModifyRange(0..<bytes) }
            let encoding = DispatchTime.now().uptimeNanoseconds
            seed.contents().storeBytes(of: UInt32(iteration), as: UInt32.self)
            let cmd = try need(queue.makeCommandBuffer(), "command")
            let compute = try need(cmd.makeComputeCommandEncoder(), "compute")
            let requestStart = DispatchTime.now().uptimeNanoseconds
            if feature == "warmPipeline" {
                compute.setComputePipelineState(try need(cache[function.name], "cache"))
            } else if feature == "repeatedPipeline" {
                compute.setComputePipelineState(try gpu.makeComputePipelineState(descriptor: descriptor, options: flags, reflection: nil))
            } else {
                compute.setComputePipelineState(pipeline)
            }
            requestMS += ms(requestStart)
            compute.setBuffer(target, offset: 0, index: 0)
            if !minimal { compute.setBuffer(binding, offset: 0, index: 1) }
            if argument { compute.useResource(seed, usage: .read) }
            if direct {
                compute.setTexture(sampled, index: 0)
                compute.setSamplerState(sampler, index: 0)
            } else if let sampled {
                compute.useResource(sampled, usage: .read)
            }
            if let indirect {
                compute.executeCommandsInBuffer(indirect, range: 0..<1)
            } else if let dispatchBuffer {
                compute.dispatchThreadgroups(indirectBuffer: dispatchBuffer, indirectBufferOffset: 0,
                                             threadsPerThreadgroup: group)
            } else {
                compute.dispatchThreadgroups(grid, threadsPerThreadgroup: group)
            }
            if let fence { compute.updateFence(fence) }
            compute.endEncoding()
            if let event {
                cmd.encodeSignalEvent(event, value: UInt64(iteration))
                cmd.encodeWaitForEvent(event, value: UInt64(iteration))
            }
            var readback = cmd
            if let shared, let consumer {
                readback = try need(consumer.makeCommandBuffer(), "readback")
                cmd.encodeSignalEvent(shared, value: UInt64(iteration))
                readback.encodeWaitForEvent(shared, value: UInt64(iteration))
            }
            if feature == "managed" {
                let sync = try need(cmd.makeBlitCommandEncoder(), "sync")
                sync.synchronize(resource: output)
                sync.endEncoding()
            } else if target !== output {
                let blit = try need(readback.makeBlitCommandEncoder(), "blit")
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
            encodedMS += ms(encoding)
            if iteration == 1 { print("submitted") }
            cmd.commit()
            if shared != nil { readback.commit() }
            guard done.wait(timeout: .now() + 15) == .success else { throw ProbeError(stage: "timeout") }
            if let error = cmd.error { throw error }
            guard cmd.status == .completed else { throw ProbeError(stage: "execution") }
            if let shared {
                // The physical runner also bounds an unresponsive driver process.
                readback.waitUntilCompleted()
                if let error = readback.error { throw error }
                guard readback.status == .completed, shared.signaledValue >= UInt64(iteration) else { throw ProbeError(stage: "shared-event-value") }
            }
            if cmd.gpuEndTime > cmd.gpuStartTime {
                gpuMS += (cmd.gpuEndTime - cmd.gpuStartTime) * 1000
                timed += 1
            }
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
                var expected = i + (minimal ? 17 : iteration)
                if feature == "archiveMiss" { expected += 37 }
                if direct || feature == "argumentSample" { expected += (i ^ 0x55) }
                if feature == "threadgroup" { expected = 255 - i + iteration }
                if feature == "simd" { expected = sums[Int(words[256+i])] }
                let actual = output.contents().load(fromByteOffset: i * 4, as: UInt32.self)
                guard actual == UInt32(expected) else { throw ProbeError(stage: "pixel-\(iteration)-\(i)-\(actual)-expected-\(expected)") }
            }
            if iteration == 1 { print("verified firstResultMS=\(ms(started))") }
        }
    }
    print("PASS \(feature) repetitions=\(count) lookupAndBindMS=\(requestMS) encodeMS=\(encodedMS) producerGpuMS=\(gpuMS) timed=\(timed) loopMS=\(ms(loop)) deviceAllocatedBytes=\(gpu.currentAllocatedSize)")
}

let args = CommandLine.arguments
setbuf(stdout, nil)
if args.count == 2 && args[1] == "--list-devices" {
    let devices = MTLCopyAllDevices().sorted { $0.registryID < $1.registryID }
    guard !devices.isEmpty else {
        print("FAIL no-metal-devices")
        exit(1)
    }
    for device in devices {
        print("DEVICE registry-id=0x\(String(device.registryID, radix: 16))")
    }
} else {
    guard args.count == 4, let count = Int(args[3]), (1...1000).contains(count),
          let id = args[2].hasPrefix("0x") ? UInt64(args[2].dropFirst(2), radix: 16) : UInt64(args[2]) else { exit(2) }
    do {
        try run(need(MTLCopyAllDevices().first { $0.registryID == id }, "device"), args[1], count)
    } catch {
        print("FAIL \(args[1]) \(error)")
        exit(1)
    }
}
