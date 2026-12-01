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

func directAdmission(_ tier2: Bool?, _ runtime: Bool, _ family: Bool) -> String {
    guard let tier2 = tier2 else { return "unknown-tier" }
    guard tier2 else { return "unsupported-tier" }
    guard runtime else { return "runtime-unavailable" }
    // Tier 2 and OS availability permit an opt-in compile probe, not GPU execution.
    // Family advertisement is independent; neither outcome enables Metal 3.
    return "compile-only"
}


func matrixInputs() -> ([UInt32], [UInt32]) {
    ((0..<64).map { UInt32($0 % 11 + 1) }, (0..<64).map { UInt32(($0 * 3) % 13 + 1) })
}
func matrixProduct(_ a: [UInt32], _ b: [UInt32], side: Int) -> [UInt32]? {
    guard (1...8).contains(side), a.count == side * side, b.count == a.count else { return nil }
    var result = [UInt32](repeating: 0, count: a.count)
    for r in 0..<side {
        for c in 0..<side {
            var sum: UInt32 = 0
            for k in 0..<side {
                let (product, overflow) = a[r * side + k].multipliedReportingOverflow(by: b[k * side + c])
                let (next, sumOverflow) = sum.addingReportingOverflow(product)
                guard !overflow, !sumOverflow else { return nil }
                sum = next
            }
            result[r * side + c] = sum
        }
    }
    return result
}
func reductionWidth(_ mode: String, _ width: Int, _ maximum: Int) -> Int? {
    switch mode {
    case "threadgroup": return maximum >= 64 ? 64 : nil
    case "simd": return [8,16,32,64].contains(width) && maximum >= width ? width : nil
    default: return nil
    }
}
func computeSelfTest() -> Bool {
    let a: [UInt32] = [1,2,3,4]
    let b: [UInt32] = [5,6,7,8]
    guard matrixProduct(a,b,side:2) == [19,22,43,50],
          matrixProduct([1], [2], side:2) == nil,
          matrixProduct([], [], side:0) == nil,
          matrixProduct([], [], side:Int.max) == nil,
          matrixProduct([UInt32.max], [2], side:1) == nil else { return false }
    let inputs = (0..<64).map { UInt32($0 + 1) }
    let (x,y) = matrixInputs()
    guard let expected = matrixProduct(x,y,side:8), expected.count == 64,
          expected[0] == 259, expected[63] == 316 else { return false }
    return reductionWidth("threadgroup", 32, 64) == 64 &&
        reductionWidth("threadgroup", 32, 63) == nil &&
        reductionWidth("simd", 8, 64) == 8 &&
        reductionWidth("simd", 16, 64) == 16 &&
        reductionWidth("simd", 32, 64) == 32 &&
        reductionWidth("simd", 64, 64) == 64 &&
        reductionWidth("simd", 0, 64) == nil &&
        reductionWidth("simd", 128, 128) == nil &&
        reductionWidth("simd", 32, 16) == nil &&
        reductionWidth("unknown", 32, 64) == nil &&
        inputs.reduce(0,+) == 2080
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
    let admission: [(Bool?, Bool, Bool, String)] = [
        (nil,false,false,"unknown-tier"), (false,false,false,"unsupported-tier"),
        (true,false,false,"runtime-unavailable"), (true,true,false,"compile-only"),
        (true,true,true,"compile-only")
    ]
    return cases.allSatisfy { evidence($0.0,$0.1,$0.2) == $0.3 } &&
        admission.allSatisfy { directAdmission($0.0,$0.1,$0.2) == $0.3 }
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
    guard selfTest(), computeSelfTest() else { exit(1) }
    print("PASS E7.1 evidence classification and compute reference (host-only)")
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
        "function_pointers": device.supportsFunctionPointers,
        "dynamic_libraries": device.supportsDynamicLibraries,
        "raytracing": device.supportsRaytracing,
        "argument_buffers_tier2": device.argumentBuffersSupport == .tier2,
        "evidence": evidence(family,nil,nil), "full_metal3_qualified": false
    ]
}

