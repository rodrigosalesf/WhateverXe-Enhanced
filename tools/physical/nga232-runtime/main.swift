import Darwin
import Foundation
import Metal

let args = CommandLine.arguments
guard (5...6).contains(args.count),
      let registry = UInt64(args[1].hasPrefix("0x") ? String(args[1].dropFirst(2)) : args[1], radix: 16),
      let route = ComputeRoute(rawValue: args[3]),
      let repetitions = Int(args[4]), (1...64).contains(repetitions),
      let binding = ComputeBinding(rawValue: args.count == 6 ? args[5] : "flat") else {
    print("usage: wex_compute registry-id Compute.metallib route repetitions [flat|argument]")
    exit(2)
}
do {
    guard let gpu = MTLCopyAllDevices().first(where: { $0.registryID == registry }) else {
        throw ComputeFailure("Metal device not found")
    }
    print("device=\(gpu.name) registry=\(String(registry, radix: 16)) requested=\(route.rawValue)")
    let library = try gpu.makeLibrary(URL: URL(fileURLWithPath: args[2]))
    print("binding=\(binding.rawValue)")
    let runtime = try ComputeRuntime(gpu: gpu, library: library, request: route, binding: binding)
    print("route=\(runtime.route.rawValue)")
    if let reason = runtime.fallbackReason { print("fallback=\(reason)") }
    for _ in 0..<repetitions {
        let words = try runtime.execute()
        for (index, actual) in words.enumerated() {
            let expected = (UInt32(index) * 37) ^ 0x2320
            guard actual == expected else {
                throw ComputeFailure("word \(index) read \(actual), expected \(expected)")
            }
        }
    }
    print("PASS verified_words=\(ComputeRuntime.wordCount * repetitions)")
} catch {
    let failure = error as NSError
    print("error_domain=\(failure.domain) error_code=\(failure.code)")
    print("FAIL \(failure)")
    if let failure = error as? ComputeFailure { print(failure.description) }
    exit(1)
}
