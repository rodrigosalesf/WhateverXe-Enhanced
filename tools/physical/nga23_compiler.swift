import Foundation
import Metal
import Dispatch
import ObjectiveC
import Darwin

struct BatchError: Error { let stage: String }

func require<T>(_ value: T?, _ stage: String) throws -> T {
    guard let value else { throw BatchError(stage: stage) }
    return value
}

func finish(_ command: MTLCommandBuffer) throws {
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    command.commit()
    guard done.wait(timeout: .now() + 12) == .success else { throw BatchError(stage: "completion-timeout") }
    guard command.status == .completed else { throw command.error ?? BatchError(stage: "execution") }
}

func waitForPipeline<T>(_ start: (@escaping (T?, Error?) -> Void) -> Void) throws -> T {
    let done = DispatchSemaphore(value: 0)
    var state: T?
    var failure: Error?
    start { result, error in
        state = result
        failure = error
        done.signal()
    }
    guard done.wait(timeout: .now() + 20) == .success else { throw BatchError(stage: "pipeline-timeout") }
    if let failure { throw failure }
    return try require(state, "pipeline-result")
}

enum Encoding { case direct, buffer, icb }

struct Batch {
    let gpu: MTLDevice
    let queue: MTLCommandQueue
    let library: MTLLibrary
    let generator: MTLComputePipelineState
    let args: MTLBuffer
    static let canary: UInt32 = 0xdeadbeef
    static let size = MTLSize(width: 64, height: 64, depth: 1)
    static let group = MTLSize(width: 32, height: 1, depth: 1)

    init(gpu: MTLDevice, library: MTLLibrary) throws {
        self.gpu = gpu
        self.library = library
        queue = try require(gpu.makeCommandQueue(), "queue")
        generator = try gpu.makeComputePipelineState(function: require(library.makeFunction(name: "prepare"), "prepare"))
        args = try require(gpu.makeBuffer(length: 56, options: .storageModeShared), "arguments")
    }

    func prepareArguments(_ phase: UInt32, in command: MTLCommandBuffer) throws {
        _ = args.contents().initializeMemory(as: UInt32.self, repeating: Self.canary, count: 14)
        let encoder = try require(command.makeComputeCommandEncoder(), "argument-encoder")
        var phase = phase
        encoder.setComputePipelineState(generator)
        encoder.setBuffer(args, offset: 0, index: 0)
        encoder.setBytes(&phase, length: 4, index: 1)
        let one = MTLSize(width: 1, height: 1, depth: 1)
        encoder.dispatchThreadgroups(one, threadsPerThreadgroup: one)
        encoder.endEncoding()
    }

    func checkArguments(_ phase: UInt32) throws {
        let expected: [UInt32] = [1 + (phase & 1), 1, 1, 2 - (phase & 1), 1, 1,
                                  3, 1, 3 * (phase & 1), 0, 3, 1, 3 * (1 - (phase & 1)), 0]
        for (i, word) in expected.enumerated() where
            args.contents().load(fromByteOffset: i * 4, as: UInt32.self) != word {
            throw BatchError(stage: "argument-word-\(i)")
        }
    }

    func computePipeline(native: Bool, asynchronous: Bool = false) throws -> MTLComputePipelineState {
        let descriptor = MTLComputePipelineDescriptor()
        descriptor.computeFunction = try require(library.makeFunction(name: "fillBatch"), "fillBatch")
        descriptor.supportIndirectCommandBuffers = native
        print("phase=compute-pso icb=\(native) async=\(asynchronous)")
        if asynchronous {
            return try waitForPipeline { done in
                gpu.makeComputePipelineState(descriptor: descriptor, options: []) { state, _, error in
                    done(state, error)
                }
            }
        }
        return try gpu.makeComputePipelineState(descriptor: descriptor, options: [], reflection: nil)
    }

