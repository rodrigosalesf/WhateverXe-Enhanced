// EngineProbe — deterministic GPU validation + micro-benchmarks for WEXGraphics.
// Usage: EngineProbe --smoke | --verify | --bench [--out-dir DIR] [--scene quad|hetero|mixed]
// No application is driven; everything renders offscreen to pooled RGBA8 textures.
import Foundation
import Metal
import WEXGraphics

func log(_ s: String) { FileHandle.standardError.write((s + "\n").data(using: .utf8)!) }
func fail(_ s: String) -> Never { log("ERROR: " + s); exit(1) }

let args = CommandLine.arguments
let mode: String = args.dropFirst().first(where: { $0.hasPrefix("--") && $0 != "--out-dir" && $0 != "--scene" && $0 != "--reps" }) ?? "--smoke"
func argValue(_ name: String) -> String? { if let i = args.firstIndex(of: name), i + 1 < args.count { return args[i + 1] }; return nil }
let outDir = argValue("--out-dir") ?? (FileManager.default.currentDirectoryPath + "/work/validation")

guard let device = MTLCreateSystemDefaultDevice() else { fail("no Metal device") }
log("Device: \(device.name) unified=\(device.hasUnifiedMemory)")
do {
    try run(device: device, mode: mode)
} catch {
    fail("uncaught: \(error)")
}

func check(_ cond: Bool, _ msg: String) { if !cond { fail("check failed: " + msg) } }

struct Harness {
    let device: MTLDevice
    let engine: GraphicsEngine
    let target: TextureLease
    let depth: TextureLease
    let width: Int
    let height: Int
    init(device: MTLDevice, engine: GraphicsEngine, width: Int, height: Int) throws {
        self.device = device; self.engine = engine; self.width = width; self.height = height
        self.target = try engine.textures.lease(TextureRequest(width: width, height: height, pixelFormat: .rgba8Unorm, usage: [.renderTarget, .shaderRead], label: "target"))
        self.depth = try engine.textures.lease(TextureRequest(width: width, height: height, pixelFormat: .depth32Float, usage: [.renderTarget], label: "depth"))
    }
    func readRGBA() throws -> [UInt8] { try engine.textures.readback(target) }
    func pixel(_ bytes: [UInt8], x: Int, y: Int) -> (UInt8, UInt8, UInt8, UInt8) {
        let o = (y * width + x) * 4
        return (bytes[o], bytes[o + 1], bytes[o + 2], bytes[o + 3])
    }
}

func quadScene(engine: GraphicsEngine, n: Int, height: Int = 1080, width: Int = 1920) throws -> (p: Handle<PipelineLeaseBox>, inst: BufferSlice, count: Int) {
    let spec = PipelineSpec(material: "instanced", vertex: "materialVertex", fragment: "materialFragment", pixelFormat: .rgba8Unorm, blend: .opaque)
    let p = try engine.pipeline(spec)
    let inst = try engine.buffers.lease(BufferRequest(size: n * 64, alignment: 256, cpuAccessible: true, role: .storage), label: "instances")
    let ptr = inst.contents(as: InstanceData.self)!
    let cols = n > 10000 ? 400 : 64
    let rows = (n + cols - 1) / cols
    let cellX: Float = 2.0 / Float(cols)
    let cellY: Float = 2.0 / Float(max(1, rows))
    for i in 0..<n {
        let cx = Float(i % cols) + 0.5
        let cy = Float(i / cols) + 0.5
        let px = -1.0 + cellX * cx
        let py = 1.0 - cellY * cy
        let sx = cellX * 0.45
        let sy = cellY * 0.45
        let cr: Float = Float((i % 4) + 4) / 8.0
        let cg: Float = Float(((i / 4) % 4) + 4) / 8.0
        let cb: Float = Float(((i / 16) % 4) + 4) / 8.0
        ptr[i] = InstanceData(position: SIMD2<Float>(px, py), size: SIMD2<Float>(sx, sy), rotation: 0, mask: 1, color: SIMD4<Float>(cr, cg, cb, 1), flags: 0, group: 0, depth: 0.5)
    }
    return (p, inst, n)
}

