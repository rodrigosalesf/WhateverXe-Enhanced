import Darwin
import Dispatch
import Metal

private enum ProbeError: Error {
    case setup, directCompletion, readback(slot: Int, index: Int, expected: UInt32, found: UInt32)
    case invalidInputAccepted, wrongValidationError
}

private let sentinel: UInt32 = 0xdeadbeef
private let count = 32

private func expected(_ index: Int) -> UInt32 { (UInt32(index) * 37) ^ 0x2320 }

private func initialize(_ buffers: [MTLBuffer]) {
    for buffer in buffers {
        buffer.contents().bindMemory(to: UInt32.self, capacity: count).update(repeating: sentinel, count: count)
    }
}

private func verify(_ buffers: [MTLBuffer], active: Set<Int>) throws {
    for (slot, buffer) in buffers.enumerated() {
        let result = buffer.contents().bindMemory(to: UInt32.self, capacity: count)
        for index in 0..<count {
            let value = active.contains(slot) ? expected(index) : sentinel
            guard result[index] == value else {
                throw ProbeError.readback(slot: slot, index: index, expected: value, found: result[index])
            }
        }
    }
}

private func direct(_ library: MTLLibrary, _ queue: MTLCommandQueue, _ buffer: MTLBuffer) throws {
    let requested = try ComputePSO(function: "storeWords", output: .flat(bufferIndex: 0),
                                   dispatch: .conventional, groupWidth: count)
    let prepared = try requested.compile(device: queue.device, library: library)
    let binding = try prepared.bindOutput(buffer, elements: count)
    guard let command = queue.makeCommandBuffer(), let encoder = command.makeComputeCommandEncoder() else {
        throw ProbeError.setup
    }
    encoder.setComputePipelineState(prepared.pipeline)
    binding.set(on: encoder)
    encoder.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1),
                                 threadsPerThreadgroup: MTLSize(width: count, height: 1, depth: 1))
    encoder.endEncoding()
    let complete = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in complete.signal() }
    command.commit()
    guard complete.wait(timeout: .now() + 15) == .success, command.status == .completed else {
        throw ProbeError.directCompletion
    }
    try verify([buffer], active: [0])
}

private func caseFailure(_ expected: NativeComputeICB.Failure, _ body: () throws -> Void) throws {
    do {
        try body()
        throw ProbeError.invalidInputAccepted
    } catch let error as NativeComputeICB.Failure {
        guard error == expected else { throw ProbeError.wrongValidationError }
    }
}

private func hostTests() throws {
    try NativeComputeICB.validateCapacity(1)
    try NativeComputeICB.validateCapacity(1024)
    for value in [Int.min, 0, 1025, Int.max] {
        try caseFailure(.invalidCapacity) {
            try NativeComputeICB.validateCapacity(value)
        }
    }
    try NativeComputeICB.validateRange(0..<2, capacity: 2)
    for range in [-1..<1, 0..<0, 1..<3] {
        try caseFailure(.invalidRange) {
            try NativeComputeICB.validateRange(range, capacity: 2)
        }
    }
    let dimensions = MTLSize(width: 128, height: 16, depth: 4)
    try NativeComputeICB.validateGrid(dimensions)
    try NativeComputeICB.validateGroup(MTLSize(width: 2, height: 8, depth: 1), limit: dimensions, total: 16)
    for invalid in [MTLSize(width: 8, height: 4, depth: 1), MTLSize(width: 0, height: 1, depth: 1)] {
        try caseFailure(.invalidGroup) {
            try NativeComputeICB.validateGroup(invalid, limit: dimensions, total: 16)
        }
    }
    try caseFailure(.invalidGrid) {
        try NativeComputeICB.validateGrid(MTLSize(width: Int.max, height: 1, depth: 1))
    }
    try NativeComputeICB.validateBinding(length: 128, offset: 64, bytes: 64)
    for offset in [-1, 1, 68, Int.max - 3] {
        try caseFailure(.invalidBinding) {
            try NativeComputeICB.validateBinding(length: 128, offset: offset, bytes: 64)
        }
    }
    try caseFailure(.invalidBinding) {
        try NativeComputeICB.validateBinding(length: 128, offset: 0, bytes: 0)
    }
    try NativeComputeICB.validateDisjointBindings([16..<32, 0..<16, 48..<64])
    for ranges in [[0..<16, 15..<32], [0..<16, 0..<16], [0..<64, 16..<32]] {
        try caseFailure(.overlappingBindings) {
            try NativeComputeICB.validateDisjointBindings(ranges)
        }
    }
    print("PASS native ICB host validation")
}

