import Foundation
#if canImport(Metal)
import Metal
#endif

// A bounded, overflow-safe allocation budget; never infer available VRAM.
func boundedHeapSize(_ size: Int, _ alignment: Int, _ count: Int) -> Int? {
    let cap = 1048576
    guard size > 0, size <= cap, alignment > 0, alignment <= cap,
          alignment & (alignment - 1) == 0, (1...2).contains(count) else { return nil }
    let aligned = (size + alignment - 1) & ~(alignment - 1)
    guard aligned <= cap / count else { return nil }
    return aligned * count
}

func matchedICBPipelines<T>(_ build: (Bool) throws -> T, controlPassed: () -> Void) rethrows -> T {
    _ = try build(false)
    controlPassed()
    return try build(true)
}

enum ICBTestError: Error { case rejected }
func icbControlSelfTest() -> Bool {
    var calls: [Bool] = []
    var control = false
    do {
        let result = try matchedICBPipelines({ enabled -> Int in
            calls.append(enabled)
            return enabled ? 2 : 1
        }, controlPassed: { control = true })
        guard result == 2, calls == [false, true], control else { return false }
        calls = []; control = false
        do {
            _ = try matchedICBPipelines({ enabled -> Int in
                calls.append(enabled)
                throw ICBTestError.rejected
            }, controlPassed: { control = true })
            return false
        } catch ICBTestError.rejected {
            guard calls == [false], !control else { return false }
        }
        calls = []; control = false
        do {
            _ = try matchedICBPipelines({ enabled -> Int in
                calls.append(enabled)
                if enabled { throw ICBTestError.rejected }
                return 1
            }, controlPassed: { control = true })
            return false
        } catch ICBTestError.rejected {
            return calls == [false, true] && control
        }
    } catch { return false }
}

func selfTest() -> Bool {
    let tests: [(Int,Int,Int,Int?)] = [(256,256,2,512),(257,256,2,1024),(1,1,1,1),(0,256,2,nil),(256,0,2,nil),(256,3,2,nil),(256,256,0,nil),(256,256,3,nil),(Int.max,256,2,nil),(1048576,256,2,nil),(524288,256,2,1048576)]
    return tests.allSatisfy { boundedHeapSize($0.0,$0.1,$0.2) == $0.3 }
}

// Explicitly separate the source path from the precompiled URL path.
// This contract does not grant admission to GPU execution.
func dynamicInputMode(_ mode: String, path: String?) -> Bool? {
    switch (mode, path) {
    case ("dynamic-library", nil), ("dynamic-library-msl3", nil): return false
    case ("offline-dynamic-library", .some(let value)):
        return value.isEmpty ? nil : true
    default: return nil
    }
}

func dynamicInputSelfTest() -> Bool {
    return dynamicInputMode("dynamic-library", path:nil) == false
        && dynamicInputMode("dynamic-library-msl3", path:nil) == false
        && dynamicInputMode("offline-dynamic-library", path:"control.metallib") == true
        && dynamicInputMode("offline-dynamic-library", path:nil) == nil
        && dynamicInputMode("offline-dynamic-library", path:"") == nil
        && dynamicInputMode("dynamic-library", path:"control.metallib") == nil
        && dynamicInputMode("icb", path:nil) == nil
}

let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] {
    guard selfTest(), icbControlSelfTest(), dynamicInputSelfTest() else { exit(1) }
    print("PASS E7.1 heap budget, ICB matched controls and dynamic mode admission (21 host-only cases)")
    exit(0)
}

#if canImport(Metal)
let shader = """
#include <metal_stdlib>
using namespace metal;
kernel void e7_resource(device uint *out [[buffer(0)]],
                        uint i [[thread_position_in_grid]]) {
    if (i < 16u) out[i] = i * 19u + 7u;
}
"""
func emit(_ row: [String: Any], _ code: Int32) -> Never {
    do {
        let data = try JSONSerialization.data(withJSONObject:row,options:[.sortedKeys])
        print(String(decoding:data,as:UTF8.self))
        exit(code)
    } catch { exit(1) }
}