func probe(_ device: MTLDevice, execute: Bool, modern: Bool = true) -> Int32 {
    var row = inventory(device)
    row["probe"] = modern ? "msl3" : "msl2-control"
    row["gpu_submission"] = false
    row["stage"] = "admission"
    let family = metal3(device)
    guard #available(macOS 13.0, *) else {
        row["reason"] = "macOS 13 SDK runtime required"; emit(row); return 3
    }
    if execute && family != true {
        row["reason"] = "execution blocked: Metal 3 family not advertised"
        emit(row); return 3
    }
    let options = MTLCompileOptions()
    options.languageVersion = modern ? .version3_0 : .version2_0
    row["requested_msl"] = modern ? "3.0" : "2.0"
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
        row["stage"] = "library"
        let library = try device.makeLibrary(source: source, options: options)
        row["library_compiled"] = true
        row["stage"] = "function"
        guard let fn = library.makeFunction(name: "e7_transform") else {
            row["evidence"] = "function-unavailable"
            row["error"] = "expected function missing"; emit(row); return 1
        }
        row["stage"] = "pipeline"
        pipeline = try device.makeComputePipelineState(function: fn)
    } catch {
        if row["stage"] as? String == "library" { row["library_compiled"] = false }
        if row["stage"] as? String == "pipeline" { row["pipeline_created"] = false }
        row["evidence"] = "compiler-or-pipeline-rejected"
        row["error"] = String(describing: error)
        emit(row); return 1
    }
    row["pipeline_created"] = true
    if modern { row["msl3_pipeline"] = true }
    row["evidence"] = "pipeline-only"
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
    row["gpu_submission"] = true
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

// Compare legacy argument encoding with MSL3 resource-structure compilation.
// No command queue, dispatch, resource-address serialization or GPU execution.
func bindingProbe(_ device: MTLDevice, direct: Bool) -> Int32 {
    var row = inventory(device)
    row["probe"] = direct ? "msl3-direct-binding" : "msl2-argument-encoder"
    row["gpu_submission"] = false
    row["evidence"] = "not-tested"
    if direct {
        let runtime: Bool
        if #available(macOS 13.0, *) { runtime = true } else { runtime = false }
        let decision = directAdmission(device.argumentBuffersSupport == .tier2,
                                       runtime, metal3(device) == true)
        guard decision == "compile-only" else {
            row["evidence"] = decision; emit(row); return 3
        }
    }
    let opts = MTLCompileOptions()
    if direct {
        if #available(macOS 13.0, *) { opts.languageVersion = .version3_0 }
        else { emit(row); return 3 }
    } else {
        opts.languageVersion = .version2_0
    }
    let field = direct ? "" : " [[id(0)]]"
    let source = """
    #include <metal_stdlib>
    using namespace metal;
    struct Args { device const uint *input\(field); };
    kernel void binding_probe(constant Args &args [[buffer(0)]],
                              device uint *output [[buffer(1)]],
                              uint i [[thread_position_in_grid]]) {
        if (i < 64u) output[i] = args.input[i] ^ 0x1234u;
    }
    """
    do {
        row["stage"] = "library"
        let lib = try device.makeLibrary(source: source, options: opts)
        row["library_compiled"] = true
        row["stage"] = "function"
        guard let function = lib.makeFunction(name: "binding_probe") else {
            row["evidence"] = "function-unavailable"; row["error"] = "expected function missing"; emit(row); return 1
        }
        row["stage"] = "pipeline"
        _ = try device.makeComputePipelineState(function: function)
        row["pipeline_created"] = true
        row["stage"] = "binding-encoding"
        if direct {
            // Query only: never disclose the address or infer that its mapping is valid.
            guard #available(macOS 13.0, *),
                  let buffer = device.makeBuffer(length: 256, options: .storageModeShared) else {
                row["evidence"] = "allocation-unavailable"; emit(row); return 1
            }
            row["nonzero_gpu_address"] = buffer.gpuAddress != 0
            row["evidence"] = "compile-and-address-query-only"
        } else {
            let encoder = function.makeArgumentEncoder(bufferIndex: 0)
            let length = encoder.encodedLength
            guard length > 0, length <= 1048576,
                  let argument = device.makeBuffer(length: length, options: .storageModeShared),
                  let input = device.makeBuffer(length: 256, options: .storageModeShared) else {
                row["evidence"] = "encoder-or-allocation-unavailable"; emit(row); return 1
            }
            encoder.setArgumentBuffer(argument, offset: 0)
            encoder.setBuffer(input, offset: 0, index: 0)
            row["argument_buffer_length"] = length
            row["evidence"] = "compile-and-cpu-encoding-only"
            withExtendedLifetime((argument,input)) {}
        }
        emit(row); return 0
    } catch {
        if row["stage"] as? String == "library" { row["library_compiled"] = false }
        if row["stage"] as? String == "pipeline" { row["pipeline_created"] = false }
        row["evidence"] = "compiler-or-pipeline-rejected"
        row["error"] = String(describing: error)
        emit(row); return 1
    }
}


