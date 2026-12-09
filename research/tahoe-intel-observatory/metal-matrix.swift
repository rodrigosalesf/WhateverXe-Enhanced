import Foundation
import Metal

let source = """
#include <metal_stdlib>
using namespace metal;
kernel void add_one(device uint *data [[buffer(0)]], uint i [[thread_position_in_grid]]) { data[i] += 1; }
"""
func probe(_ device: MTLDevice, _ language: MTLLanguageVersion) -> [String: Any] {
    var result: [String: Any] = ["compile": false, "pipeline": false, "execution": "not_run"]
    do {
        let options = MTLCompileOptions()
        options.languageVersion = language
        let library = try device.makeLibrary(source: source, options: options)
        result["compile"] = true
        guard let function = library.makeFunction(name: "add_one") else { return result }
        let pipeline = try device.makeComputePipelineState(function: function)
        result["pipeline"] = true
        guard let queue = device.makeCommandQueue(),
              let buffer = device.makeBuffer(length: 256, options: .storageModeShared),
              let cmd = queue.makeCommandBuffer(),
              let enc = cmd.makeComputeCommandEncoder() else { return result }
        let data = buffer.contents().assumingMemoryBound(to: UInt32.self)
        for i in 0..<64 { data[i] = UInt32(i) }
        enc.setComputePipelineState(pipeline)
        enc.setBuffer(buffer, offset: 0, index: 0)
        enc.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 64, height: 1, depth: 1))
        enc.endEncoding()
        let sem = DispatchSemaphore(value: 0)
        cmd.addCompletedHandler { _ in sem.signal() }
        cmd.commit()
        guard sem.wait(timeout: .now() + 10) == .success else { result["execution"] = "timeout"; return result }
        guard cmd.status == .completed else { result["execution"] = "failed"; result["error"] = cmd.error?.localizedDescription ?? "unknown"; return result }
        result["execution"] = (0..<64).allSatisfy { data[$0] == UInt32($0 + 1) } ? "pass" : "readback_mismatch"
    } catch { result["error"] = String(describing: error) }
    return result
}
let versions: [(String, MTLLanguageVersion)] = [("2.0", .version2_0), ("2.1", .version2_1), ("2.2", .version2_2), ("2.3", .version2_3), ("2.4", .version2_4), ("3.0", .version3_0), ("3.1", .version3_1), ("3.2", .version3_2), ("4.0", .version4_0)]
let report = MTLCopyAllDevices().map { d -> [String: Any] in
    ["name": d.name, "families": ["mac2": d.supportsFamily(.mac2), "common1": d.supportsFamily(.common1), "common2": d.supportsFamily(.common2), "common3": d.supportsFamily(.common3), "metal3": d.supportsFamily(.metal3), "metal4": d.supportsFamily(.metal4)], "msl_legacy_queue_compute": Dictionary(uniqueKeysWithValues: versions.map { ($0.0, probe(d, $0.1)) }), "metal4_native_queue": "not_tested"]
}
let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(json)
print()