    func compute(_ phase: UInt32, _ pipeline: MTLComputePipelineState, _ encoding: Encoding) throws -> [UInt32] {
        let output = try require(gpu.makeBuffer(length: 512, options: .storageModeShared), "compute-output")
        _ = output.contents().initializeMemory(as: UInt32.self, repeating: Self.canary, count: 128)
        let command = try require(queue.makeCommandBuffer(), "compute-command")
        if encoding == .buffer { try prepareArguments(phase, in: command) }
        let enc = try require(command.makeComputeCommandEncoder(), "compute-encoder")
        enc.setComputePipelineState(pipeline)
        var commands: [MTLIndirectCommandBuffer] = []
        for i in 0..<2 {
            var seed = phase * 2 + UInt32(i)
            enc.setBuffer(output, offset: i * 256, index: 0)
            enc.setBytes(&seed, length: 4, index: 1)
            let count = i == 0 ? 1 + (phase & 1) : 2 - (phase & 1)
            let grid = MTLSize(width: Int(count), height: 1, depth: 1)
            switch encoding {
            case .direct:
                enc.dispatchThreadgroups(grid, threadsPerThreadgroup: Self.group)
            case .buffer:
                enc.dispatchThreadgroups(indirectBuffer: args, indirectBufferOffset: i * 12,
                                         threadsPerThreadgroup: Self.group)
            case .icb:
                let descriptor = MTLIndirectCommandBufferDescriptor()
                descriptor.commandTypes = .concurrentDispatch
                descriptor.inheritPipelineState = true
                descriptor.inheritBuffers = true
                let icb = try require(gpu.makeIndirectCommandBuffer(descriptor: descriptor, maxCommandCount: 1, options: []), "compute-icb")
                icb.indirectComputeCommandAt(0).concurrentDispatchThreadgroups(grid, threadsPerThreadgroup: Self.group)
                enc.executeCommandsInBuffer(icb, range: 0..<1)
                commands.append(icb)
            }
        }
        enc.endEncoding()
        try withExtendedLifetime(commands) { try finish(command) }
        if encoding == .buffer { try checkArguments(phase) }
        let words = Array(UnsafeBufferPointer(start: output.contents().assumingMemoryBound(to: UInt32.self), count: 128))
        for (i, word) in words.enumerated() {
            let lane = UInt32(i / 64), index = UInt32(i % 64)
            let groups = lane == 0 ? 1 + (phase & 1) : 2 - (phase & 1)
            let expected = index < groups * 32 ? (index * 17) ^ ((phase * 2 + lane) * 73) ^ 0x9123 : Self.canary
            guard word == expected else { throw BatchError(stage: "compute-word-\(i)") }
        }
        return words
    }

    func renderPipeline(depth: Bool, native: Bool, asynchronous: Bool = false) throws -> MTLRenderPipelineState {
        let desc = MTLRenderPipelineDescriptor()
        desc.vertexFunction = try require(library.makeFunction(name: "batchVertex"), "batchVertex")
        if depth { desc.depthAttachmentPixelFormat = .depth32Float }
        else {
            desc.fragmentFunction = try require(library.makeFunction(name: "batchColor"), "batchColor")
            desc.colorAttachments[0].pixelFormat = .rgba8Unorm
        }
        desc.supportIndirectCommandBuffers = native
        print("phase=render-pso depth=\(depth) icb=\(native) async=\(asynchronous)")
        if asynchronous {
            return try waitForPipeline { done in
                gpu.makeRenderPipelineState(descriptor: desc, completionHandler: done)
            }
        }
        return try gpu.makeRenderPipelineState(descriptor: desc)
    }