// Independent small workloads, not benchmarks or Metal 3 certification.
// Each invocation creates one pipeline and at most one command buffer.
func computeProbe(_ device: MTLDevice, mode: String, execute: Bool) -> Int32 {
    var row = inventory(device)
    row["probe"] = mode
    row["gpu_submission"] = false
    row["evidence"] = "not-tested"
    guard ["matrix", "threadgroup", "simd", "atomic"].contains(mode) else { return 2 }
    if execute && (!device.supportsFamily(.mac2) || (mode == "simd" && metal3(device) != true)) {
        row["evidence"] = "execution-blocked-by-family-policy"; emit(row); return 3
    }
    let header = "#include <metal_stdlib>\nusing namespace metal;\n"
    let source: String
    switch mode {
    case "matrix":
        source = """
        kernel void work(device const uint *a [[buffer(0)]],
                         device const uint *b [[buffer(1)]],
                         device uint *out [[buffer(2)]],
                         uint i [[thread_position_in_grid]]) {
            if (i >= 64u) return;
            uint r = i / 8u, c = i % 8u, sum = 0u;
            for (uint k = 0u; k < 8u; ++k) sum += a[r*8u+k]*b[k*8u+c];
            out[i] = sum;
        }
        """
    case "threadgroup":
        source = """
        kernel void work(device const uint *a [[buffer(0)]],
                         device const uint *b [[buffer(1)]],
                         device uint *out [[buffer(2)]],
                         uint i [[thread_index_in_threadgroup]]) {
            threadgroup uint partial[64];
            partial[i] = a[i]*b[i];
            threadgroup_barrier(mem_flags::mem_threadgroup);
            for (uint stride = 32u; stride > 0u; stride >>= 1u) {
                if (i < stride) partial[i] += partial[i+stride];
                threadgroup_barrier(mem_flags::mem_threadgroup);
            }
            if (i == 0u) out[0] = partial[0];
        }
        """
    case "atomic":
        source = """
        kernel void work(device const uint *a [[buffer(0)]],
                         device const uint *b [[buffer(1)]],
                         device atomic_uint *out [[buffer(2)]],
                         uint i [[thread_index_in_threadgroup]]) {
            atomic_fetch_add_explicit(&out[0], a[i]*b[i], memory_order_relaxed);
        }
        """
    default:
        source = """
        kernel void work(device const uint *a [[buffer(0)]],
                         device const uint *b [[buffer(1)]],
                         device uint *out [[buffer(2)]],
                         uint lane [[thread_index_in_simdgroup]],
                         uint i [[thread_index_in_threadgroup]]) {
            uint value = simd_sum(a[i]*b[i]);
            if (lane == 0u) out[0] = value;
        }
        """
    }
    let opts = MTLCompileOptions()
    opts.languageVersion = mode == "simd" ? .version2_1 : .version2_0
    row["requested_msl"] = mode == "simd" ? "2.1" : "2.0"
    let pipeline: MTLComputePipelineState
    do {
        row["stage"] = "library"
        let library = try device.makeLibrary(source: header + source, options: opts)
        row["library_compiled"] = true
        row["stage"] = "function"
        guard let fn = library.makeFunction(name: "work") else {
            row["evidence"] = "function-unavailable"; row["error"] = "expected function missing"; emit(row); return 1
        }
        row["stage"] = "pipeline"
        pipeline = try device.makeComputePipelineState(function: fn)
    } catch {
        if row["stage"] as? String == "library" { row["library_compiled"] = false }
        if row["stage"] as? String == "pipeline" { row["pipeline_created"] = false }
        row["evidence"] = "compiler-or-pipeline-rejected"
        row["error"] = String(describing: error); emit(row); return 1
    }
    row["pipeline_created"] = true
    row["thread_execution_width"] = pipeline.threadExecutionWidth
    row["max_threads_per_threadgroup"] = pipeline.maxTotalThreadsPerThreadgroup
    row["static_threadgroup_memory"] = pipeline.staticThreadgroupMemoryLength
    let maximum = min(pipeline.maxTotalThreadsPerThreadgroup, device.maxThreadsPerThreadgroup.width)
    guard let width = reductionWidth((mode == "matrix" || mode == "atomic") ? "threadgroup" : mode,
                                     pipeline.threadExecutionWidth, maximum),
          pipeline.staticThreadgroupMemoryLength <= device.maxThreadgroupMemoryLength else {
        row["evidence"] = "dispatch-shape-unavailable"; emit(row); return 3
    }
    row["planned_threads"] = width
    row["evidence"] = "compute-compile-only"
    if !execute { emit(row); return 0 }
    let (a,b) = matrixInputs()
    let expected: [UInt32]
    if mode == "matrix" {
        guard let reference = matrixProduct(a,b,side:8) else { return 1 }
        expected = reference
    } else {
        expected = [(0..<width).reduce(UInt32(0)) { $0 + a[$1]*b[$1] }]
    }
    let bytes = 64 * MemoryLayout<UInt32>.stride
    guard let left = device.makeBuffer(length: bytes, options: .storageModeShared),
          let right = device.makeBuffer(length: bytes, options: .storageModeShared),
          let out = device.makeBuffer(length: bytes, options: .storageModeShared),
          let queue = device.makeCommandQueue(), let command = queue.makeCommandBuffer(),
          let encoder = command.makeComputeCommandEncoder() else {
        row["evidence"] = "allocation-or-encoder-unavailable"; emit(row); return 1
    }
    let l = left.contents().bindMemory(to: UInt32.self, capacity:64)
    let r = right.contents().bindMemory(to: UInt32.self, capacity:64)
    let o = out.contents().bindMemory(to: UInt32.self, capacity:64)
    for i in 0..<64 { l[i] = a[i]; r[i] = b[i]; o[i] = UInt32.max }
    if mode == "atomic" { o[0] = 0 }
    encoder.setComputePipelineState(pipeline)
    encoder.setBuffer(left, offset:0, index:0)
    encoder.setBuffer(right, offset:0, index:1)
    encoder.setBuffer(out, offset:0, index:2)
    encoder.dispatchThreadgroups(MTLSize(width:1,height:1,depth:1),
                                 threadsPerThreadgroup:MTLSize(width:width,height:1,depth:1))
    encoder.endEncoding()
    let done = DispatchSemaphore(value:0)
    command.addCompletedHandler { _ in done.signal() }
    row["gpu_submission"] = true
    command.commit()
    guard done.wait(timeout:.now()+5) == .success else {
        row["evidence"] = "compute-timeout-not-cancelled"; emit(row); return 1
    }
    let match = command.status == .completed &&
        expected.indices.allSatisfy { o[$0] == expected[$0] } &&
        (expected.count..<64).allSatisfy { o[$0] == UInt32.max }
    row["expected_words"] = expected.count
    row["workload_verified"] = match
    row["evidence"] = match ? "compute-output-verified" : "compute-output-failed"
    withExtendedLifetime((left,right,out)) {}
    emit(row); return match ? 0 : 1
}

