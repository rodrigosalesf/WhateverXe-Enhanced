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

func selfTest() -> Bool {
    let tests: [(Int,Int,Int,Int?)] = [(256,256,2,512),(257,256,2,1024),(1,1,1,1),(0,256,2,nil),(256,0,2,nil),(256,3,2,nil),(256,256,0,nil),(256,256,3,nil),(Int.max,256,2,nil),(1048576,256,2,nil),(524288,256,2,1048576)]
    return tests.allSatisfy { boundedHeapSize($0.0,$0.1,$0.2) == $0.3 }
}

let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] {
    guard selfTest() else { exit(1) }
    print("PASS E7.1 heap budget (11 host-only cases)")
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
        if mode == "offline-library" {
            guard let path = offlinePath else { exit(2) }
            let url = URL(fileURLWithPath:path)
            let values = try url.resourceValues(forKeys:[.isRegularFileKey,.fileSizeKey])
            guard values.isRegularFile == true, let size = values.fileSize,
                  size > 0, size <= 1048576, url.pathExtension == "metallib" else {
                row["evidence"] = "invalid-library"; emit(row,3)
            }
            let library = try device.makeLibrary(URL:url)
            row["library_loaded"] = true
            guard let fn = library.makeFunction(name:"e7_resource") else {
                row["evidence"] = "function-unavailable"; emit(row,1)
            }
            _ = try device.makeComputePipelineState(function:fn)
            row["pipeline_created"] = true
            row["evidence"] = "offline-library-pipeline-only"; emit(row,0)
        }
        if mode == "heap" {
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
        guard mode == "icb" else { exit(2) }
        let opts = MTLCompileOptions()
        opts.languageVersion = .version2_1
        let library = try device.makeLibrary(source:shader,options:opts)
        guard let fn = library.makeFunction(name:"e7_resource") else {
            row["evidence"] = "function-unavailable"; emit(row,1)
        }
        let p = MTLComputePipelineDescriptor()
        p.computeFunction = fn
        p.supportIndirectCommandBuffers = true
        let pipeline = try device.makeComputePipelineState(descriptor:p,options:[],reflection:nil)
        row["icb_pipeline_created"] = true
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
        row["evidence"] = "driver-or-compiler-rejected"
        row["error"] = String(describing:error); emit(row,1)
    }
}

if (args.count == 3 || args.count == 4), args[0] == "--registry-id",
   let id = UInt64(args[1]) {
    let mode = args[2]
    if (args.count == 3 && ["heap","icb"].contains(mode)) ||
       (args.count == 4 && mode == "offline-library") {
        let devices = MTLCopyAllDevices().filter { $0.registryID == id }
        guard devices.count == 1 else { exit(3) }
        inspect(devices[0],mode:mode,offlinePath:args.count == 4 ? args[3] : nil)
    }
}
#endif
fputs("Usage: e7_resource_probe --self-test | --registry-id DECIMAL heap|icb | --registry-id DECIMAL offline-library PATH\n",stderr)
exit(2)