// Public API checks are opt-in and never submit command buffers. Separate
// control compilation, archive creation, serialization/reload and strict hit.
func archiveProbe(_ device: MTLDevice, row: inout [String:Any]) throws {
    row["stage"] = "control-library"
    let opts = MTLCompileOptions()
    opts.languageVersion = .version2_3
    let lib = try device.makeLibrary(source:shader,options:opts)
    row["library_compiled"] = true
    row["stage"] = "control-function"
    guard let function = lib.makeFunction(name:"e7_resource") else {
        throw NSError(domain:"E7Archive",code:1)
    }
    let pipeline = MTLComputePipelineDescriptor()
    pipeline.computeFunction = function
    row["stage"] = "control-pipeline"
    _ = try device.makeComputePipelineState(descriptor:pipeline,options:[],reflection:nil)
    row["control_pipeline_created"] = true
    row["pipeline_created"] = true
    row["stage"] = "archive-create"
    let archive = try device.makeBinaryArchive(descriptor:MTLBinaryArchiveDescriptor())
    row["archive_created"] = true
    row["stage"] = "archive-add"
    try archive.addComputePipelineFunctions(descriptor:pipeline)
    row["archive_functions_added"] = true
    let fm = FileManager.default
    let dir = fm.temporaryDirectory.appendingPathComponent("wex-e7-"+UUID().uuidString,isDirectory:true)
    try fm.createDirectory(at:dir,withIntermediateDirectories:false,attributes:[.posixPermissions:0o700])
    defer { try? fm.removeItem(at:dir) }
    let url = dir.appendingPathComponent("control.metallib")
    row["stage"] = "archive-serialize"
    try archive.serialize(to:url)
    let size = try url.resourceValues(forKeys:[.fileSizeKey]).fileSize ?? 0
    guard size > 0 && size <= 16*1024*1024 else { throw NSError(domain:"E7Archive",code:2) }
    row["archive_serialized_bytes"] = size
    row["stage"] = "archive-reload"
    let reload = MTLBinaryArchiveDescriptor()
    reload.url = url
    let reopened = try device.makeBinaryArchive(descriptor:reload)
    row["archive_reloaded"] = true
    row["stage"] = "archive-required-hit"
    pipeline.binaryArchives = [reopened]
    _ = try device.makeComputePipelineState(descriptor:pipeline,options:[.failOnBinaryArchiveMiss],reflection:nil)
    row["strict_archive_pipeline_created"] = true
    row["evidence"] = "archive-api-and-strict-pipeline-only"
}

func boundedLibraryURL(_ path: String) throws -> URL {
    let url = URL(fileURLWithPath:path)
    let values = try url.resourceValues(forKeys:[.isRegularFileKey,.isSymbolicLinkKey,.fileSizeKey])
    guard values.isRegularFile == true, values.isSymbolicLink != true,
          let size = values.fileSize, size > 0, size <= 1048576,
          url.pathExtension == "metallib" else {
        throw NSError(domain:"E7LibraryInput",code:1)
    }
    return url
}