// Matched public render API control; no textures, command queues, encoders or GPU submission.
func renderProbe(_ device: MTLDevice, modern: Bool) -> Int32 {
    var row = inventory(device)
    row["probe"] = modern ? "render-msl3" : "render-msl2"
    row["gpu_submission"] = false
    row["requested_msl"] = modern ? "3.0" : "2.0"
    row["stage"] = "admission"
    guard #available(macOS 13.0, *) else {
        row["evidence"] = "os-unavailable"
        emit(row); return 3
    }
    let options = MTLCompileOptions()
    options.languageVersion = modern ? .version3_0 : .version2_0
    let source = """
    #include <metal_stdlib>
    using namespace metal;
    struct VertexOut { float4 position [[position]]; };
    vertex VertexOut e7_vertex(uint id [[vertex_id]]) {
        VertexOut out;
        out.position = float4(float(id & 1u), float((id >> 1u) & 1u), 0.0f, 1.0f);
        return out;
    }
    fragment float4 e7_fragment() { return float4(0.25f, 0.5f, 0.75f, 1.0f); }
    """
    do {
        row["stage"] = "library"
        let library = try device.makeLibrary(source: source, options: options)
        row["library_compiled"] = true
        row["stage"] = "function"
        guard let vertex = library.makeFunction(name: "e7_vertex"),
              let fragment = library.makeFunction(name: "e7_fragment") else {
            row["evidence"] = "function-unavailable"
            row["error"] = "expected render function missing"
            emit(row); return 1
        }
        row["stage"] = "pipeline"
        let descriptor = MTLRenderPipelineDescriptor()
        descriptor.vertexFunction = vertex
        descriptor.fragmentFunction = fragment
        descriptor.colorAttachments[0].pixelFormat = .rgba8Unorm
        _ = try device.makeRenderPipelineState(descriptor: descriptor)
        row["pipeline_created"] = true
        row["evidence"] = "render-pipeline-only"
        emit(row); return 0
    } catch {
        if row["stage"] as? String == "library" { row["library_compiled"] = false }
        if row["stage"] as? String == "pipeline" { row["pipeline_created"] = false }
        let failure = error as NSError
        row["error_domain"] = failure.domain
        row["error_code"] = failure.code
        row["error"] = String(describing: error)
        row["evidence"] = "render-library-or-pipeline-rejected"
        emit(row); return 1
    }
}