func run(device: MTLDevice, mode: String) throws {
    switch mode {
    case "--smoke": try smoke(device: device)
    case "--verify": try verify(device: device)
    case "--bench": try bench(device: device)
    default: fail("unknown mode \(mode)")
    }
}

// MARK: - Smoke: minimal real draw + readback

func smoke(device: MTLDevice) throws {
    let engine = try GraphicsEngine(device: device)
    log("Capabilities: \(engine.device.name) unified=\(engine.device.hasUnifiedMemory) maxBuffer=\(engine.device.maxBufferLength) sharedEvent=true icbUsed=false")
    let target = try engine.textures.lease(TextureRequest(width: 64, height: 64, pixelFormat: .rgba8Unorm, usage: [.renderTarget, .shaderRead], label: "smoke target"))
    let dark = await_pipeline(engine, material: "plain", vertex: "plainVertex", fragment: "materialFragment")
    // Clear to blue, then draw full quad red; the fragment multiplies colour by tint.
    let cmd = Command.draw(DrawCommand(pipeline: dark, params: DrawParamsGPU(color: .init(1, 0, 0, 1))))
    let h = try engine.submit([cmd], target: target, selection: .direct, clearColor: .init(0, 0, 1, 1))
    let r = try h.wait()
    let px = try engine.textures.readback(target)
    let c = (px[0], px[1], px[2], px[3])
    log("smoke: drawCalls=\(r.drawCalls) encode=\(fmt(r.encodeSeconds))ms status=\(r.status) center=\(c)")
    check(c.0 > 200 && c.1 < 40 && c.2 < 40, "full quad should be red, got \(c)")
    check(r.drawCalls == 1, "1 draw expected")
    print("SMOKE OK")
}

func fmt(_ s: Double) -> String { String(format: "%.3f", s * 1000) }

func await_pipeline(_ e: GraphicsEngine, material: String, vertex: String, fragment: String = "materialFragment", blend: BlendMode = .opaque) -> Handle<PipelineLeaseBox> {
    do { return try e.pipeline(PipelineSpec(material: material, vertex: vertex, fragment: fragment, pixelFormat: .rgba8Unorm, blend: blend)) } catch { fail("pipeline: \(error)") }
}

// MARK: - Verify