func dynamicProbe(_ device: MTLDevice, mode: String, offlinePath: String?, row: inout [String:Any]) throws {
    row["supports_dynamic_libraries"] = device.supportsDynamicLibraries
    guard device.supportsDynamicLibraries else {
        row["evidence"] = "not-advertised-no-dynamic-call"
        return
    }
    guard let fromURL = dynamicInputMode(mode,path:offlinePath) else {
        throw NSError(domain:"E7LibraryInput",code:2)
    }
    let modern = mode != "dynamic-library"
    if modern {
        guard #available(macOS 13.0, *) else {
            row["evidence"] = "msl3-runtime-unavailable"
            return
        }
    }
    let options = MTLCompileOptions()
    if #available(macOS 13.0, *), modern { options.languageVersion = .version3_0 }
    else { options.languageVersion = .version2_3 }
    row["requested_msl"] = modern ? "3.0" : "2.3"
    row["dynamic_input"] = fromURL ? "offline-url" : "runtime-source"

    // Same arithmetic, argument and thread index as the linked consumer.
    // A failed control blocks the dynamic call, never counts as a link failure.
    row["stage"] = "dynamic-control-library"
    let control = try device.makeLibrary(source:shader,options:options)
    row["stage"] = "dynamic-control-function"
    guard let controlFunction = control.makeFunction(name:"e7_resource") else {
        throw NSError(domain:"E7Dynamic",code:1)
    }
    row["stage"] = "dynamic-control-pipeline"
    _ = try device.makeComputePipelineState(function:controlFunction)
    row["control_pipeline_created"] = true

    let dynamic: MTLDynamicLibrary
    if fromURL, let path = offlinePath {
        row["stage"] = "dynamic-url-input"
        let url = try boundedLibraryURL(path)
        row["stage"] = "dynamic-url-create"
        dynamic = try device.makeDynamicLibrary(url:url)
    } else {
        let opts = MTLCompileOptions()
        opts.languageVersion = options.languageVersion
        opts.libraryType = .dynamic
        // Legacy probe retains its original install name. The MSL3 source
        // and precompiled controls use the same install name.
        opts.installName = modern ? "libE7Utility.metallib" : "@rpath/e7_control.metallib"
        row["stage"] = "dynamic-source-library"
        let source = """
        #include <metal_stdlib>
        using namespace metal;
        __attribute__((visibility("default"))) uint e7_external(uint x) { return x*19u+7u; }
        """
        let lib = try device.makeLibrary(source:source,options:opts)
        row["stage"] = "dynamic-create"
        dynamic = try device.makeDynamicLibrary(library:lib)
    }
    row["dynamic_library_created"] = true
    let consumerOptions = MTLCompileOptions()
    consumerOptions.languageVersion = options.languageVersion
    consumerOptions.libraries = [dynamic]
    let consumer = """
    #include <metal_stdlib>
    using namespace metal;
    extern uint e7_external(uint x);
    kernel void e7_consumer(device uint *out [[buffer(0)]], uint i [[thread_position_in_grid]]) {
        if (i < 16u) out[i] = e7_external(i);
    }
    """
    row["stage"] = "dynamic-consumer-compile"
    let linked = try device.makeLibrary(source:consumer,options:consumerOptions)
    row["library_compiled"] = true
    row["stage"] = "dynamic-consumer-function"
    guard let function = linked.makeFunction(name:"e7_consumer") else {
        throw NSError(domain:"E7Dynamic",code:1)
    }
    row["stage"] = "dynamic-consumer-pipeline"
    let pipeline = MTLComputePipelineDescriptor()
    pipeline.computeFunction = function
    _ = try device.makeComputePipelineState(descriptor:pipeline,options:[],reflection:nil)
    row["consumer_pipeline_created"] = true
    row["pipeline_created"] = true
    row["evidence"] = "dynamic-link-pipeline-only"
}

