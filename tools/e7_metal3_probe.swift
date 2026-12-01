import Foundation
#if canImport(Metal)
import Metal
#endif

// Evidence levels are deliberately independent of API-family advertisement.
func evidence(_ advertised: Bool?, _ compiled: Bool?, _ executed: Bool?) -> String {
    if executed != nil && (advertised != true || compiled != true) { return "invalid-evidence" }
    if executed == false { return "workload-failed" }
    if executed == true { return "single-workload-verified" }
    if compiled == false { return "compiler-rejected" }
    if compiled == true { return "compiler-only" }
    if advertised == true { return "advertised-only" }
    if advertised == false { return "not-advertised" }
    return "unknown"
}

func selfTest() -> Bool {
    let cases: [(Bool?, Bool?, Bool?, String)] = [
        (nil,nil,nil,"unknown"), (false,nil,nil,"not-advertised"),
        (true,nil,nil,"advertised-only"), (false,true,nil,"compiler-only"),
        (true,true,nil,"compiler-only"), (true,false,nil,"compiler-rejected"),
        (true,true,false,"workload-failed"), (true,true,true,"single-workload-verified"),
        (false,true,true,"invalid-evidence"), (true,nil,true,"invalid-evidence"),
        (nil,true,false,"invalid-evidence"), (true,false,true,"invalid-evidence")
    ]
    return cases.allSatisfy { evidence($0.0,$0.1,$0.2) == $0.3 }
}

func emit(_ row: [String: Any]) {
    do {
        let data = try JSONSerialization.data(withJSONObject: row, options: [.sortedKeys])
        print(String(decoding: data, as: UTF8.self))
    } catch {
        fputs("JSON encoding failed\n", stderr)
        exit(1)
    }
}

let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] {
    guard selfTest() else { exit(1) }
    print("PASS E7.1 evidence classification (host-only)")
    exit(0)
}

#if canImport(Metal)
func metal3(_ device: MTLDevice) -> Bool? {
    if #available(macOS 13.0, *) { return device.supportsFamily(.metal3) }
    return nil
}

func inventory(_ device: MTLDevice) -> [String: Any] {
    let family = metal3(device)
    return [
        "schema": 1, "registry_id": String(device.registryID), "name": device.name,
        "os": ProcessInfo.processInfo.operatingSystemVersionString,
        "mac2": device.supportsFamily(.mac2), "metal3": family.map { $0 as Any } ?? NSNull(),
        "argument_buffers_tier": device.argumentBuffersSupport.rawValue,
        "unified_memory": device.hasUnifiedMemory, "max_buffer_length": device.maxBufferLength,
        "evidence": evidence(family,nil,nil), "full_metal3_qualified": false
    ]
}

func probe(_ device: MTLDevice, execute: Bool) -> Int32 {
    var row = inventory(device)
    let family = metal3(device)
    guard #available(macOS 13.0, *) else {
        row["reason"] = "macOS 13 SDK runtime required"; emit(row); return 3
    }
    if execute && family != true {
        row["reason"] = "execution blocked: Metal 3 family not advertised"
        emit(row); return 3
    }
    let options = MTLCompileOptions()
    options.languageVersion = .version3_0
    let source = """
    #include <metal_stdlib>
    using namespace metal;
    kernel void e7_transform(device uint *out [[buffer(0)]],
                             uint i [[thread_position_in_grid]]) {
        if (i < 64u) out[i] = (i * 17u) ^ 0x1234u;
    }
    """
    let pipeline: MTLComputePipelineState
    do {
        let library = try device.makeLibrary(source: source, options: options)
        guard let fn = library.makeFunction(name: "e7_transform") else {
            row["evidence"] = "compiler-rejected"; emit(row); return 1
        }
        pipeline = try device.makeComputePipelineState(function: fn)
    } catch {
        row["msl3_pipeline"] = false
        row["evidence"] = evidence(family,false,nil)
        row["error"] = String(describing: error)
        emit(row); return 1
    }
    row["msl3_pipeline"] = true
    row["evidence"] = evidence(family,true,nil)
    if !execute { emit(row); return 0 }
    guard pipeline.maxTotalThreadsPerThreadgroup >= 64,
          let out = device.makeBuffer(length: 64 * MemoryLayout<UInt32>.stride, options: .storageModeShared),
          let queue = device.makeCommandQueue(), let command = queue.makeCommandBuffer(),
          let encoder = command.makeComputeCommandEncoder() else {
        row["reason"] = "allocation or encoder unavailable"; emit(row); return 1
    }
    let words = out.contents().bindMemory(to: UInt32.self, capacity: 64)
    for i in 0..<64 { words[i] = UInt32.max }
    encoder.setComputePipelineState(pipeline)
    encoder.setBuffer(out, offset: 0, index: 0)
    encoder.dispatchThreadgroups(MTLSize(width: 1,height: 1,depth: 1),
                                 threadsPerThreadgroup: MTLSize(width: 64,height: 1,depth: 1))
    encoder.endEncoding()
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    command.commit()
    guard done.wait(timeout: .now() + 5) == .success else {
        row["evidence"] = "workload-timeout"; emit(row); return 1
    }
    let matched = command.status == .completed && (0..<64).allSatisfy {
        words[$0] == ((UInt32($0) * 17) ^ 0x1234)
    }
    row["workload_verified"] = matched
    row["evidence"] = evidence(family,true,matched)
    emit(row)
    return matched ? 0 : 1
}

if args == ["--inventory"] {
    let devices = MTLCopyAllDevices()
    if devices.isEmpty { emit(["schema": 1, "evidence": "no-device"]); exit(3) }
    for device in devices { emit(inventory(device)) }
    exit(0)
}
if args.count == 3, args[0] == "--registry-id", let id = UInt64(args[1]),
   ["--compile-msl3", "--execute-msl3"].contains(args[2]) {
    let matches = MTLCopyAllDevices().filter { $0.registryID == id }
    guard matches.count == 1 else { fputs("Device not uniquely identified\n",stderr); exit(3) }
    exit(probe(matches[0], execute: args[2] == "--execute-msl3"))
}
#endif
fputs("Usage: e7_metal3_probe --inventory | --registry-id DECIMAL --compile-msl3 | --registry-id DECIMAL --execute-msl3 | --self-test\n",stderr)
exit(2)
