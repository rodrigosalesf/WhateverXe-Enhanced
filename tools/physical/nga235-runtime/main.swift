import Darwin
import Dispatch
import Metal
import WexComputeCommands

private enum Validation: Error {
    case noDevice, noResource, timeout, lostBinding, incorrectWord(slot: Int, index: Int), unexpectedAdmission
}

private func awaitCompletion(_ command: MTLCommandBuffer) throws {
    let completed = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in completed.signal() }
    command.commit()
    guard completed.wait(timeout: .now() + 15) == .success else { throw Validation.timeout }
    guard command.status == .completed else { throw command.error ?? Validation.noResource }
}

private func run(device: MTLDevice, library: MTLLibrary, capacity: Int, trialCount: Int,
                 transport: ComputeCommandList.Transport, argumentBinding: Bool) throws {
    try transport.checkAllocation(on: device, capacity: capacity)
    guard let function = library.makeFunction(name: argumentBinding ? "storeWordsArgument" : "storeWords"),
          let queue = device.makeCommandQueue(), let otherQueue = device.makeCommandQueue(),
          let output = device.makeBuffer(length: 256 * capacity, options: .storageModeShared) else {
        throw Validation.noResource
    }
    let descriptor = MTLComputePipelineDescriptor()
    descriptor.computeFunction = function
    descriptor.supportIndirectCommandBuffers = transport == .native
    let pipeline = try device.makeComputePipelineState(descriptor: descriptor, options: [], reflection: nil)
    let group = MTLSize(width: 32, height: 1, depth: 1)
    let words = output.contents().bindMemory(to: UInt32.self, capacity: capacity * 64)
    let sentinel: UInt32 = 0xdeadbeef
    var batch = try ComputeCommandList(device: device, capacity: capacity)
    var individual: [ComputeCommandList] = []
    for slot in 0..<capacity {
        let groups = MTLSize(width: 1 + slot % 2, height: 1, depth: 1)
        let buffer: MTLBuffer
        let offset: Int
        let length: Int
        let writes: [MTLBuffer]
        if argumentBinding {
            let encoder = function.makeArgumentEncoder(bufferIndex: 0)
            guard encoder.encodedLength > 0,
                  let argument = device.makeBuffer(length: encoder.encodedLength, options: .storageModeShared) else {
                throw Validation.noResource
            }
            encoder.setArgumentBuffer(argument, offset: 0)
            encoder.setBuffer(output, offset: slot * 256, index: 0)
            (buffer, offset, length, writes) = (argument, 0, encoder.encodedLength, [output])
        } else {
            (buffer, offset, length, writes) = (output, slot * 256, 256, [])
        }
        try batch.record(at: slot, threadgroups: groups, buffer: buffer, offset: offset,
                         bindingBytes: length, indirectWrites: writes)
        var single = try ComputeCommandList(device: device, capacity: 1)
        try single.record(at: 0, threadgroups: groups, buffer: buffer, offset: offset,
                          bindingBytes: length, indirectWrites: writes)
        individual.append(single)
    }

    func check(skipping skipped: Int? = nil) throws {
        for slot in 0..<capacity {
            for index in 0..<64 {
                let active = slot != skipped && index < 32 * (1 + slot % 2)
                let expected = active ? (UInt32(index) * 37) ^ 0x2320 : sentinel
                guard words[slot * 64 + index] == expected else {
                    throw Validation.incorrectWord(slot: slot, index: index)
                }
            }
        }
    }

    enum Submission: String, CaseIterable {
        case grouped = "one-command-buffer"
        case queued = "queued-command-buffers"
        case serial = "wait-per-command-buffer"
    }

    func trial(_ submission: Submission) throws -> Double {
        words.update(repeating: sentinel, count: capacity * 64)
        let start = DispatchTime.now().uptimeNanoseconds
        switch submission {
        case .grouped:
            try awaitCompletion(batch.encode(queue: queue, pipeline: pipeline,
                                              threadsPerThreadgroup: group, via: transport))
        case .queued:
            let completed = DispatchGroup()
            var commands: [MTLCommandBuffer] = []
            commands.reserveCapacity(individual.count)
            do {
                for list in individual {
                    let command = try list.encode(queue: queue, pipeline: pipeline,
                                                   threadsPerThreadgroup: group, via: transport)
                    completed.enter()
                    command.addCompletedHandler { _ in completed.leave() }
                    command.commit()
                    commands.append(command)
                }
            } catch {
                // Keep the failed trial's writes ordered before the caller can reuse its output.
                guard completed.wait(timeout: .now() + 15) == .success else { throw Validation.timeout }
                throw error
            }
            guard completed.wait(timeout: .now() + 15) == .success else { throw Validation.timeout }
            for command in commands where command.status != .completed {
                throw command.error ?? Validation.noResource
            }
        case .serial:
            for list in individual {
                try awaitCompletion(list.encode(queue: queue, pipeline: pipeline,
                                                 threadsPerThreadgroup: group, via: transport))
            }
        }
        let elapsed = DispatchTime.now().uptimeNanoseconds - start
        try check()
        return Double(elapsed) / 1_000_000
    }

    let submissions = Submission.allCases
    for route in submissions { _ = try trial(route) }
    var samples: [Submission: [Double]] = [:]
    for trialIndex in 0..<trialCount {
        for offset in submissions.indices {
            let route = submissions[(trialIndex + offset) % submissions.count]
            samples[route, default: []].append(try trial(route))
        }
    }

    let middle = capacity / 2
    words.update(repeating: sentinel, count: capacity * 64)
    let frozen = try batch.encode(queue: queue, pipeline: pipeline,
                                  threadsPerThreadgroup: group, via: transport)
    try batch.reset(middle..<(middle + 1))
    try awaitCompletion(frozen)
    try check()
    words.update(repeating: sentinel, count: capacity * 64)
    try awaitCompletion(batch.encode(queue: otherQueue, pipeline: pipeline,
                                     threadsPerThreadgroup: group, via: transport))
    try check(skipping: middle)

    var disposable = try ComputeCommandList(device: device, capacity: 1)
    weak var observedBinding: (any MTLBuffer)?
    do {
        let layout = argumentBinding ? function.makeArgumentEncoder(bufferIndex: 0) : nil
        let required = layout?.encodedLength ?? 256
        guard required > 0, let binding = device.makeBuffer(length: required, options: .storageModeShared) else {
            throw Validation.noResource
        }
        if let layout {
            layout.setArgumentBuffer(binding, offset: 0)
            layout.setBuffer(output, offset: middle * 256, index: 0)
        }
        observedBinding = binding
        try disposable.record(at: 0, threadgroups: MTLSize(width: 1, height: 1, depth: 1),
                              buffer: binding, bindingBytes: required, indirectWrites: layout == nil ? [] : [output])
    }
    let detached = try disposable.encode(queue: queue, pipeline: pipeline,
                                         threadsPerThreadgroup: group, via: transport)
    try disposable.reset(0..<1)
    guard observedBinding != nil else { throw Validation.lostBinding }
    try awaitCompletion(detached)

    do {
        try batch.record(at: capacity, threadgroups: group, buffer: output, bindingBytes: 4)
        throw Validation.unexpectedAdmission
    } catch ComputeCommandList.Failure.invalidIndex {}
    do {
        try batch.record(at: 0, threadgroups: group, buffer: output, offset: Int.max - 3, bindingBytes: 4)
        throw Validation.unexpectedAdmission
    } catch ComputeCommandList.Failure.invalidBinding {}
    try batch.reset(0..<capacity)
    do {
        _ = try batch.encode(queue: queue, pipeline: pipeline, threadsPerThreadgroup: group, via: transport)
        throw Validation.unexpectedAdmission
    } catch ComputeCommandList.Failure.emptyList {}

    func percentile(_ samples: [Double], _ probability: Double) -> Double {
        let ordered = samples.sorted()
        return ordered[max(0, Int((Double(ordered.count) * probability).rounded(.up)) - 1)]
    }

    print("route=\(transport.rawValue) binding=\(argumentBinding ? "argument" : "flat") slots=\(capacity) count=\(trialCount)")
    for submission in submissions {
        guard let samples = samples[submission] else { continue }
        let label = submission.rawValue
        print("\(label) median_ms=\(percentile(samples, 0.50)) p95_ms=\(percentile(samples, 0.95)) p99_ms=\(percentile(samples, 0.99))")
        print("\(label) samples_ms=\(samples.map { String($0) }.joined(separator: ","))")
    }
    print("PASS measured_words=\(trialCount * submissions.count * capacity * 64) reset=verified snapshot=verified retained_binding=verified second_queue=verified")
}

let cli = CommandLine.arguments
guard cli.count == 7,
      let registry = UInt64(cli[1].hasPrefix("0x") ? String(cli[1].dropFirst(2)) : cli[1], radix: 16),
      let transport = ComputeCommandList.Transport(rawValue: cli[3]),
      let capacity = Int(cli[4]), (2...64).contains(capacity),
      let trials = Int(cli[5]), (1...100).contains(trials),
      ["flat", "argument"].contains(cli[6]) else {
    print("usage: wex_compute_batch registry-id Compute.metallib translated|native slots trials flat|argument")
    exit(2)
}
do {
    guard let device = MTLCopyAllDevices().first(where: { $0.registryID == registry }) else {
        throw Validation.noDevice
    }
    let library = try device.makeLibrary(URL: URL(fileURLWithPath: cli[2]))
    try run(device: device, library: library, capacity: capacity, trialCount: trials,
            transport: transport, argumentBinding: cli[6] == "argument")
} catch {
    print("FAIL \(error)")
    exit(1)
}
