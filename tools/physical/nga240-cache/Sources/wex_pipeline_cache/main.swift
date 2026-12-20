import Dispatch
import Foundation
import Metal
import WexComputeCache

private enum ExperimentError: Error {
    case arguments, device, resources, timeout, execution, wrongResult, wrongReuse
}

private func verify(_ pipeline: MTLComputePipelineState, factor: UInt32, salt: UInt32,
                    device: MTLDevice, queue: MTLCommandQueue) throws {
    let count = 32
    guard let output = device.makeBuffer(length: count * 4, options: .storageModeShared),
          let command = queue.makeCommandBuffer(), let encoder = command.makeComputeCommandEncoder() else {
        throw ExperimentError.resources
    }
    let words = output.contents().bindMemory(to: UInt32.self, capacity: count)
    words.initialize(repeating: .max, count: count)
    encoder.setComputePipelineState(pipeline)
    encoder.setBuffer(output, offset: 0, index: 0)
    encoder.dispatchThreadgroups(.init(width: 1, height: 1, depth: 1),
                                 threadsPerThreadgroup: .init(width: count, height: 1, depth: 1))
    encoder.endEncoding()
    let completed = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in completed.signal() }
    command.commit()
    guard completed.wait(timeout: .now() + 10) == .success else { throw ExperimentError.timeout }
    guard command.status == .completed else { throw command.error ?? ExperimentError.execution }
    guard (0..<count).allSatisfy({ words[$0] == (UInt32($0) &* factor ^ salt) }) else {
        throw ExperimentError.wrongResult
    }
}

private func percentile(_ samples: [Double], _ p: Double) -> Double {
    let sorted = samples.sorted()
    return sorted[max(0, Int((Double(sorted.count) * p).rounded(.up)) - 1)]
}

private func run() throws {
    let arguments = CommandLine.arguments
    guard arguments.count == 4, arguments[1].hasPrefix("0x"),
          let registry = UInt64(arguments[1].dropFirst(2), radix: 16),
          let rounds = Int(arguments[3]), (1...100).contains(rounds) else { throw ExperimentError.arguments }
    guard let device = MTLCopyAllDevices().first(where: { $0.registryID == registry }),
          let queue = device.makeCommandQueue() else { throw ExperimentError.device }
    let library = try device.makeLibrary(URL: URL(fileURLWithPath: arguments[2]))
    let cache = try ComputePipelineCache(device: device, library: library, capacity: 8)
    let factor: UInt32 = 37
    let salts: [UInt32] = [0x2401, 0x2402, 0x2411, 0x2441, 0x2412, 0x2405, 0x2406, 0x2407]
    let requests = try salts.map {
        try ComputePipelineCache.Request(function: "cache_mix", constants: [
            .init(index: 2, value: $0), .init(index: 0, value: factor),
        ])
    }
    for (index, request) in requests.enumerated() {
        let miss = try cache.pipeline(for: request)
        guard !miss.reused else { throw ExperimentError.wrongReuse }
        try verify(miss.pipeline, factor: factor, salt: salts[index], device: device, queue: queue)
    }
    var cached: [Double] = []
    var uncached: [Double] = []

    func measure(_ request: ComputePipelineCache.Request, index: Int, useCache: Bool) throws {
        let start = DispatchTime.now().uptimeNanoseconds
        let result: MTLComputePipelineState
        if useCache {
            let lookup = try cache.pipeline(for: request)
            guard lookup.reused else { throw ExperimentError.wrongReuse }
            result = lookup.pipeline
        } else {
            result = try cache.buildUncached(request)
        }
        let elapsed = Double(DispatchTime.now().uptimeNanoseconds - start) / 1_000_000
        if useCache { cached.append(elapsed) } else { uncached.append(elapsed) }
        try verify(result, factor: factor, salt: salts[index], device: device, queue: queue)
    }

    for round in 0..<rounds {
        for (index, request) in requests.enumerated() {
            for cachedFirst in [round.isMultiple(of: 2), !round.isMultiple(of: 2)] {
                try measure(request, index: index, useCache: cachedFirst)
            }
        }
    }
    let held = try cache.pipeline(for: requests[0]).pipeline
    cache.invalidateAll()
    let afterInvalidation = try cache.pipeline(for: requests[0])
    guard !afterInvalidation.reused else { throw ExperimentError.wrongReuse }
    try verify(held, factor: factor, salt: salts[0], device: device, queue: queue)
    try verify(afterInvalidation.pipeline, factor: factor, salt: salts[0], device: device, queue: queue)
    print("device=\(device.name) registry=0x\(String(registry, radix: 16)) keys=\(requests.count) rounds=\(rounds)")
    for (name, samples) in [("cache-hit", cached), ("uncached-api", uncached)] {
        print("\(name) median_ms=\(percentile(samples, 0.5)) p95_ms=\(percentile(samples, 0.95)) count=\(samples.count)")
        print("\(name) samples_ms=\(samples.map { String($0) }.joined(separator: ","))")
    }
    print("PASS verified_words=\((cached.count + uncached.count + requests.count + 2) * 32) retained_after_invalidation=verified")
}

do {
    try run()
} catch ExperimentError.arguments {
    fputs("usage: wex_pipeline_cache 0xregistryID CacheWorkload.metallib rounds\n", stderr)
    exit(2)
} catch {
    print("FAIL \(error)")
    exit(1)
}