if args.count == 3, args[0] == "--registry-id", let id = UInt64(args[1]),
   ["--compile-render-msl2", "--compile-render-msl3"].contains(args[2]) {
    let matches = MTLCopyAllDevices().filter { $0.registryID == id }
    guard matches.count == 1 else { fputs("Device not uniquely identified\\n",stderr); exit(3) }
    exit(renderProbe(matches[0], modern: args[2] == "--compile-render-msl3"))
}

if (args.count == 4 || args.count == 5), args[0] == "--registry-id",
   let id = UInt64(args[1]), ["matrix","threadgroup","simd","atomic"].contains(args[3]) {
    let execute = args[2] == "--execute-compute" && args.count == 5 &&
                  args[4] == "--scheduler-qualified"
    if execute || (args[2] == "--compile-compute" && args.count == 4) {
        let matches = MTLCopyAllDevices().filter { $0.registryID == id }
        guard matches.count == 1 else { fputs("Device not uniquely identified\n",stderr); exit(3) }
        exit(computeProbe(matches[0], mode:args[3], execute:execute))
    }
}

if args == ["--inventory"] {
    let devices = MTLCopyAllDevices()
    if devices.isEmpty { emit(["schema": 1, "evidence": "no-device"]); exit(3) }
    for device in devices { emit(inventory(device)) }
    exit(0)
}
if args.count == 4, args[0] == "--registry-id", let id = UInt64(args[1]),
   args[2] == "--execute-msl3", args[3] == "--scheduler-qualified" {
    let matches = MTLCopyAllDevices().filter { $0.registryID == id }
    guard matches.count == 1 else { fputs("Device not uniquely identified\n",stderr); exit(3) }
    exit(probe(matches[0], execute: true))
}
if args.count == 3, args[0] == "--registry-id", let id = UInt64(args[1]),
   ["--compile-msl2", "--compile-msl3", "--compile-argument-msl2", "--compile-binding-msl3"].contains(args[2]) {
    let matches = MTLCopyAllDevices().filter { $0.registryID == id }
    guard matches.count == 1 else { fputs("Device not uniquely identified\n",stderr); exit(3) }
    if args[2] == "--compile-argument-msl2" || args[2] == "--compile-binding-msl3" {
        exit(bindingProbe(matches[0], direct: args[2] == "--compile-binding-msl3"))
    }
    exit(probe(matches[0], execute: false, modern: args[2] == "--compile-msl3"))
}
#endif
fputs("Usage: e7_metal3_probe --inventory | --registry-id DECIMAL --compile-msl2 | --registry-id DECIMAL --compile-msl3 | --registry-id DECIMAL --compile-render-msl2 | --registry-id DECIMAL --compile-render-msl3 | --registry-id DECIMAL --execute-msl3 --scheduler-qualified | --registry-id DECIMAL --compile-argument-msl2 | --registry-id DECIMAL --compile-binding-msl3 | --registry-id DECIMAL --compile-compute matrix|threadgroup|simd|atomic | --registry-id DECIMAL --execute-compute matrix|threadgroup|simd|atomic --scheduler-qualified | --self-test\n",stderr)
exit(2)
