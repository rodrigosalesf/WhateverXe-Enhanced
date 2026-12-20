import Metal

/// Two private buffers in an untracked heap with explicit producer/consumer fences.
/// Each instance is owned by a single encode sequence. The caller submits it once.
public struct FencedHeapBuffers {
    public enum Failure: Error { case invalidLength, sizeOverflow, allocation, wrongDevice, overlappingCopy }
    public let heap: MTLHeap
    public let input: MTLBuffer
    public let output: MTLBuffer
    private let uploaded: MTLFence
    private let transformed: MTLFence

    public init(device: MTLDevice, length: Int) throws {
        guard length > 0, length.isMultiple(of: 4), length <= device.maxBufferLength else { throw Failure.invalidLength }
        let resourceOptions: MTLResourceOptions = [.storageModePrivate, .hazardTrackingModeUntracked]
        let allocation = device.heapBufferSizeAndAlign(length: length, options: resourceOptions)
        let (pair, overflow) = allocation.size.multipliedReportingOverflow(by: 2)
        let (size, overflowAlign) = pair.addingReportingOverflow(allocation.align)
        guard !overflow, !overflowAlign else { throw Failure.sizeOverflow }
        let descriptor = MTLHeapDescriptor()
        descriptor.storageMode = .private
        descriptor.hazardTrackingMode = .untracked
        descriptor.size = size
        guard let heap = device.makeHeap(descriptor: descriptor),
              let input = heap.makeBuffer(length: length, options: resourceOptions),
              let output = heap.makeBuffer(length: length, options: resourceOptions),
              let uploaded = device.makeFence(), let transformed = device.makeFence() else {
            throw Failure.allocation
        }
        self.heap = heap
        self.input = input
        self.output = output
        self.uploaded = uploaded
        self.transformed = transformed
    }

    public func upload(_ source: MTLBuffer, using blit: MTLBlitCommandEncoder) throws {
        guard source.device === heap.device,
              blit.device === heap.device else { throw Failure.wrongDevice }
        guard source !== input else { throw Failure.overlappingCopy }
        guard source.length >= input.length else { throw Failure.invalidLength }
        blit.copy(from: source, sourceOffset: 0, to: input, destinationOffset: 0, size: input.length)
        blit.updateFence(uploaded)
    }

    public func bind(using compute: MTLComputeCommandEncoder) throws {
        guard compute.device === heap.device else { throw Failure.wrongDevice }
        compute.waitForFence(uploaded)
        compute.setBuffer(input, offset: 0, index: 0)
        compute.setBuffer(output, offset: 0, index: 1)
    }

    public func finish(using compute: MTLComputeCommandEncoder) throws {
        guard compute.device === heap.device else { throw Failure.wrongDevice }
        compute.updateFence(transformed)
    }

    public func download(to destination: MTLBuffer, using blit: MTLBlitCommandEncoder) throws {
        guard destination.device === heap.device,
              blit.device === heap.device else { throw Failure.wrongDevice }
        guard destination !== output else { throw Failure.overlappingCopy }
        guard destination.length >= output.length else { throw Failure.invalidLength }
        blit.waitForFence(transformed)
        blit.copy(from: output, sourceOffset: 0, to: destination, destinationOffset: 0, size: output.length)
    }
}
