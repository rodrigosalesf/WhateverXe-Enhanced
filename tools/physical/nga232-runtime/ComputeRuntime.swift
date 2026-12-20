import Dispatch
import Foundation
import Metal

enum ComputeBinding: String {
    case flat, argument
}

enum ComputeRoute: String {
    case direct, indirect
    case preferICB = "prefer-icb"
    case inherited = "native-inherited"
    case explicit = "native-explicit"
    case width = "native-width"
}

struct ComputeFailure: Error, CustomStringConvertible {
    let description: String
    init(_ reason: String) { description = reason }
}

struct ComputeRuntime {
    static let wordCount = 64
    static let group = MTLSize(width: 32, height: 1, depth: 1)
    static let grid = MTLSize(width: 2, height: 1, depth: 1)

    private let gpu: MTLDevice
    private let queue: MTLCommandQueue
    private let pipeline: MTLComputePipelineState
    private let prepare: MTLComputePipelineState?
    private let argumentFunction: MTLFunction?
    let route: ComputeRoute
    let fallbackReason: String?

    private static func makeIndirectCommands(on gpu: MTLDevice, inherited: Bool) -> MTLIndirectCommandBuffer? {
        let descriptor = MTLIndirectCommandBufferDescriptor()
        descriptor.commandTypes = .concurrentDispatch
        descriptor.inheritPipelineState = inherited
        descriptor.inheritBuffers = inherited
        descriptor.maxKernelBufferBindCount = inherited ? 0 : 1
        return gpu.makeIndirectCommandBuffer(descriptor: descriptor, maxCommandCount: 1, options: [])
    }

    init(gpu: MTLDevice, library: MTLLibrary, request: ComputeRoute, binding: ComputeBinding = .flat) throws {
        guard library.device.registryID == gpu.registryID else {
            throw ComputeFailure("library belongs to a different Metal device")
        }
        self.gpu = gpu
        let name = binding == .flat ? "storeWords" : "storeWordsArgument"
        guard let function = library.makeFunction(name: name) else {
            throw ComputeFailure("missing \(name)")
        }
        argumentFunction = binding == .argument ? function : nil
        let descriptor = MTLComputePipelineDescriptor()
        descriptor.computeFunction = function
        descriptor.threadGroupSizeIsMultipleOfThreadExecutionWidth = request == .width
        var actual = request == .preferICB ? .inherited : request
        var reason: String?
        if request == .preferICB && Self.makeIndirectCommands(on: gpu, inherited: true) == nil {
            actual = .indirect
            reason = "device could not allocate an indirect command buffer"
        }
        descriptor.supportIndirectCommandBuffers = actual != .direct && actual != .indirect
        do {
            pipeline = try gpu.makeComputePipelineState(descriptor: descriptor, options: [], reflection: nil)
        } catch {
            let error = error as NSError
            guard request == .preferICB, descriptor.supportIndirectCommandBuffers,
                  error.domain == "CompilerError", error.code == 2,
                  error.localizedDescription == "Xe compiler unsupported compute state" else { throw error }
            reason = error.localizedDescription
            actual = .indirect
            descriptor.supportIndirectCommandBuffers = false
            pipeline = try gpu.makeComputePipelineState(descriptor: descriptor, options: [], reflection: nil)
        }
        if descriptor.supportIndirectCommandBuffers && !pipeline.supportIndirectCommandBuffers {
            throw ComputeFailure("PSO did not report ICB support")
        }
        guard pipeline.maxTotalThreadsPerThreadgroup >= Self.group.width,
              request != .width || (pipeline.threadExecutionWidth > 0 &&
                                     Self.group.width % pipeline.threadExecutionWidth == 0) else {
            throw ComputeFailure("pipeline does not support the qualified threadgroup width")
        }
        if actual == .indirect {
            guard let generator = library.makeFunction(name: "prepareGrid") else {
                throw ComputeFailure("missing prepareGrid")
            }
            prepare = try gpu.makeComputePipelineState(function: generator)
        } else {
            prepare = nil
        }
        guard let queue = gpu.makeCommandQueue() else { throw ComputeFailure("no command queue") }
        self.queue = queue
        route = actual
        fallbackReason = reason
    }

