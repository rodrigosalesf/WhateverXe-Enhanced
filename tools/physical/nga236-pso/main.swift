import Darwin
import Dispatch
import Foundation
import Metal

private enum ProbeFailure: Error { case device, resources, timeout, incorrectOutput, unexpectedAdmission }

private func exercise(_ spec: ComputePSO, on gpu: MTLDevice, library: MTLLibrary) throws {
    let prepared = try spec.compile(device: gpu, library: library)
    if spec.dispatch == .nativeICB {
        print("PASS native-pso-only compatible=true")
        return
    }
    let count = 64
    let offset = 32
    guard let output = gpu.makeBuffer(length: offset + 4 * count + 32, options: .storageModeShared),
          let queue = gpu.makeCommandQueue(), let buffer = queue.makeCommandBuffer() else { throw ProbeFailure.resources }
    do {
        _ = try prepared.bindOutput(output, offset: Int.max - 3, elements: count)
        throw ProbeFailure.unexpectedAdmission
    } catch ComputePSO.Failure.invalidOutputRange {}
    let words = output.contents().bindMemory(to: UInt32.self, capacity: output.length / 4)
    words.initialize(repeating: 0xdeadbeef, count: output.length / 4)
    let binding = try prepared.bindOutput(output, offset: offset, elements: count)
    guard let encoder = buffer.makeComputeCommandEncoder() else { throw ProbeFailure.resources }
    encoder.setComputePipelineState(prepared.pipeline)
    binding.set(on: encoder)
    encoder.dispatchThreadgroups(MTLSize(width: count / prepared.groupWidth, height: 1, depth: 1),
                                threadsPerThreadgroup: MTLSize(width: prepared.groupWidth, height: 1, depth: 1))
    encoder.endEncoding()
    let done = DispatchSemaphore(value: 0)
    buffer.addCompletedHandler { _ in done.signal() }
    buffer.commit()
    guard done.wait(timeout: .now() + 12) == .success else { throw ProbeFailure.timeout }
    guard buffer.status == .completed else { throw buffer.error ?? ProbeFailure.resources }
    let origin = offset / 4
    for index in 0..<(output.length / 4) {
        let delta = index - origin
        let expected = (0..<count).contains(delta) ? (UInt32(delta) * 37) ^ 0x2320 : 0xdeadbeef
        guard words[index] == expected else { throw ProbeFailure.incorrectOutput }
    }
    print("PASS typed-pso output_words=\(count) sentinel_words=\(output.length / 4 - count) stride=\(prepared.elementStride)")
}

private func tests() throws {
    _ = try ComputePSO(function: "storeWords", output: .flat(bufferIndex: 0), dispatch: .conventional, groupWidth: 32)
    let wrong: [(String, ComputePSO.Output, Int)] = [
        ("", .flat(bufferIndex: 0), 32), ("x", .flat(bufferIndex: -1), 32),
        ("x", .flat(bufferIndex: 31), 32), ("x", .flat(bufferIndex: 0), 0),
        ("x", .flat(bufferIndex: 0), Int.max), ("x", .argumentBuffer(bufferIndex: 0, memberID: -1), 32),
    ]
    for (function, layout, width) in wrong {
        do {
            _ = try ComputePSO(function: function, output: layout, dispatch: .nativeICB, groupWidth: width)
            throw ProbeFailure.unexpectedAdmission
        } catch ComputePSO.Failure.invalidRequirement {}
    }
    print("PASS typed PSO host validation")
}

let cli = CommandLine.arguments
if cli.count == 2, cli[1] == "--self-test" {
    do { try tests() } catch { print("FAIL \(error)"); exit(1) }
    exit(0)
}
guard cli.count == 4, let registry = UInt64(cli[1].hasPrefix("0x") ? String(cli[1].dropFirst(2)) : cli[1], radix: 16),
      ["flat", "argument", "native-flat", "native-argument", "wrong-member", "wrong-kind", "missing-function"].contains(cli[3]) else {
    print("usage: wex_pso registry-id Compute.metallib flat|argument|native-flat|native-argument|wrong-member|wrong-kind|missing-function")
    exit(2)
}
do {
    let mode = cli[3]
    guard let gpu = MTLCopyAllDevices().first(where: { $0.registryID == registry }) else { throw ProbeFailure.device }
    let library = try gpu.makeLibrary(URL: URL(fileURLWithPath: cli[2]))
    let argument = ["argument", "native-argument", "wrong-member", "wrong-kind"].contains(mode)
    let function = mode == "missing-function" ? "missingWexKernel" :
        (argument && mode != "wrong-kind" ? "storeWordsArgument" : "storeWords")
    let requirement = try ComputePSO(function: function,
        output: argument ? .argumentBuffer(bufferIndex: 0, memberID: mode == "wrong-member" ? 1 : 0) : .flat(bufferIndex: 0),
        dispatch: mode.hasPrefix("native-") ? .nativeICB : .conventional, groupWidth: 32, widthMustBeMultiple: true)
    try exercise(requirement, on: gpu, library: library)
} catch {
    let reason = error as NSError
    print("FAIL \(String(describing: error)) domain=\(reason.domain) code=\(reason.code)")
    exit(1)
}
