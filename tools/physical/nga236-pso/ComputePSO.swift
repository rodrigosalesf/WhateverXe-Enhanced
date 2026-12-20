import Metal

/// A deliberately bounded ABI for a compute kernel with one writable UInt32 output.
public struct ComputePSO: Sendable {
    public enum Output: Equatable, Sendable {
        case flat(bufferIndex: Int)
        case argumentBuffer(bufferIndex: Int, memberID: Int)

        fileprivate var bufferIndex: Int {
            switch self {
            case .flat(let index), .argumentBuffer(let index, _): return index
            }
        }
    }

    public enum Dispatch: Equatable, Sendable {
        case conventional, nativeICB
    }

    public enum Failure: Error, Equatable {
        case invalidRequirement, libraryDeviceMismatch, functionMissing, computeFunctionRequired
        case reflectionUnavailable, bindingMismatch, unsupportedGroup, nativePipelineUnavailable
        case outputDeviceMismatch, invalidOutputRange, argumentEncoderUnavailable, allocationFailed
    }

    public let function: String
    public let output: Output
    public let dispatch: Dispatch
    public let groupWidth: Int
    public let widthMustBeMultiple: Bool

    public init(function: String, output: Output, dispatch: Dispatch, groupWidth: Int,
                widthMustBeMultiple: Bool = false) throws {
        guard !function.isEmpty, (0..<31).contains(output.bufferIndex),
              (1...1024).contains(groupWidth) else { throw Failure.invalidRequirement }
        if case .argumentBuffer(_, let memberID) = output, memberID < 0 {
            throw Failure.invalidRequirement
        }
        self.function = function
        self.output = output
        self.dispatch = dispatch
        self.groupWidth = groupWidth
        self.widthMustBeMultiple = widthMustBeMultiple
    }

    public struct Prepared {
        public let pipeline: MTLComputePipelineState
        public let groupWidth: Int
        public let output: Output
        public let elementAlignment: Int
        public let elementStride: Int
        public let outputUsage: MTLResourceUsage
        fileprivate let function: MTLFunction

        /// A pair whose shader-visible buffer may be distinct from the underlying output.
        public struct BoundOutput {
            public let bufferIndex: Int
            public let buffer: MTLBuffer
            public let offset: Int
            public let indirectlyWritten: MTLBuffer?
            fileprivate let usage: MTLResourceUsage

            public func set(on encoder: MTLComputeCommandEncoder) {
                if let indirectlyWritten { encoder.useResource(indirectlyWritten, usage: usage) }
                encoder.setBuffer(buffer, offset: offset, index: bufferIndex)
            }
        }

        public func bindOutput(_ buffer: MTLBuffer, offset: Int = 0, elements: Int) throws -> BoundOutput {
            guard buffer.device.registryID == pipeline.device.registryID else { throw Failure.outputDeviceMismatch }
            let (length, overflow) = elements.multipliedReportingOverflow(by: elementStride)
            guard elements > 0, !overflow, offset >= 0, offset.isMultiple(of: elementAlignment),
                  length <= buffer.length, offset <= buffer.length - length else {
                throw Failure.invalidOutputRange
            }
            switch output {
            case .flat(let index):
                return BoundOutput(bufferIndex: index, buffer: buffer, offset: offset, indirectlyWritten: nil, usage: outputUsage)
            case .argumentBuffer(let index, let memberID):
                let encoder = function.makeArgumentEncoder(bufferIndex: index)
                guard encoder.encodedLength > 0 else { throw Failure.argumentEncoderUnavailable }
                guard let argument = pipeline.device.makeBuffer(length: encoder.encodedLength,
                                                                options: .storageModeShared) else {
                    throw Failure.allocationFailed
                }
                encoder.setArgumentBuffer(argument, offset: 0)
                encoder.setBuffer(buffer, offset: offset, index: memberID)
                return BoundOutput(bufferIndex: index, buffer: argument, offset: 0, indirectlyWritten: buffer, usage: outputUsage)
            }
        }
    }

    /// Compile using Metal and check the independently supplied contract against live reflection.
    /// The original Metal error propagates. An ICB request cannot fall through to another route.
    public func compile(device: MTLDevice, library: MTLLibrary) throws -> Prepared {
        guard library.device.registryID == device.registryID else { throw Failure.libraryDeviceMismatch }
        guard let shader = library.makeFunction(name: function) else { throw Failure.functionMissing }
        guard shader.functionType == .kernel else { throw Failure.computeFunctionRequired }
        let descriptor = MTLComputePipelineDescriptor()
        descriptor.computeFunction = shader
        descriptor.threadGroupSizeIsMultipleOfThreadExecutionWidth = widthMustBeMultiple
        descriptor.supportIndirectCommandBuffers = dispatch == .nativeICB
        var reflection: MTLComputePipelineReflection?
        let state = try device.makeComputePipelineState(descriptor: descriptor, options: [.bindingInfo, .bufferTypeInfo],
                                                        reflection: &reflection)
        if dispatch == .nativeICB && !state.supportIndirectCommandBuffers { throw Failure.nativePipelineUnavailable }
        guard groupWidth <= device.maxThreadsPerThreadgroup.width, groupWidth <= state.maxTotalThreadsPerThreadgroup,
              !widthMustBeMultiple || (state.threadExecutionWidth > 0 &&
                                       groupWidth.isMultiple(of: state.threadExecutionWidth)) else {
            throw Failure.unsupportedGroup
        }
        guard let reflection else { throw Failure.reflectionUnavailable }
        let bindings = reflection.bindings.filter(\.isUsed)
        guard bindings.count == 1, let binding = bindings[0] as? MTLBufferBinding,
              binding.index == output.bufferIndex else { throw Failure.bindingMismatch }

        let pointer: MTLPointerType?
        switch output {
        case .flat:
            guard binding.bufferDataType == .uint, binding.access != .readOnly else { throw Failure.bindingMismatch }
            pointer = binding.bufferPointerType
        case .argumentBuffer(_, let memberID):
            guard binding.bufferDataType == .struct, binding.access == .readOnly,
                  binding.bufferPointerType?.elementIsArgumentBuffer == true,
                  let members = binding.bufferStructType?.members, members.count == 1,
                  members[0].argumentIndex == memberID, members[0].dataType == .pointer else {
                throw Failure.bindingMismatch
            }
            pointer = members[0].pointerType()
        }
        guard let pointer, pointer.elementType == .uint, pointer.access != .readOnly,
              pointer.dataSize == MemoryLayout<UInt32>.stride, pointer.alignment > 0 else {
            throw Failure.bindingMismatch
        }
        let alignment: Int
        switch output {
        case .flat: alignment = max(pointer.alignment, binding.bufferAlignment)
        case .argumentBuffer: alignment = pointer.alignment
        }
        return Prepared(pipeline: state, groupWidth: groupWidth, output: output, elementAlignment: alignment,
                        elementStride: pointer.dataSize, outputUsage: pointer.access == .writeOnly ? .write : [.read, .write],
                        function: shader)
    }
}