func verify(device: MTLDevice) throws {
    let engine = try GraphicsEngine(device: device)
    let target = try engine.textures.lease(TextureRequest(width: 128, height: 128, pixelFormat: .rgba8Unorm, usage: [.renderTarget, .shaderRead], label: "verify target"))
    let plain = await_pipeline(engine, material: "plain", vertex: "plainVertex")
    let instP = await_pipeline(engine, material: "inst", vertex: "instancedVertex")
    let indexList = try engine.buffers.lease(BufferRequest(size: 6 * 4, alignment: 16, cpuAccessible: true, role: .index), label: "quad indices")
    let idxPtr = indexList.contents(as: UInt32.self)!
    for k in 0..<6 { idxPtr[k] = wexQuadIndices[k] }
    // 1) plain full-target red, .5 shade -> red varies from 223 to 255
    let h1 = try engine.submit([.draw(DrawCommand(pipeline: plain, params: DrawParamsGPU(color: .init(1, 0, 0, 1), shade: 0.5)))], target: target, selection: .direct, clearColor: .init(0, 0, 1, 1))
    _ = try h1.wait()
    var px = try engine.textures.readback(target)
    log("plain center=\(px[(64 * 128 + 64) * 4..<(64 * 128 + 64) * 4 + 4].map { Int($0) }) corner=\(px[0..<4].map { Int($0) })")
    check(px[(64 * 128 + 64) * 4] == 239, "half-shade center")
    // 2) instanced 2 quads: left green, right blue; check both regions distinct from clear
    let insts = try engine.buffers.lease(BufferRequest(size: 128, alignment: 256, cpuAccessible: true), label: "2 instances")
    let ip = insts.contents(as: InstanceData.self)!
    ip[0] = InstanceData(position: .init(-0.5, 0), size: .init(0.25, 0.5), color: .init(0, 1, 0, 1), depth: 0.5)
    ip[1] = InstanceData(position: .init(0.5, 0), size: .init(0.25, 0.5), color: .init(0, 0, 1, 1), depth: 0.5)
    typealias ABI = MemoryLayout<InstanceData>
    check(ABI.stride == 64 && ABI.size == 64 && ABI.alignment == 16 &&
          ABI.offset(of: \.color) == 32 && ABI.offset(of: \.depth) == 56, "InstanceGPU ABI")
    // CPU oracle from NDC bounds, independent of shader corners, index order and PSO.
    func compare(_ bytes: [UInt8], _ label: String, clear: [UInt8], visible: Bool = true) {
        check(bytes.count == 128 * 128 * 4, "RGBA8 extent")
        for i in 0..<(128 * 128) {
            let x = i % 128, y = i / 128
            var expected = clear
            if visible && (32..<96).contains(y) {
                if (16..<48).contains(x) { expected = [0,255,0,255] }
                if (80..<112).contains(x) { expected = [0,0,255,255] }
            }
            if !bytes[(4*i)..<(4*i+4)].elementsEqual(expected) {
                fail("\(label) pixel (\(x),\(y)): \(bytes[(4*i)..<(4*i+4)]) expected \(expected)")
            }
        }
        log("\(label) RGBA8 exact: 16384/16384")
    }
    let h2 = try engine.submit([.draw(DrawCommand(pipeline: instP, params: DrawParamsGPU(color: .init(1, 1, 1, 1)), instances: insts.handle, instanceCount: 2))], target: target, selection: .instanced, clearColor: .init(1, 0, 0, 1))
    let r2 = try h2.wait()
    px = try engine.textures.readback(target)
    let left = Array(px[(64 * 128 + 32) * 4..<(64 * 128 + 32) * 4 + 4])
    let right = Array(px[(64 * 128 + 96) * 4..<(64 * 128 + 96) * 4 + 4])
    let corner = Array(px[0..<4])
    log("instanced left=\(left) right=\(right) corner=\(corner) draws=\(r2.drawCalls)")
    check(left[1] > 200 && left[0] < 40, "left instance green")
    check(right[2] > 200 && right[0] < 40, "right instance blue")
    check(corner[0] > 200 && corner[2] < 40, "clear colour red")
    compare(px, "instanced", clear: [255,0,0,255])
    let direct = [16,80].map { x in
        Command.draw(DrawCommand(pipeline: plain,
            material: MaterialUniforms(tint: x == 16 ? .init(0,1,0,1) : .init(0,0,1,1)),
            scissor: ClipRect(x: x, y: 32, width: 32, height: 64)))
    }
    try engine.submit(direct, target: target, selection: .direct, clearColor: .init(1,0,0,1)).wait()
    compare(try engine.textures.readback(target), "direct materials", clear: [255,0,0,255])
    // 3) Six shared indices per quad, repeated by instanceCount.

    let h3 = try engine.submit([.drawIndexed(IndexedDrawCommand(pipeline: instP, indices: indexList.handle, indexCount: 6, params: DrawParamsGPU(color: .init(1, 1, 1, 1)), instances: insts.handle, instanceCount: 2))], target: target, selection: .instanced, clearColor: .init(0, 0, 0, 1))
    let r3 = try h3.wait()
    px = try engine.textures.readback(target)
    let l3 = Array(px[(64 * 128 + 32) * 4..<(64 * 128 + 32) * 4 + 4]), r3p = Array(px[(64 * 128 + 96) * 4..<(64 * 128 + 96) * 4 + 4])
    log("indexed instanced left=\(l3) right=\(r3p) draws=\(r3.drawCalls)")
    check(l3[1] > 200 && r3p[2] > 200, "indexed instances drawn")
    compare(px, "indexed", clear: [0,0,0,255])
    for indexed in [false, true] {
        let split: [Command] = [0, InstanceData.stride].map { off in
            if indexed {
                return .drawIndexed(IndexedDrawCommand(pipeline: instP, indices: indexList.handle, indexCount: 6,
                    instances: insts.handle, instanceOffsetBytes: off))
            }
            return .draw(DrawCommand(pipeline: instP, instances: insts.handle, instanceOffsetBytes: off))
        }
        for selection in [BackendSelection.direct, .instanced, .automatic(.adaptive)] {
            let r = try engine.submit(split, target: target, selection: selection).wait()
            compare(try engine.textures.readback(target), "adjacent \(indexed) \(selection.name)", clear: [0,0,0,255])
            check(r.drawCalls == (selection == .direct ? 2 : 1), "coalesced draw count \(r.drawCalls)")
        }
        let reverse = try engine.submit(Array(split.reversed()), target: target, selection: .instanced).wait()
        check(reverse.drawCalls == 2, "noncontiguous offsets stay separate")
    }
    // 4) indirect CPU args: OpenGL/Metal row-major, 20 bytes, unaligned 4-byte args offset
    let args = try engine.buffers.lease(BufferRequest(size: 64, alignment: 16, cpuAccessible: true, role: .indirect), label: "cpu args")
    let a = DrawIndexedArguments(indexCount: 6, instanceCount: 2, indexStart: 0, baseVertex: 0, baseInstance: 0)
    let ptr = UnsafeMutableRawPointer(args.buffer.contents() + args.offset).advanced(by: 4)
    ptr.storeBytes(of: a, as: DrawIndexedArguments.self)
    let h4 = try engine.submit([.indirect(CPUDraw(pipeline: instP, indices: indexList.handle, indexCapacity: 6, args: args.handle, argsOffsetBytes: 4, params: DrawParamsGPU(color: .init(1, 1, 1, 1)), instances: insts.handle, instanceCapacity: 2))], target: target, selection: .indirect, clearColor: .init(0, 0, 0, 1))
    let r4 = try h4.wait()
    px = try engine.textures.readback(target)
    let l4 = Array(px[(64 * 128 + 32) * 4..<(64 * 128 + 32) * 4 + 4]), r4p = Array(px[(64 * 128 + 96) * 4..<(64 * 128 + 96) * 4 + 4])
    log("indirect CPU args left=\(l4) right=\(r4p) indirectCalls=\(r4.indirectCalls)")
    check(l4[1] > 200 && r4p[2] > 200 && r4.indirectCalls == 1, "indirect CPU draw works")
    compare(px, "CPU indirect", clear: [0,0,0,255])
    // 5) gpuArguments: 2 source instances both mask 1, cull with mask 3 -> 2 visible; maxVisible 2
    let h5 = try engine.submit([.gpuIndirect(GPUIndirect(pipeline: instP, sourceInstances: insts.handle, sourceCount: 2, maxVisible: 2, mode: 1, cullMask: 3, indices: indexList.handle, indexCapacity: 6, params: DrawParamsGPU(color: .init(1, 1, 1, 1))))], target: target, selection: .gpuArguments, clearColor: .init(0, 0, 0, 1))
    let r5 = try h5.wait()
    px = try engine.textures.readback(target)
    let l5 = Array(px[(64 * 128 + 32) * 4..<(64 * 128 + 32) * 4 + 4]), r5p = Array(px[(64 * 128 + 96) * 4..<(64 * 128 + 96) * 4 + 4])
    log("gpuArguments visible-2 left=\(l5) right=\(r5p) indirectCalls=\(r5.indirectCalls)")
    check(l5[1] > 200 && r5p[2] > 200 && r5.indirectCalls == 1, "gpu arguments draw works")
    compare(px, "GPU indirect", clear: [0,0,0,255])
    // 6) gpuArguments with mask that matches none -> no pixels drawn (zero guard)
    let h6 = try engine.submit([.gpuIndirect(GPUIndirect(pipeline: instP, sourceInstances: insts.handle, sourceCount: 2, maxVisible: 2, mode: 1, cullMask: 4, indices: indexList.handle, indexCapacity: 6, params: DrawParamsGPU(color: .init(1, 1, 1, 1))))], target: target, selection: .gpuArguments, clearColor: .init(0.25, 0.25, 0.25, 1))
    _ = try h6.wait()
    px = try engine.textures.readback(target)
    let l6 = Array(px[(64 * 128 + 32) * 4..<(64 * 128 + 32) * 4 + 4])
    log("gpuArguments zero-visible left=\(l6)")
    check(l6[0] > 50 && l6[0] < 80 && l6[1] > 50 && l6[1] < 80, "zero visible leaves clear colour")
    compare(px, "zero visible", clear: [64,64,64,255], visible: false)
    // Mix producer types, reverse layer order and select the second instance via
    // a non-zero byte offset. Repeat after clearing the in-memory PSO cache.
    ptr.storeBytes(of: DrawIndexedArguments(indexCount: 6, instanceCount: 1), as: DrawIndexedArguments.self)
    let mixed: [Command] = [
        .gpuIndirect(GPUIndirect(pipeline: instP, sourceInstances: insts.handle,
            sourceOffsetBytes: 64, sourceCount: 1, maxVisible: 1, indices: indexList.handle,
            indexCapacity: 6, layer: 1)),
        .indirect(CPUDraw(pipeline: instP, indices: indexList.handle, indexCapacity: 6,
            args: args.handle, argsOffsetBytes: 4, instances: insts.handle, instanceCapacity: 1))
    ]
    for label in ["mixed cached", "mixed cold"] {
        if label == "mixed cold" { check(engine.purgePipelines() > 0, "PSO eviction") }
        let record = try engine.submit(mixed, target: target, selection: .automatic(.adaptive)).wait()
        check(record.indirectCalls == 2, "mixed calls")
        compare(try engine.textures.readback(target), label, clear: [0,0,0,255])
    }
    // 7) validation: out-of-range index buffers throw before commit
    do { _ = try engine.submit([.drawIndexed(IndexedDrawCommand(pipeline: instP, indices: indexList.handle, indexCount: 12, params: .init()))], target: target, selection: .direct); fail("expected validation error") } catch { log("validation caught: \(error)") }
    print("VERIFY OK")
}