    func render(_ phase: UInt32, depth: Bool, _ pipeline: MTLRenderPipelineState, _ encoding: Encoding) throws -> [UInt32] {
        let format: MTLPixelFormat = depth ? .depth32Float : .rgba8Unorm
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: 64, height: 64, mipmapped: false)
        desc.storageMode = .private
        desc.usage = .renderTarget
        let texture = try require(gpu.makeTexture(descriptor: desc), "render-target")
        let output = try require(gpu.makeBuffer(length: 16384, options: .storageModeShared), "render-output")
        _ = output.contents().initializeMemory(as: UInt32.self, repeating: Self.canary, count: 4096)
        let cmd = try require(queue.makeCommandBuffer(), "render-command")
        if encoding == .buffer { try prepareArguments(phase, in: cmd) }
        let pass = MTLRenderPassDescriptor()
        let attachment: MTLRenderPassAttachmentDescriptor = depth ? pass.depthAttachment : pass.colorAttachments[0]
        attachment.texture = texture
        attachment.loadAction = .clear
        attachment.storeAction = .store
        pass.depthAttachment.clearDepth = 1
        let enc = try require(cmd.makeRenderCommandEncoder(descriptor: pass), "render-encoder")
        enc.setRenderPipelineState(pipeline)
        if depth {
            let ds = MTLDepthStencilDescriptor()
            ds.depthCompareFunction = .less
            ds.isDepthWriteEnabled = true
            enc.setDepthStencilState(try require(gpu.makeDepthStencilState(descriptor: ds), "depth-state"))
        }
        var commands: [MTLIndirectCommandBuffer] = []
        for i in 0..<2 {
            var lane = UInt32(i) ^ (phase & 1)
            enc.setScissorRect(MTLScissorRect(x: i * 32, y: 0, width: 32, height: 64))
            if !depth { enc.setFragmentBytes(&lane, length: 4, index: 0) }
            switch encoding {
            case .direct:
                enc.drawPrimitives(type: .triangle, vertexStart: Int(lane) * 3, vertexCount: 3)
            case .buffer:
                enc.drawPrimitives(type: .triangle, indirectBuffer: args, indirectBufferOffset: 24 + i * 16)
            case .icb:
                let descriptor = MTLIndirectCommandBufferDescriptor()
                descriptor.commandTypes = .draw
                descriptor.inheritPipelineState = true
                descriptor.inheritBuffers = true
                let icb = try require(gpu.makeIndirectCommandBuffer(descriptor: descriptor, maxCommandCount: 1, options: []), "render-icb")
                icb.indirectRenderCommandAt(0).drawPrimitives(.triangle, vertexStart: Int(lane) * 3, vertexCount: 3, instanceCount: 1, baseInstance: 0)
                enc.executeCommandsInBuffer(icb, range: 0..<1)
                commands.append(icb)
            }
        }
        enc.endEncoding()
        let blit = try require(cmd.makeBlitCommandEncoder(), "readback-blit")
        blit.copy(from: texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(),
                  sourceSize: Self.size, to: output, destinationOffset: 0,
                  destinationBytesPerRow: 256, destinationBytesPerImage: 16384)
        blit.endEncoding()
        try withExtendedLifetime(commands) { try finish(cmd) }
        if encoding == .buffer { try checkArguments(phase) }
        let words = Array(UnsafeBufferPointer(start: output.contents().assumingMemoryBound(to: UInt32.self), count: 4096))
        for (i, word) in words.enumerated() {
            let lane = UInt32((i % 64) / 32) ^ (phase & 1)
            let expected: UInt32 = depth ? Float(lane == 0 ? 0.25 : 0.75).bitPattern : (lane == 0 ? 0xff0000ff : 0xff00ff00)
            let matches = depth ? abs(Float(bitPattern: word) - Float(bitPattern: expected)) <= 0.000001 : word == expected
            guard matches else {
                throw BatchError(stage: "render-\(encoding)-pixel-\(i)-actual-\(String(word, radix: 16))-expected-\(String(expected, radix: 16))")
            }
        }
        return words
    }
}

// Attribute dispatch to the loaded implementation without invoking a
// private method or changing the application's Objective-C method table.
func archiveProviders(_ gpu: MTLDevice) {
    let receiver: AnyClass? = object_getClass(gpu as AnyObject)
    for name in ["targetDeviceArchitecture", "newBinaryArchiveWithDescriptor:error:"] {
        guard let method = class_getInstanceMethod(receiver, NSSelectorFromString(name)) else {
            print("selector=\(name) implementation=missing")
            continue
        }
        var info = Dl_info()
        let implementation = unsafeBitCast(method_getImplementation(method), to: UnsafeRawPointer.self)
        let encoding = method_getTypeEncoding(method).map { String(cString: $0) } ?? "unknown"
        let owner = dladdr(implementation, &info) != 0 ?
            info.dli_fname.map { String(cString: $0) } ?? "unknown" : "unknown"
        print("selector=\(name) abi=\(encoding) image=\(owner)")
    }
}

func reportArchiveTarget(_ gpu: MTLDevice) {
    let selector = NSSelectorFromString("targetDeviceArchitecture")
    guard let receiver = gpu as? NSObject,
          let method = class_getInstanceMethod(object_getClass(receiver), selector),
          let encoding = method_getTypeEncoding(method),
          String(cString: encoding) == "@16@0:8" else {
        print("archive-target=unavailable-signature")
        return
    }
    if let target = receiver.perform(selector)?.takeUnretainedValue() {
        print("archive-target-class=\(type(of: target))")
    } else {
        print("archive-target=nil")
    }
}