let args = CommandLine.arguments
if args == [args[0], "--self-test"] {
    do { try hostTests() } catch {
        print("FAIL phase=host-validation error=\(error)")
        exit(1)
    }
    exit(0)
}
if args == [args[0], "--list"] {
    for device in MTLCopyAllDevices() {
        print(String(device.registryID, radix: 16) + " " + device.name)
    }
    exit(0)
}
let runtimeSource = args.count == 4 && args[3] == "--runtime-source"
guard args.count == 3 || runtimeSource else {
    print("usage: wex_native_icb registry-id Compute.metallib | registry-id Compute.metal --runtime-source")
    exit(2)
}
var phase = "setup"
do {
    let raw = args[1].hasPrefix("0x") ? String(args[1].dropFirst(2)) : args[1]
    guard let registry = UInt64(raw, radix: 16),
          let device = MTLCopyAllDevices().first(where: { $0.registryID == registry }),
          let first = device.makeCommandQueue(), let second = device.makeCommandQueue(),
          let a = device.makeBuffer(length: 4 * count, options: .storageModeShared),
          let b = device.makeBuffer(length: 4 * count, options: .storageModeShared) else {
        throw ProbeError.setup
    }
    let url = URL(fileURLWithPath: args[2])
    let library: MTLLibrary
    if runtimeSource {
        library = try device.makeLibrary(source: String(contentsOf: url, encoding: .utf8), options: nil)
    } else {
        library = try device.makeLibrary(URL: url)
    }
    print("library source=\(runtimeSource ? "runtime-MSL" : "offline-metallib") mac2=\(device.supportsFamily(.mac2))")
    let buffers = [a, b]
    initialize(buffers)
    phase = "direct-control"
    try direct(library, first, a)
    print("PASS direct-control verified_words=32 registry=\(String(registry, radix: 16))")
    let allocation = Result { try NativeComputeICB(device: device, capacity: 2) }
    switch allocation {
    case .success(let icb): print("PASS native-allocation slots=\(icb.capacity)")
    case .failure(let error): print("FAIL phase=allocation error=\(error)")
    }
    let request = try ComputePSO(function: "storeWords", output: .flat(bufferIndex: 0),
                                 dispatch: .nativeICB, groupWidth: count)
    let compilation = Result { try request.compile(device: device, library: library) }
    switch compilation {
    case .success: print("PASS native-pipeline")
    case .failure(let error):
        let diagnostic = error as NSError
        print("FAIL phase=pipeline domain=\(diagnostic.domain) code=\(diagnostic.code) detail=\(diagnostic.localizedDescription)")
    }
    guard case .success(let icb) = allocation, case .success(let prepared) = compilation else {
        print("BLOCKED native-readback prerequisites=allocation,pipeline")
        exit(1)
    }
    phase = "native-readback"
    let grid = MTLSize(width: 1, height: 1, depth: 1)
    let group = MTLSize(width: count, height: 1, depth: 1)
    let bindingBytes = prepared.elementStride * count
    try icb.record(at: 0, grid: grid, group: group, output: a, bindingBytes: bindingBytes)
    try icb.record(at: 1, grid: grid, group: group, output: a, bindingBytes: bindingBytes)
    initialize(buffers)
    try caseFailure(.overlappingBindings) {
        try icb.execute(0..<2, on: first, pipeline: prepared)
    }
    try verify(buffers, active: [])
    let binding = try prepared.bindOutput(b, elements: count)
    try icb.record(at: 1, grid: grid, group: group, output: binding.buffer,
                   offset: binding.offset, bindingBytes: bindingBytes)
    initialize(buffers)
    try icb.execute(0..<2, on: first, pipeline: prepared)
    try verify(buffers, active: [0, 1])
    try icb.reset(1..<2)
    initialize(buffers)
    try icb.execute(0..<2, on: second, pipeline: prepared)
    try verify(buffers, active: [0])
    try icb.record(at: 1, grid: grid, group: group, output: b, bindingBytes: 4 * count)
    initialize(buffers)
    try icb.execute(0..<2, on: second, pipeline: prepared)
    try verify(buffers, active: [0, 1])
    print("PASS native-readback verified_positions=192 reset=verified rerecord=verified second_queue=verified overlap_rejected=verified")
} catch let error as NativeComputeICB.Failure {
    print("FAIL phase=\(error.phase) error=\(error)")
    exit(1)
} catch {
    print("FAIL phase=\(phase) error=\(error)")
    exit(1)
}