// MARK: - Bench

func bench(device: MTLDevice) throws { try BenchRunner(device: device, outDir: outDir).run() }

struct BenchRow: Codable {
    var width: Int, height: Int, requested: Int, instances: Int, backend: String, strategy: String, scene: String
    var repetition: Int = 0, warmup: Bool = false
    var encodeMs: Double = 0, submitMs: Double = 0, completionMs: Double = 0, totalMs: Double = 0
    var draws: Int = 0, indirectCalls: Int = 0, requests: Int = 0
    var bufferAllocations: Int = 0, bufferEvictions: Int = 0, bufferCapacityBytes: Int = 0
    var pipelineHits: Int = 0, pipelineMisses: Int = 0, pipelineEvictions: Int = 0
    var fallback: String? = nil, status: String = ""
}

func sel(_ b: DrawBackend) -> BackendSelection {
    switch b { case .direct: return .direct; case .instanced: return .instanced; case .indirect: return .indirect; case .gpuArguments: return .gpuArguments }
}

final class BenchRunner {
    let device: MTLDevice; let outDir: String
    init(device: MTLDevice, outDir: String) { self.device = device; self.outDir = outDir }
    func percentile(_ xs: [Double], _ p: Double) -> Double { guard !xs.isEmpty else { return 0 }; let s = xs.sorted(); let i = max(0, min(s.count - 1, Int(ceil(p * Double(s.count))) - 1)); return s[i] }
    func run() throws {
        try FileManager.default.createDirectory(atPath: outDir, withIntermediateDirectories: true)
        let engine = try GraphicsEngine(device: device)
        let W = 1920, H = 1080
        let target = try engine.textures.lease(TextureRequest(width: W, height: H, pixelFormat: .rgba8Unorm, usage: [.renderTarget, .shaderRead], label: "bench target"))
        let spec = PipelineSpec(material: "bench", vertex: "instancedVertex", fragment: "materialFragment", pixelFormat: .rgba8Unorm, blend: .opaque)
        let p = try engine.pipeline(spec)
        let indexList = try engine.buffers.lease(BufferRequest(size: 24, alignment: 16, cpuAccessible: true, role: .index), label: "quad indices")
        let idxPtr = indexList.contents(as: UInt32.self)!
        for k in 0..<6 { idxPtr[k] = wexQuadIndices[k] }
        var rows: [BenchRow] = []
        let counts = [100, 1000, 4096, 10000] + (args.contains("--large") ? [100000] : [])
        let backends: [DrawBackend] = [.direct, .instanced, .indirect, .gpuArguments]
        // warmup + timed alternation: repeat loop over backends varies order.
        let reps = Int(argValue("--reps") ?? "12") ?? 12
        for n in counts {
            let scene = try quadScene(engine: engine, n: n, height: H, width: W)
            let _ = scene.p
            let inst = scene.inst
            // CPU args: one args buffer holding n records at unaligned-per-record offsets (4-byte stepping, copied to aligned slots).
            let args = try engine.buffers.lease(BufferRequest(size: n * 24 + 16, alignment: 16, cpuAccessible: true, role: .indirect), label: "bench cpu args")
            var aptr = UnsafeMutableRawPointer(args.buffer.contents() + args.offset)
            for _ in 0..<n { let a = DrawIndexedArguments(indexCount: 6, instanceCount: 1, indexStart: 0, baseVertex: 0, baseInstance: 0); aptr.storeBytes(of: a, as: DrawIndexedArguments.self); aptr += 24 }
            var reference: [UInt8]?
            for w in 0..<2 {
                for b in backends {
                    let cmds = makeCommands(backend: b, n: n, inst: inst, p: p, idx: indexList, args: args)
                    let t0 = DispatchTime.now().uptimeNanoseconds
                    let h = try engine.submit(cmds, target: target, selection: sel(b))
                    let r = try h.wait()
                    let total = Double(DispatchTime.now().uptimeNanoseconds - t0) / 1e6
                    // Compare outside the timed interval. Direct draws use one
                    // explicitly addressed record per draw, not n copies of record 0.
                    let frame = try engine.textures.readback(target)
                    if reference == nil { reference = frame }
                    check(frame == reference, "warmup RGBA8 mismatch \(b) n=\(n)")
                    var row = BenchRow(width: W, height: H, requested: n, instances: n, backend: b.rawValue, strategy: "forced", scene: "uniform", repetition: w, warmup: true)
                    row.encodeMs = r.encodeSeconds * 1000; row.submitMs = r.submitSeconds * 1000; row.completionMs = r.completionSeconds * 1000
                    row.totalMs = total; row.draws = r.drawCalls; row.indirectCalls = r.indirectCalls; row.requests = r.requests
                    row.bufferAllocations = r.bufferAllocations; row.bufferEvictions = r.bufferEvictions; row.bufferCapacityBytes = r.bufferCapacityBytes
                    row.pipelineHits = r.pipelineHits; row.pipelineMisses = r.pipelineMisses; row.pipelineEvictions = r.pipelineEvictions
                    row.fallback = r.fallback; row.status = r.status
                    rows.append(row)
                }
            }
            for rI in 0..<reps {
                let order = (rI % 2 == 0) ? backends : backends.reversed()
                for b in order {
                    let cmds = makeCommands(backend: b, n: n, inst: inst, p: p, idx: indexList, args: args)
                    let t0 = DispatchTime.now().uptimeNanoseconds
                    let h = try engine.submit(cmds, target: target, selection: sel(b))
                    let rec = try h.wait()
                    let total = Double(DispatchTime.now().uptimeNanoseconds - t0) / 1e6
                    var row = BenchRow(width: W, height: H, requested: n, instances: n, backend: b.rawValue, strategy: "forced", scene: "uniform", repetition: rI, warmup: false)
                    row.encodeMs = rec.encodeSeconds * 1000; row.submitMs = rec.submitSeconds * 1000; row.completionMs = rec.completionSeconds * 1000
                    row.totalMs = total; row.draws = rec.drawCalls; row.indirectCalls = rec.indirectCalls; row.requests = rec.requests
                    row.bufferAllocations = rec.bufferAllocations; row.bufferEvictions = rec.bufferEvictions; row.bufferCapacityBytes = rec.bufferCapacityBytes
                    row.pipelineHits = rec.pipelineHits; row.pipelineMisses = rec.pipelineMisses; row.pipelineEvictions = rec.pipelineEvictions
                    row.fallback = rec.fallback; row.status = rec.status
                    rows.append(row)
                }
            }
            try engine.buffers.release(inst); try engine.buffers.release(args)
        }
        let enc = JSONEncoder(); enc.outputFormatting = [.prettyPrinted, .sortedKeys]
        let json = try enc.encode(rows)
        try json.write(to: URL(fileURLWithPath: outDir + "/engine-bench.json"))
        var csv = "width,height,requested,instances,backend,strategy,scene,repetition,warmup,encodeMs,submitMs,completionMs,totalMs,draws,indirectCalls,requests,bufferAllocations,bufferEvictions,bufferCapacityBytes,pipelineHits,pipelineMisses,pipelineEvictions,fallback,status\n"
        for r in rows { csv += "\(r.width),\(r.height),\(r.requested),\(r.instances),\(r.backend),\(r.strategy),\(r.scene),\(r.repetition),\(r.warmup),\(r.encodeMs),\(r.submitMs),\(r.completionMs),\(r.totalMs),\(r.draws),\(r.indirectCalls),\(r.requests),\(r.bufferAllocations),\(r.bufferEvictions),\(r.bufferCapacityBytes),\(r.pipelineHits),\(r.pipelineMisses),\(r.pipelineEvictions),\(r.fallback ?? ""),\(r.status)\n" }
        try csv.write(toFile: outDir + "/engine-bench.csv", atomically: true, encoding: .utf8)
        // summary
        var summary: [String: [String: Double]] = [:]
        for b in backends {
            let sel = rows.filter { !$0.warmup && $0.backend == b.rawValue && $0.requested == 4096 }.map { $0.totalMs }
            summary["4096.\(b.rawValue)"] = ["p50": percentile(sel, 0.5), "p95": percentile(sel, 0.95), "p99": percentile(sel, 0.99), "n": Double(sel.count)]
        }
        log("bench summary (total ms, 4096 instances): \(summary)")
        log("rows=\(rows.count) -> \(outDir)/engine-bench.{json,csv}")
        print("BENCH OK")
    }
    func makeCommands(backend b: DrawBackend, n: Int, inst: BufferSlice, p: Handle<PipelineLeaseBox>, idx: BufferSlice, args: BufferSlice) -> [Command] {
        switch b {
        case .direct:
            return (0..<n).map { i in
                .drawIndexed(IndexedDrawCommand(pipeline: p, indices: idx.handle, indexCount: 6,
                    instances: inst.handle, instanceCount: 1, instanceOffsetBytes: i * InstanceData.stride))
            }
        case .instanced:
            return [.drawIndexed(IndexedDrawCommand(pipeline: p, indices: idx.handle, indexCount: 6, instances: inst.handle, instanceCount: n))]
        case .indirect:
            return (0..<n).map { i in .indirect(CPUDraw(pipeline: p, indices: idx.handle, indexCapacity: 6, args: args.handle, argsOffsetBytes: i * 24, instances: inst.handle, instanceOffsetBytes: i * InstanceData.stride, instanceCapacity: 1)) }
        case .gpuArguments:
            return stride(from: 0, to: n, by: 4096).map { i in
                let count = min(4096, n - i)
                return .gpuIndirect(GPUIndirect(pipeline: p, sourceInstances: inst.handle,
                    sourceOffsetBytes: i * InstanceData.stride, sourceCount: count, maxVisible: count,
                    mode: 0, cullMask: 1, indices: idx.handle, indexCapacity: 6))
            }
        }
    }
}