func recordError(_ error: Error) {
    var current: NSError? = error as NSError
    for index in 0..<8 {
        guard let value = current else { break }
        let info = value.userInfo.compactMapValues { item in
            (item as? String).map { String($0.prefix(2048)) }
        }
        if let data = try? JSONSerialization.data(withJSONObject: [
            "depth": index, "domain": value.domain, "code": value.code,
            "description": String(value.localizedDescription.prefix(2048)), "userInfo": info
        ], options: .sortedKeys) {
            print(String(decoding: data, as: UTF8.self))
        }
        current = value.userInfo[NSUnderlyingErrorKey] as? NSError
    }
}

let cli = CommandLine.arguments
let requested = cli.count > 3 ? cli[3] : ""
let asynchronous = requested.hasSuffix("-async")
let mode = asynchronous ? String(requested.dropLast(6)) : requested
guard cli.count == 5,
      let id = UInt64(cli[1].hasPrefix("0x") ? String(cli[1].dropFirst(2)) : cli[1], radix: 16),
      let repetitions = UInt32(cli[4]), (1...64).contains(repetitions),
      ["compute", "color", "depth", "native-compute", "native-color", "native-depth", "archive", "archive-url"].contains(mode),
      !asynchronous || mode.hasPrefix("native-") else {
    print("usage: nga23_compiler registry-id metallib compute|color|depth|native-compute|native-color|native-depth|archive|archive-url repetitions (optional -async on native modes)")
    exit(2)
}
DispatchQueue.global().asyncAfter(deadline: .now() + 90) { exit(124) }
do {
    let gpu = try require(MTLCopyAllDevices().first { $0.registryID == id }, "device")
    print("device=\(gpu.name) registry=\(gpu.registryID) class=\(type(of: gpu))")
    let libraryURL = URL(fileURLWithPath: cli[2])
    if mode == "archive-url" {
        archiveProviders(gpu)
        reportArchiveTarget(gpu)
        let descriptor = MTLBinaryArchiveDescriptor()
        descriptor.url = libraryURL
        print("phase=archive-open")
        _ = try gpu.makeBinaryArchive(descriptor: descriptor)
        print("phase=archive-opened verification=admission-only")
        exit(0)
    }
    let library = try gpu.makeLibrary(URL: libraryURL)
    print("phase=library-loaded")
    if mode == "archive" {
        archiveProviders(gpu)
        print("phase=archive-create")
        _ = try gpu.makeBinaryArchive(descriptor: MTLBinaryArchiveDescriptor())
        print("phase=archive-created")
        exit(0)
    }
    let batch = try Batch(gpu: gpu, library: library)
    let native = mode.hasPrefix("native-")
    let encoding: Encoding = native ? .icb : .buffer
    if mode.hasSuffix("compute") {
        let direct = try batch.computePipeline(native: false)
        let selected = native ? try batch.computePipeline(native: true, asynchronous: asynchronous) : direct
        guard !native || selected.supportIndirectCommandBuffers else { throw BatchError(stage: "compute-pipeline-icb-not-supported") }
        for i in 0..<repetitions {
            let expected = try batch.compute(i, direct, .direct)
            guard try batch.compute(i, selected, encoding) == expected else { throw BatchError(stage: "compute-comparison") }
        }
    } else {
        let depth = mode.hasSuffix("depth")
        let direct = try batch.renderPipeline(depth: depth, native: false)
        let selected = native ? try batch.renderPipeline(depth: depth, native: true, asynchronous: asynchronous) : direct
        guard !native || selected.supportIndirectCommandBuffers else { throw BatchError(stage: "render-pipeline-icb-not-supported") }
        for i in 0..<repetitions {
            let expected = try batch.render(i, depth: depth, direct, .direct)
            let actual = try batch.render(i, depth: depth, selected, encoding)
            let matches = depth ? zip(actual, expected).allSatisfy {
                abs(Float(bitPattern: $0) - Float(bitPattern: $1)) <= 0.000001
            } : actual == expected
            guard matches else { throw BatchError(stage: "render-comparison") }
        }
    }
    print("PASS \(requested) direct-vs-\(native ? "native-icb" : "gpu-indirect") repetitions=\(repetitions)")
} catch {
    print("FAIL \(error)")
    recordError(error)
    exit(1)
}