    func execute() throws -> [UInt32] {
        let count = Self.wordCount
        guard let buffer = gpu.makeBuffer(length: count * MemoryLayout<UInt32>.stride,
                                          options: .storageModeShared),
              let command = queue.makeCommandBuffer() else {
            throw ComputeFailure("no output buffer or command buffer")
        }
        let words = buffer.contents().bindMemory(to: UInt32.self, capacity: count)
        words.initialize(repeating: 0xdeadbeef, count: count)

        var boundBuffer = buffer
        if let argumentFunction {
            let layout = argumentFunction.makeArgumentEncoder(bufferIndex: 0)
            guard layout.encodedLength > 0,
                  let arguments = gpu.makeBuffer(length: layout.encodedLength, options: .storageModeShared) else {
                throw ComputeFailure("no argument-buffer storage")
            }
            layout.setArgumentBuffer(arguments, offset: 0)
            layout.setBuffer(buffer, offset: 0, index: 0)
            boundBuffer = arguments
        }

        var arguments: MTLBuffer?
        if let prepare {
            guard let buffer = gpu.makeBuffer(length: 3 * MemoryLayout<UInt32>.stride, options: .storageModeShared),
                  let encoder = command.makeComputeCommandEncoder() else {
                throw ComputeFailure("no indirect argument resources")
            }
            encoder.setComputePipelineState(prepare)
            encoder.setBuffer(buffer, offset: 0, index: 0)
            let unit = MTLSize(width: 1, height: 1, depth: 1)
            encoder.dispatchThreadgroups(unit, threadsPerThreadgroup: unit)
            encoder.endEncoding()
            arguments = buffer
        }

        guard let encoder = command.makeComputeCommandEncoder() else {
            throw ComputeFailure("no compute encoder")
        }
        if argumentFunction != nil {
            encoder.useResource(buffer, usage: .write)
        }
        var indirectCommands: MTLIndirectCommandBuffer?
        switch route {
        case .inherited, .explicit, .width:
            let inherited = route != .explicit
            guard let commands = Self.makeIndirectCommands(on: gpu, inherited: inherited) else {
                encoder.endEncoding()
                throw ComputeFailure("no indirect command buffer")
            }
            let entry = commands.indirectComputeCommandAt(0)
            if inherited {
                encoder.setComputePipelineState(pipeline)
                encoder.setBuffer(boundBuffer, offset: 0, index: 0)
            } else {
                entry.setComputePipelineState(pipeline)
                entry.setKernelBuffer(boundBuffer, offset: 0, at: 0)
            }
            if argumentFunction == nil {
                encoder.useResource(buffer, usage: .write)
            } else if !inherited {
                encoder.useResource(boundBuffer, usage: .read)
            }
            entry.concurrentDispatchThreadgroups(Self.grid, threadsPerThreadgroup: Self.group)
            encoder.executeCommandsInBuffer(commands, range: 0..<1)
            indirectCommands = commands
        case .direct, .indirect:
            encoder.setComputePipelineState(pipeline)
            encoder.setBuffer(boundBuffer, offset: 0, index: 0)
            if let arguments {
                encoder.dispatchThreadgroups(indirectBuffer: arguments, indirectBufferOffset: 0,
                                             threadsPerThreadgroup: Self.group)
            } else {
                encoder.dispatchThreadgroups(Self.grid, threadsPerThreadgroup: Self.group)
            }
        case .preferICB:
            encoder.endEncoding()
            throw ComputeFailure("route was not selected before encoding")
        }
        encoder.endEncoding()
        return try withExtendedLifetime((buffer, boundBuffer, arguments, indirectCommands)) {
            let done = DispatchSemaphore(value: 0)
            command.addCompletedHandler { _ in done.signal() }
            command.commit()
            guard done.wait(timeout: .now() + 15) == .success else { throw ComputeFailure("GPU completion timed out") }
            guard command.status == .completed else { throw command.error ?? ComputeFailure("GPU command failed") }
            return Array(UnsafeBufferPointer(start: words, count: count))
        }
    }
}