// Allocation/encoding only. No command buffer is committed in this tool.
func inspect(_ device: MTLDevice, mode: String, offlinePath: String?) -> Never {
    var row: [String:Any] = ["schema":1,"mode":mode,"registry_id":String(device.registryID),
        "name":device.name,"os":ProcessInfo.processInfo.operatingSystemVersionString,
        "mac2":device.supportsFamily(.mac2),"unified_memory":device.hasUnifiedMemory,
        "gpu_submission":false,"full_metal3_qualified":false]
    if #available(macOS 13.0, *) { row["metal3"] = device.supportsFamily(.metal3) }
    guard device.supportsFamily(.mac2) else {
        row["evidence"] = "blocked-by-mac2-policy"; emit(row,3)
    }
    do {
        if mode == "archive" || dynamicInputMode(mode,path:offlinePath) != nil {
            if mode == "archive" { try archiveProbe(device,row:&row) }
            else { try dynamicProbe(device,mode:mode,offlinePath:offlinePath,row:&row) }
            let code: Int32 = ["not-advertised-no-dynamic-call","msl3-runtime-unavailable"].contains(row["evidence"] as? String ?? "") ? 3 : 0
            emit(row,code)
        }
        if mode == "architecture" {
            row["stage"] = "public-architecture-query"
            if #available(macOS 14.0, *) {
                row["architecture_name"] = device.architecture.name
                row["evidence"] = "public-name-only-not-archive-target-proof"
                emit(row,0)
            }
            row["evidence"] = "architecture-api-unavailable"
            emit(row,3)
        }
        if mode == "offline-library" {
            guard let path = offlinePath else { exit(2) }
            row["stage"] = "offline-input"
            let url = try boundedLibraryURL(path)
            row["stage"] = "offline-load"
            let library = try device.makeLibrary(URL:url)
            row["library_loaded"] = true
            row["library_compiled"] = true
            row["stage"] = "offline-function"
            guard let fn = library.makeFunction(name:"e7_resource") else {
                row["evidence"] = "function-unavailable"; emit(row,1)
            }
            row["stage"] = "offline-pipeline"
            _ = try device.makeComputePipelineState(function:fn)
            row["pipeline_created"] = true
            row["evidence"] = "offline-library-pipeline-only"; emit(row,0)
        }
        if mode == "heap" {
            row["stage"] = "heap-allocation"
            let options: MTLResourceOptions = [.storageModePrivate,.hazardTrackingModeTracked]
            let requirement = device.heapBufferSizeAndAlign(length:256,options:options)
            row["required_size"] = requirement.size
            row["required_alignment"] = requirement.align
            guard let budget = boundedHeapSize(requirement.size,requirement.align,2) else {
                row["evidence"] = "heap-budget-rejected"; emit(row,3)
            }
            let desc = MTLHeapDescriptor()
            desc.size = budget
            desc.storageMode = .private
            desc.hazardTrackingMode = .tracked
            row["requested_heap_size"] = budget
            guard let heap = device.makeHeap(descriptor:desc),
                  let first = heap.makeBuffer(length:256,options:options),
                  let second = heap.makeBuffer(length:256,options:options) else {
                row["evidence"] = "heap-allocation-unavailable"; emit(row,3)
            }
            row["allocated_buffers"] = 2
            row["heap_used_size"] = heap.usedSize
            guard heap.usedSize <= budget,
                  first.length == 256, second.length == 256,
                  let queue = device.makeCommandQueue(),
                  let command = queue.makeCommandBuffer(),
                  let encoder = command.makeComputeCommandEncoder() else {
                row["evidence"] = "heap-or-encoder-rejected"; emit(row,1)
            }
            encoder.useHeap(heap)
            encoder.endEncoding()
            row["heap_residency_encoded"] = true
            row["evidence"] = "heap-allocation-and-unsubmitted-residency-encoding"
            withExtendedLifetime((heap,first,second,command)) {}
            emit(row,0)
        }

        if mode == "render-icb" {
            let opts = MTLCompileOptions()
            opts.languageVersion = .version2_1
            row["stage"] = "render-icb-library"
            let source = """
            #include <metal_stdlib>
            using namespace metal;
            struct VOut { float4 position [[position]]; };
            vertex VOut e7_icb_vertex(uint i [[vertex_id]]) {
                VOut v;
                v.position = float4(float(i & 1u), float((i >> 1u) & 1u), 0.0f, 1.0f);
                return v;
            }
            fragment float4 e7_icb_fragment() { return float4(0.25f, 0.5f, 0.75f, 1.0f); }
            """
            let library = try device.makeLibrary(source:source,options:opts)
            row["library_compiled"] = true
            row["stage"] = "render-icb-function"
            guard let vertex = library.makeFunction(name:"e7_icb_vertex"),
                  let fragment = library.makeFunction(name:"e7_icb_fragment") else {
                throw NSError(domain:"E7RenderICB",code:1)
            }
            let descriptor = MTLRenderPipelineDescriptor()
            descriptor.vertexFunction = vertex
            descriptor.fragmentFunction = fragment
            descriptor.colorAttachments[0].pixelFormat = .rgba8Unorm
            let pipeline = try matchedICBPipelines({ enabled in
                row["stage"] = enabled ? "render-icb-pipeline" : "render-icb-control-pipeline"
                descriptor.supportIndirectCommandBuffers = enabled
                return try device.makeRenderPipelineState(descriptor:descriptor)
            }, controlPassed: { row["control_pipeline_created"] = true })
            row["pipeline_created"] = true
            row["icb_pipeline_support"] = pipeline.supportIndirectCommandBuffers
            guard pipeline.supportIndirectCommandBuffers else {
                row["evidence"] = "render-icb-state-not-confirmed"; emit(row,3)
            }
            row["evidence"] = "render-icb-pipeline-only"
            emit(row,0)
        }
        guard mode == "icb" else { exit(2) }
        let opts = MTLCompileOptions()
        opts.languageVersion = .version2_1
        row["stage"] = "icb-library"
        let library = try device.makeLibrary(source:shader,options:opts)
        row["library_compiled"] = true
        row["stage"] = "icb-function"
        guard let fn = library.makeFunction(name:"e7_resource") else {
            row["evidence"] = "function-unavailable"; emit(row,1)
        }
        let p = MTLComputePipelineDescriptor()
        p.computeFunction = fn
        let pipeline = try matchedICBPipelines({ enabled in
            row["stage"] = enabled ? "icb-pipeline" : "icb-control-pipeline"
            p.supportIndirectCommandBuffers = enabled
            return try device.makeComputePipelineState(descriptor:p,options:[],reflection:nil)
        }, controlPassed: { row["control_pipeline_created"] = true })
        row["icb_pipeline_created"] = true
        row["pipeline_created"] = true
        row["icb_pipeline_support"] = pipeline.supportIndirectCommandBuffers
        guard pipeline.supportIndirectCommandBuffers else {
            row["evidence"] = "compute-icb-state-not-confirmed"; emit(row,3)
        }
        row["stage"] = "icb-encoding"
        guard pipeline.maxTotalThreadsPerThreadgroup >= 16,
              device.maxThreadsPerThreadgroup.width >= 16 else {
            row["evidence"] = "dispatch-shape-unavailable"; emit(row,3)
        }
        let d = MTLIndirectCommandBufferDescriptor()
        d.commandTypes = .concurrentDispatch
        d.inheritPipelineState = false
        d.inheritBuffers = false
        d.maxKernelBufferBindCount = 1
        guard let icb = device.makeIndirectCommandBuffer(descriptor:d,maxCommandCount:1,options:[]),
              let output = device.makeBuffer(length:64,options:.storageModeShared) else {
            row["evidence"] = "icb-allocation-unavailable"; emit(row,3)
        }
        let command = icb.indirectComputeCommandAt(0)
        command.setComputePipelineState(pipeline)
        command.setKernelBuffer(output,offset:0,at:0)
        command.concurrentDispatchThreadgroups(MTLSize(width:1,height:1,depth:1),
                                             threadsPerThreadgroup:MTLSize(width:16,height:1,depth:1))
        row["icb_encoded"] = true
        row["evidence"] = "icb-cpu-encoding-only"
        withExtendedLifetime((icb,pipeline,output)) {}
        emit(row,0)
    } catch {
        let stage = row["stage"] as? String ?? "resource-api"
        row["stage"] = stage
        if ["control-library","dynamic-control-library","dynamic-source-library","dynamic-consumer-compile","icb-library","render-icb-library","offline-load"].contains(stage) { row["library_compiled"] = false }
        if ["control-pipeline","dynamic-control-pipeline","dynamic-consumer-pipeline","icb-control-pipeline","icb-pipeline","render-icb-control-pipeline","render-icb-pipeline","offline-pipeline"].contains(stage) { row["pipeline_created"] = false }
        row["evidence"] = "driver-or-compiler-rejected"
        row["error"] = String(describing:error); emit(row,1)
    }
}

if (args.count == 3 || args.count == 4), args[0] == "--registry-id",
   let id = UInt64(args[1]) {
    let mode = args[2]
    if (args.count == 3 && ["heap","icb","render-icb","archive","dynamic-library","dynamic-library-msl3","architecture"].contains(mode)) ||
       (args.count == 4 && ["offline-library","offline-dynamic-library"].contains(mode)) {
        let devices = MTLCopyAllDevices().filter { $0.registryID == id }
        guard devices.count == 1 else { exit(3) }
        inspect(devices[0],mode:mode,offlinePath:args.count == 4 ? args[3] : nil)
    }
}
#endif
fputs("Usage: e7_resource_probe --self-test | --registry-id DECIMAL heap|icb|render-icb|archive|dynamic-library|dynamic-library-msl3|architecture | --registry-id DECIMAL offline-library|offline-dynamic-library PATH\n",stderr)
exit(2)
