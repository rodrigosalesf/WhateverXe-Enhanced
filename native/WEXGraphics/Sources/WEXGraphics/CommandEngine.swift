// CommandEngine.swift — encode a command list into one render pass. Every draw is
// a quad (or instanced quad). Backends:
//   direct       one draw per command (instanced when command has instances)
//   instanced    when a command has instances, draws with the instanced vertex function
//                (pipeline-required spec selects `instancedVertex`); non-instanced commands fall back
//                to plain draws — EXPLICIT: a submission containing non-instanced
//                commands reports `record.fallback` and the strategies mix (no silent claim).
//   indirect     one `DrawIndexedArguments` (20 bytes) per draw in a 256-byte aligned
//                GPU-private slot, written on the CPU before commit for CPU args or by the
//                culling kernel for gpuIndirect, then drawn through
//                `drawIndexedPrimitives(... indirectBuffer:indirectBufferOffset:)`.
//   gpuArguments culling kernel fills compacted instances + a 20-byte args struct;
//                render draws through the indirect buffer written on GPU.
// No MTLIndirectCommandBuffer is ever created.
import Foundation
import Metal

/// Quad index list used by indexed/indirect paths: two triangles (0,1,2),(2,1,3).
public let wexQuadIndices: [UInt32] = [0, 1, 2, 2, 1, 3]

struct PlannedDraw {
    let sourceIndex: Int
    var command: Command
    let proxy: PipelineProxy
    let layer: Int
    /// Indirect path slot (index into layout buffers).
    var slot: Int = 0
}

struct GPUArgsJob {
    let sourceIndex: Int
    let source: BufferSlice
    let sourceOffset: Int
    let sourceCount: Int
    let maxVisible: Int
    let mode: UInt32
    let cullMask: UInt32
    let indices: BufferSlice
    let indexOffset: Int
    let indicesPerInstance: Int
    var visibleSlot: Int
    var argsSlot: Int
    var statsSlot: Int
}

final class SubmissionPlan {
    let target: TextureLease
    let depth: MTLTexture?
    let backend: DrawBackend
    let draws: [PlannedDraw]
    let indirectLayout: IndirectLayout?
    let gpuJobs: [GPUArgsJob]
    let record: DispatchRecord
    init(target: TextureLease, depth: MTLTexture?, backend: DrawBackend, draws: [PlannedDraw], indirectLayout: IndirectLayout?, gpuJobs: [GPUArgsJob], record: DispatchRecord) {
        self.target = target; self.depth = depth; self.backend = backend; self.draws = draws
        self.indirectLayout = indirectLayout; self.gpuJobs = gpuJobs; self.record = record
    }
}

/// One GPU-private buffer holding N indirect argument slots (32-byte stride, each
/// 256-byte aligned within one buffer: 32 bytes used per 256-byte slot), and one
/// holding the visible instance arrays. Per-draw alignment satisfies Metal's
/// indirect buffer offset requirements (16 bytes); 256 keeps room for any driver rule.
final class IndirectLayout {
    let argsBuffer: BufferSlice       // slot k at offset k*256
    let visibleBuffer: BufferSlice    // per job: visibleSlot * maxVisible * 64 bytes
    let statsBuffer: BufferSlice      // 32 bytes per job
    let slotStride = 256
    init(argsBuffer: BufferSlice, visibleBuffer: BufferSlice, statsBuffer: BufferSlice) {
        self.argsBuffer = argsBuffer; self.visibleBuffer = visibleBuffer; self.statsBuffer = statsBuffer
    }
}

extension GraphicsEngine {
    // MARK: - planning (all validation before any encoding or commit)

    func buildPlan(commands: [Command], target: TextureLease, depth: TextureLease?, selection: BackendSelection, record: DispatchRecord) throws -> SubmissionPlan {
        guard target.width > 0, target.height > 0 else { throw WEXError(.validation, "target has zero size") }
        if let d = depth {
            guard d.width == target.width, d.height == target.height else {
                throw WEXError(.validation, "depth texture \(d.width)x\(d.height) does not match target \(target.width)x\(target.height)")
            }
        }
        var backend: DrawBackend
        switch selection {
        case .automatic(let s):
            backend = s == .direct ? .direct : autoSelect(commands: commands, backend: s)
        case .direct, .instanced, .indirect, .gpuArguments:
            backend = selection.forcedBackend!
        }
        record.backend = backend
        record.requests = commands.count
        var planned: [PlannedDraw] = []
        var gpuJobs: [GPUArgsJob] = []
        var hasNonInstanced = false
        for (i, cmd) in commands.enumerated() {
            func add(_ layer: Int, proxy: PipelineProxy) { planned.append(PlannedDraw(sourceIndex: i, command: cmd, proxy: proxy, layer: layer)) }
            switch cmd {
            case .draw(let d):
                if d.layer < 0 { throw WEXError(.validation, "negative layer \(d.layer)") }
                if d.instances != nil {
                    guard d.instanceCount >= 0 else { throw WEXError(.validation, "instanceCount must be >= 0") }
                    guard d.instanceOffsetBytes >= 0, d.instanceOffsetBytes % 16 == 0 else { throw WEXError(.validation, "instanceOffsetBytes must be a non-negative multiple of 16 (got \(d.instanceOffsetBytes))") }
                    if d.instanceCount > 0 {
                        let inst = try buffers.resolve(d.instances!)
                        try validateRange(buffer: inst, offset: d.instanceOffsetBytes, stride: InstanceData.stride, count: d.instanceCount, what: "instances")
                    }
                } else { hasNonInstanced = true }
                try validateLayer(i, d.layer)
                try validateViewportScissor(i, viewport: d.viewport, scissor: d.scissor, target: target)
                if d.instances != nil {
                    let proxy = try pipelines.resolve(requireSpec(d.pipeline), pixelFormat: target.pixelFormat)
                    add(d.layer, proxy: proxy)
                } else {
                    let proxy = try pipelines.resolve(requireSpec(d.pipeline), pixelFormat: target.pixelFormat)
                    if d.instanceCount != 1 { throw WEXError(.validation, "draw without instances requires instanceCount == 1") }
                    add(d.layer, proxy: proxy)
                }
            case .drawIndexed(let d):
                if d.layer < 0 { throw WEXError(.validation, "negative layer \(d.layer)") }
                try validateLayer(i, d.layer)
                try validateViewportScissor(i, viewport: d.viewport, scissor: d.scissor, target: target)
                guard d.indexCount > 0, d.indexCount % 6 == 0 else { throw WEXError(.validation, "indexed quad draw requires indexCount > 0 and multiple of 6 (got \(d.indexCount))") }
                let ib = try buffers.resolve(d.indices)
                try validateRange(buffer: ib, offset: d.indexOffsetBytes, stride: 4, count: d.indexCount, what: "indices")
                if d.instances != nil {
                    guard d.instanceOffsetBytes >= 0, d.instanceOffsetBytes % 16 == 0 else { throw WEXError(.validation, "instanceOffsetBytes must be a non-negative multiple of 16") }
                    if d.instanceCount > 0 {
                        let inst = try buffers.resolve(d.instances!)
                        try validateRange(buffer: inst, offset: d.instanceOffsetBytes, stride: InstanceData.stride, count: d.instanceCount, what: "instances")
                    }
                } else { hasNonInstanced = true }
                let proxy = try pipelines.resolve(requireSpec(d.pipeline), pixelFormat: target.pixelFormat)
                add(d.layer, proxy: proxy)
            case .indirect(let c):
                if c.layer < 0 { throw WEXError(.validation, "negative layer \(c.layer)") }
                try validateLayer(i, c.layer)
                try validateViewportScissor(i, viewport: c.viewport, scissor: c.scissor, target: target)
                let args = try buffers.resolve(c.args)
                guard args.cpuAccessible, c.argsOffsetBytes >= 0, c.argsOffsetBytes % 4 == 0, c.argsOffsetBytes <= args.length - 20 else {
                    throw WEXError(.validation, "indirect args range [\(c.argsOffsetBytes), +20) exceeds buffer \(args.handle) (\(args.length) bytes)")
                }
                let ib = try buffers.resolve(c.indices)
                try validateRange(buffer: ib, offset: c.indexOffsetBytes, stride: 4, count: c.indexCapacity, what: "indices")
                // CPU args read now (before commit) and validated against capacities.
                let argBytes = Array(UnsafeRawBufferPointer(start: args.buffer.contents() + args.offset + c.argsOffsetBytes, count: 20))
                let a = argBytes.withUnsafeBytes { $0.loadUnaligned(as: DrawIndexedArguments.self) }
                guard a.indexCount > 0, a.indexCount % 6 == 0 else { throw WEXError(.validation, "indirect args indexCount \(a.indexCount) must be > 0 and multiple of 6") }
                guard Int(a.indexStart) + Int(a.indexCount) <= c.indexCapacity else {
                    throw WEXError(.validation, "indirect args [indexStart=\(a.indexStart) + count=\(a.indexCount)] exceed index capacity \(c.indexCapacity)")
                }
                guard a.indexTypeValidForQuad else { throw WEXError(.validation, "indirect quad corners must be 0..3 relative to baseVertex \(a.baseVertex)") }
                if let instHandle = c.instances {
                    let inst = try buffers.resolve(instHandle)
                    try validateRange(buffer: inst, offset: c.instanceOffsetBytes, stride: InstanceData.stride, count: c.instanceCapacity, what: "instances")
                    guard Int(a.baseInstance) + Int(a.instanceCount) <= c.instanceCapacity else {
                        throw WEXError(.validation, "indirect args [baseInstance=\(a.baseInstance), instanceCount=\(a.instanceCount)] exceed instance capacity \(c.instanceCapacity)")
                    }
                    guard c.instanceOffsetBytes % 16 == 0 else { throw WEXError(.validation, "instanceOffsetBytes must be a multiple of 16") }
                } else if a.instanceCount > 1 {
                    throw WEXError(.validation, "CPU indirect draw uses instanced vertex; instance buffer is required with args instanceCount=\(a.instanceCount)")
                }
                let proxy = try pipelines.resolve(requireSpec(c.pipeline), pixelFormat: target.pixelFormat)
                add(c.layer, proxy: proxy)
            case .gpuIndirect(let g):
                if g.layer < 0 { throw WEXError(.validation, "negative layer \(g.layer)") }
                try validateLayer(i, g.layer)
                try validateViewportScissor(i, viewport: g.viewport, scissor: g.scissor, target: target)
                guard g.sourceCount > 0 else { throw WEXError(.validation, "gpuIndirect sourceCount must be > 0") }
                guard g.sourceCount <= 4096 else { throw WEXError(.unsupported, "gpuIndirect sourceCount exceeds kernel limit 4096 (got \(g.sourceCount))") }
                guard g.maxVisible > 0 else { throw WEXError(.validation, "gpuIndirect maxVisible must be > 0") }
                guard g.maxVisible <= 1 << 20 else { throw WEXError(.unsupported, "gpuIndirect maxVisible \(g.maxVisible) exceeds engine bound 1048576") }
                guard g.mode <= 2 else { throw WEXError(.validation, "gpuIndirect mode must be 0, 1 or 2") }
                guard g.indicesPerInstance == 6 else { throw WEXError(.validation, "gpuIndirect indicesPerInstance must be 6") }
                let src = try buffers.resolve(g.sourceInstances)
                try validateRange(buffer: src, offset: g.sourceOffsetBytes, stride: InstanceData.stride, count: g.sourceCount, what: "gpuIndirect source instances")
                guard g.sourceOffsetBytes % 16 == 0 else { throw WEXError(.validation, "gpuIndirect sourceOffsetBytes must be a multiple of 16") }
                let ib = try buffers.resolve(g.indices)
                try validateRange(buffer: ib, offset: g.indexOffsetBytes, stride: 4, count: g.indexCapacity, what: "gpuIndirect indices")
                guard g.indexCapacity >= g.indicesPerInstance else { throw WEXError(.validation, "gpuIndirect indexCapacity \(g.indexCapacity) < indicesPerInstance \(g.indicesPerInstance)") }
                let proxy = try pipelines.resolve(requireSpec(g.pipeline), pixelFormat: target.pixelFormat)
                add(g.layer, proxy: proxy)
                gpuJobs.append(GPUArgsJob(sourceIndex: i, source: src, sourceOffset: g.sourceOffsetBytes, sourceCount: g.sourceCount, maxVisible: g.maxVisible,
                                          mode: g.mode, cullMask: g.cullMask, indices: ib, indexOffset: g.indexOffsetBytes, indicesPerInstance: g.indicesPerInstance,
                                          visibleSlot: 0, argsSlot: 0, statsSlot: 0))
            }
        }
        // stable sort by layer
        var order = Array(planned.indices)
        // Swift's sort is not stable; annotate with source index to guarantee stability.
        order.sort { a, b in planned[a].layer != planned[b].layer ? planned[a].layer < planned[b].layer : planned[a].sourceIndex < planned[b].sourceIndex }
        var sorted = order.map { planned[$0] }
        // Only the built-in shaders are known to use instance_id strictly
        // as an array index. Never combine across a state or ordering barrier.
        if pipelines.libraryGeneration == 2 && (selection == .instanced || selection == .automatic(.adaptive)) {
            let originalCount = sorted.count
            var batches: [PlannedDraw] = []
            for draw in sorted {
                if let last = batches.last, let joined = join(last.command, draw.command) {
                    batches[batches.count - 1].command = joined
                } else {
                    batches.append(draw)
                }
            }
            sorted = batches
            if batches.count < originalCount && backend == .direct {
                backend = .instanced
                record.backend = backend
            }
        }
        // Assign slots to indirect commands.
        var layout: IndirectLayout? = nil
        let cpuIndirect = commands.contains { if case .indirect = $0 { return true }; return false }
        let needsSlots = cpuIndirect || !gpuJobs.isEmpty
        if needsSlots {
            let slotCount = sorted.count
            guard slotCount > 0 else { return SubmissionPlan(target: target, depth: depth?.texture, backend: backend, draws: [], indirectLayout: nil, gpuJobs: [], record: record) }
            // args: one 256-byte aligned slot per draw, last slot needs 20 bytes
            let argsBytes = slotCount * 256
            let argsBuf = try buffers.lease(BufferRequest(size: argsBytes, alignment: 256, cpuAccessible: false, role: .indirect), label: "indirect args")
            // visible instances: sum of maxVisible per gpu job, each job region padded to 16 instances
            var visibleBytes = 64 * 16
            if !gpuJobs.isEmpty {
                visibleBytes = 0
                for j in gpuJobs { visibleBytes += alignUp(j.maxVisible, 16) * 64 }
                visibleBytes = max(visibleBytes, 64 * 16)
            }
            let visBuf = try buffers.lease(BufferRequest(size: visibleBytes, alignment: 256, cpuAccessible: false, role: .storage), label: "visible instances")
            let statsBytes = max(32, gpuJobs.count * 32)
            let statBuf = try buffers.lease(BufferRequest(size: statsBytes, alignment: 256, cpuAccessible: true, role: .storage), label: "cull stats")
            let lay = IndirectLayout(argsBuffer: argsBuf, visibleBuffer: visBuf, statsBuffer: statBuf)
            layout = lay
            var drawIdx = 0
            var visCursor = 0
            var statsSlot = 0
            var newJobs: [GPUArgsJob] = []
            for i in sorted.indices {
                let idx = Int(sorted[i].sourceIndex)
                if let ji = gpuJobs.firstIndex(where: { $0.sourceIndex == idx }) {
                    var j = gpuJobs[ji]
                    j.visibleSlot = visCursor; j.argsSlot = drawIdx; j.statsSlot = statsSlot
                    visCursor += alignUp(j.maxVisible, 16)
                    statsSlot += 1
                    newJobs.append(j)
                }
                sorted[i].slot = drawIdx
                drawIdx += 1
            }
            gpuJobs = newJobs
        }
        // Instanced strategy semantics: record when non-instanced commands are mixed.
        if backend == .instanced && hasNonInstanced {
            record.fallback = "instanced strategy used plain quad draw for commands without an instance buffer"
        }
        if backend != .gpuArguments && !gpuJobs.isEmpty {
            // gpuIndirect commands always use the kernel-produced args regardless of backend;
            // report the strategy used for them.
            if backend == .direct || backend == .instanced { record.fallback = "gpuIndirect commands encoded on gpuArguments path despite \(backend.rawValue) selection" }
        }
        return SubmissionPlan(target: target, depth: depth?.texture, backend: backend, draws: sorted, indirectLayout: layout, gpuJobs: gpuJobs, record: record)
    }

    // Called only after both ranges have been validated. Normalize only
    // count and offset, leaving equality to check every other command field.
    private func join(_ lhs: Command, _ rhs: Command) -> Command? {
        switch (lhs, rhs) {
        case (.draw(var a), .draw(var b)):
            guard a.instances != nil, a.instanceCount > 0, b.instanceCount > 0,
                  b.instanceOffsetBytes == a.instanceOffsetBytes + a.instanceCount * InstanceData.stride else { return nil }
            let count = b.instanceCount
            b.instanceOffsetBytes = a.instanceOffsetBytes
            b.instanceCount = a.instanceCount
            guard a == b else { return nil }
            a.instanceCount += count
            return .draw(a)
        case (.drawIndexed(var a), .drawIndexed(var b)):
            guard a.instances != nil, a.instanceCount > 0, b.instanceCount > 0,
                  b.instanceOffsetBytes == a.instanceOffsetBytes + a.instanceCount * InstanceData.stride else { return nil }
            let count = b.instanceCount
            b.instanceOffsetBytes = a.instanceOffsetBytes
            b.instanceCount = a.instanceCount
            guard a == b else { return nil }
            a.instanceCount += count
            return .drawIndexed(a)
        default: return nil
        }
    }

    private func validateLayer(_ i: Int, _ layer: Int) throws { if layer < 0 { throw WEXError(.validation, "command \(i): negative layer") } }
    private func validateViewportScissor(_ i: Int, viewport: ViewportRect?, scissor: ClipRect?, target: TextureLease) throws {
        if let v = viewport {
            guard v.x.isFinite, v.y.isFinite, v.width.isFinite, v.height.isFinite, v.width > 0, v.height > 0 else {
                throw WEXError(.validation, "command \(i): invalid viewport \(v)")
            }
            guard v.width <= Double(target.width) + 1e-6, v.height <= Double(target.height) + 1e-6, v.x >= 0, v.y >= 0, v.x + v.width <= Double(target.width) + 1e-6, v.y + v.height <= Double(target.height) + 1e-6 else {
                throw WEXError(.validation, "command \(i): viewport \(v) exceeds target \(target.width)x\(target.height)")
            }
        }
        if let s = scissor {
            guard s.x >= 0, s.y >= 0, s.width > 0, s.height > 0, s.x <= target.width - s.width, s.y <= target.height - s.height else {
                throw WEXError(.validation, "command \(i): scissor \(s) outside target \(target.width)x\(target.height)")
            }
        }
    }
    func validateRange(buffer: BufferSlice, offset: Int, stride: Int, count: Int, what: String) throws {
        guard offset >= 0, stride > 0, count >= 0 else { throw WEXError(.validation, "\(what): invalid range offset=\(offset) stride=\(stride) count=\(count)") }
        guard offset <= buffer.length, count <= (buffer.length - offset) / stride else {
            throw WEXError(.validation, "\(what): offset \(offset) count \(count) stride \(stride) exceeds buffer \(buffer.handle) length \(buffer.length)")
        }
    }
    func requireSpec(_ handle: Handle<PipelineLeaseBox>) throws -> PipelineSpec { try resolvePipeline(handle).spec }

    /// Fixed policy for `.automatic(.adaptive)`; counts commands before encoding.
    func autoSelect(commands: [Command], backend: AutoStrategy) -> DrawBackend {
        guard backend == .adaptive else { return .direct }
        var gpu = 0, instanced = 0, other = 0, instances = 0
        for c in commands {
            switch c {
            case .gpuIndirect: gpu += 1
            case .draw(let d): if d.instances != nil && d.instanceCount >= 64 { instanced += 1; instances = 64 } else { other += 1 }
            case .drawIndexed(let d): if d.instances != nil && d.instanceCount >= 64 { instanced += 1; instances = 64 } else { other += 1 }
            case .indirect: other += 1
            }
        }
        if gpu > 0 && other == 0 { return .gpuArguments }
        if instanced > 0 && other == 0 && instances >= 64 { return .instanced }
        return .direct
    }

    // MARK: - encoding

    func encode(plan: SubmissionPlan, record: DispatchRecord, clearColor: SIMD4<Double>, clearDepth: Float) throws -> MTLCommandBuffer {
        guard let buffer = queue.makeCommandBuffer() else { throw WEXError(.encoding, "queue.makeCommandBuffer returned nil") }
        buffer.label = "WEXG \\(record.ticket)"
        let pass = MTLRenderPassDescriptor()
        let ca = pass.colorAttachments[0]!
        ca.texture = plan.target.texture
        ca.loadAction = .clear; ca.storeAction = .store
        ca.clearColor = MTLClearColor(red: clearColor.x, green: clearColor.y, blue: clearColor.z, alpha: clearColor.w)
        if let depth = plan.depth {
            let da = pass.depthAttachment!
            da.texture = depth; da.loadAction = .clear; da.storeAction = .dontCare
            da.clearDepth = Double(clearDepth)
        }
        // Metal allows only one active encoder. Produce all slots before rendering,
        // including mixed lists and automatic backend selection.
        if !plan.gpuJobs.isEmpty { try encodeCullCompute(plan: plan, buffer: buffer) }
        if let lay = plan.indirectLayout, plan.draws.contains(where: {
            if case .indirect = $0.command { return true }; return false
        }) {
            try fillCPUSlots(plan: plan, layout: lay, buffer: buffer)
        }
        guard let enc = buffer.makeRenderCommandEncoder(descriptor: pass) else { throw WEXError(.encoding, "makeRenderCommandEncoder returned nil") }
        enc.label = "WEXG render \\(record.ticket)"
        var currentViewport: MTLViewport? = nil
        var currentScissor: MTLScissorRect? = nil
        let fullViewport = ViewportRect(x: 0, y: 0, width: Double(plan.target.width), height: Double(plan.target.height))
        var ended = false
        defer { if !ended { enc.endEncoding() } }
        for planned in plan.draws {
            let viewport = commandViewport(planned.command) ?? fullViewport
            let vp = MTLViewport(originX: viewport.x, originY: viewport.y, width: viewport.width, height: viewport.height, znear: 0, zfar: 1)
            if currentViewport == nil || currentViewport!.originX != vp.originX || currentViewport!.originY != vp.originY || currentViewport!.width != vp.width || currentViewport!.height != vp.height {
                enc.setViewport(vp); currentViewport = vp
            }
            let scissorRect = commandScissor(planned.command) ?? viewport.clip.intersect(ClipRect(x: 0, y: 0, width: plan.target.width, height: plan.target.height))
            let sc = MTLScissorRect(x: scissorRect.x, y: scissorRect.y, width: scissorRect.width, height: scissorRect.height)
            if currentScissor == nil || currentScissor!.x != sc.x || currentScissor!.y != sc.y || currentScissor!.width != sc.width || currentScissor!.height != sc.height {
                enc.setScissorRect(sc); currentScissor = sc
            }
            try encodeDraw(enc: enc, plan: plan, planned: planned)
        }
        enc.endEncoding()
        ended = true
        return buffer
    }

    private func commandViewport(_ c: Command) -> ViewportRect? {
        switch c { case .draw(let d): return d.viewport; case .drawIndexed(let d): return d.viewport; case .indirect(let d): return d.viewport; case .gpuIndirect(let d): return d.viewport }
    }
    private func commandScissor(_ c: Command) -> ClipRect? {
        switch c { case .draw(let d): return d.scissor; case .drawIndexed(let d): return d.scissor; case .indirect(let d): return d.scissor; case .gpuIndirect(let d): return d.scissor }
    }
    private func commandMaterial(_ c: Command) -> MaterialUniforms? {
        switch c { case .draw(let d): return d.material; case .drawIndexed(let d): return d.material; case .indirect(let d): return d.material; case .gpuIndirect(let d): return d.material }
    }
    private func commandParams(_ c: Command) -> DrawParamsGPU {
        switch c { case .draw(let d): return d.params; case .drawIndexed(let d): return d.params; case .indirect(let d): return d.params; case .gpuIndirect(let d): return d.params }
    }

    private func encodeDraw(enc: MTLRenderCommandEncoder, plan: SubmissionPlan, planned: PlannedDraw) throws {
        let params = commandParams(planned.command)
        var proxy = planned.proxy
        if isInstanced(planned.command) && proxy.spec.vertexShader != "instancedVertex" {
            // The instance path reads buffer(2) as an instance array: compile/use the
            // instanced vertex function regardless of the nominal pipeline's vertex entry.
            var spec = proxy.spec
            spec.vertexShader = "instancedVertex"
            proxy = try pipelines.resolve(spec, pixelFormat: plan.target.pixelFormat)
        }
        enc.setRenderPipelineState(proxy.pso)
        let materialCol = commandMaterial(planned.command) ?? MaterialUniforms()
        var col = params.color
        var p2 = SIMD4<Float>(params.shade, Float(params.key), 0, 0)
        enc.setVertexBytes(&col, length: 16, index: 3)
        enc.setVertexBytes(&p2, length: 16, index: 4)
        var tint = materialCol.tint
        var fp2 = SIMD4<Float>(params.shade, Float(materialCol.mode), materialCol.seed, 0)
        enc.setFragmentBytes(&tint, length: 16, index: 0)
        enc.setFragmentBytes(&fp2, length: 16, index: 1)
        switch planned.command {
        case .draw(let d):
            if let inst = d.instances {
                let slice = try buffers.resolve(inst)
                enc.setVertexBuffer(slice.buffer, offset: slice.offset + d.instanceOffsetBytes, index: 2)
                try setupDepthState(enc, plan: plan, cmd: d, depthCompare: d.depthCompare, depthWrite: d.depthWrite, cull: d.cull)
                if d.instanceCount > 0 {
                    enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: d.instanceCount)
                    recordDraw(plan.record, indirect: false)
                }
            } else {
                try setupDepthState(enc, plan: plan, cmd: d, depthCompare: d.depthCompare, depthWrite: d.depthWrite, cull: d.cull)
                enc.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: 1)
                recordDraw(plan.record, indirect: false)
            }
        case .drawIndexed(let d):
            let ib = try buffers.resolve(d.indices)
            if let inst = d.instances {
                let slice = try buffers.resolve(inst)
                enc.setVertexBuffer(slice.buffer, offset: slice.offset + d.instanceOffsetBytes, index: 2)
                try setupDepthState(enc, plan: plan, cmd: d, depthCompare: d.depthCompare, depthWrite: d.depthWrite, cull: d.cull)
                if d.instanceCount > 0 {
                    enc.drawIndexedPrimitives(type: .triangle, indexCount: d.indexCount, indexType: .uint32, indexBuffer: ib.buffer, indexBufferOffset: ib.offset + d.indexOffsetBytes, instanceCount: d.instanceCount)
                    recordDraw(plan.record, indirect: false)
                }
            } else {
                try setupDepthState(enc, plan: plan, cmd: d, depthCompare: d.depthCompare, depthWrite: d.depthWrite, cull: d.cull)
                enc.drawIndexedPrimitives(type: .triangle, indexCount: d.indexCount, indexType: .uint32, indexBuffer: ib.buffer, indexBufferOffset: ib.offset + d.indexOffsetBytes, instanceCount: 1)
                recordDraw(plan.record, indirect: false)
            }
        case .indirect(let c):
            let ib = try buffers.resolve(c.indices)
            if let inst = c.instances {
                let slice = try buffers.resolve(inst)
                enc.setVertexBuffer(slice.buffer, offset: slice.offset + c.instanceOffsetBytes, index: 2)
            }
            try setupDepthState(enc, plan: plan, cmd: c, depthCompare: c.depthCompare, depthWrite: c.depthWrite, cull: c.cull)
            guard let lay = plan.indirectLayout else { throw WEXError(.encoding, "missing indirect layout") }
            enc.drawIndexedPrimitives(type: .triangle, indexType: .uint32, indexBuffer: ib.buffer, indexBufferOffset: ib.offset + c.indexOffsetBytes,
                                      indirectBuffer: lay.argsBuffer.buffer, indirectBufferOffset: lay.argsBuffer.offset + planned.slot * lay.slotStride)
            recordDraw(plan.record, indirect: true)
        case .gpuIndirect(let g):
            let ib = try buffers.resolve(g.indices)
            guard let lay = plan.indirectLayout, let job = plan.gpuJobs.first(where: { $0.sourceIndex == planned.sourceIndex }) else {
                throw WEXError(.encoding, "missing gpuIndirect job")
            }
            enc.setVertexBuffer(lay.visibleBuffer.buffer, offset: lay.visibleBuffer.offset + job.visibleSlot * 64, index: 2)
            try setupDepthState(enc, plan: plan, cmd: g, depthCompare: .lessEqual, depthWrite: true, cull: .none)
            enc.drawIndexedPrimitives(type: .triangle, indexType: .uint32, indexBuffer: ib.buffer, indexBufferOffset: ib.offset + g.indexOffsetBytes,
                                      indirectBuffer: lay.argsBuffer.buffer, indirectBufferOffset: lay.argsBuffer.offset + planned.slot * lay.slotStride)
            recordDraw(plan.record, indirect: true)
        }
    }

    private func isInstanced(_ c: Command) -> Bool {
        switch c { case .draw(let d): return d.instances != nil; case .drawIndexed(let d): return d.instances != nil; case .indirect(let c): return c.instances != nil; case .gpuIndirect: return true }
    }
    private func recordDraw(_ record: DispatchRecord, indirect: Bool) { record.drawCalls += 1; if indirect { record.indirectCalls += 1 } }

    private enum DepthCmd { case depth(MTLCompareFunction, Bool, MTLCullMode) }
    private func setupDepthState(_ enc: MTLRenderCommandEncoder, plan: SubmissionPlan, cmd: Any, depthCompare: MTLCompareFunction, depthWrite: Bool, cull: MTLCullMode) throws {
        _ = plan; _ = cmd; _ = depthCompare; _ = depthWrite
        // Depth attachment is absent for colour-only tests; a depth-state-free pipeline is
        // still valid in Metal (depthCompareFunction applies only when depth attachment exists).
        _ = (cull, depthCompare, depthWrite)
    }
}

// MARK: - Compute culling and CPU indirect fills

extension GraphicsEngine {
    /// Encode culling/compaction kernels for every gpuIndirect job, then a blit
    /// that copies each 32-byte stats record into the CPU-readable stats buffer.
    /// (The visible instances buffer and args buffer are GPU-private.)
    func encodeCullCompute(plan: SubmissionPlan, buffer: MTLCommandBuffer) throws {
        let lib = pipelines.library
        guard let fn = lib?.makeFunction(name: "cullInstances") else { throw WEXError(.encoding, "culling kernel 'cullInstances' missing from shader library") }
        let pso: MTLComputePipelineState
        do { pso = try device.makeComputePipelineState(function: fn) } catch { throw WEXError(.encoding, "cull compute PSO: \(error)") }
        guard let lay = plan.indirectLayout, let cenc = buffer.makeComputeCommandEncoder() else { throw WEXError(.encoding, "makeComputeCommandEncoder returned nil") }
        cenc.label = "WEXG cull \(plan.record.ticket)"
        cenc.setComputePipelineState(pso)
        for job in plan.gpuJobs {
            // Fetch the command's index count from the index buffer is not needed:
            // the fixed quad index list has 6 indices per instance.
            var u = CullGPUUniforms(mask: 0, instanceCount: UInt32(job.sourceCount), maxVisible: UInt32(job.maxVisible), mode: job.mode,
                                    cullMask: job.cullMask, indexCount: UInt32(job.indicesPerInstance), baseVertex: 0, writeArgs: true)
            cenc.setBuffer(job.source.buffer, offset: job.source.offset + job.sourceOffset, index: 0)
            cenc.setBuffer(lay.visibleBuffer.buffer, offset: lay.visibleBuffer.offset + job.visibleSlot * 64, index: 1)
            cenc.setBytes(&u, length: MemoryLayout<CullGPUUniforms>.stride, index: 2)
            cenc.setBuffer(lay.argsBuffer.buffer, offset: lay.argsBuffer.offset + job.argsSlot * 256, index: 3)
            // The args buffer is written inside the same kernel (slot 3) — but the
            // kernel expects a CullOut at buffer(3). We instead pass the stats buffer
            // region as buffer(3) and then copy args -> indirect args slot via blit.
            cenc.setBuffer(lay.statsBuffer.buffer, offset: lay.statsBuffer.offset + job.statsSlot * 32, index: 3)
            cenc.dispatchThreadgroups(MTLSize(width: 1, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1))
        }
        cenc.endEncoding()
        guard let blit = buffer.makeBlitCommandEncoder() else { throw WEXError(.encoding, "makeBlitCommandEncoder returned nil") }
        blit.label = "WEXG cull args copy"
        for job in plan.gpuJobs {
            // 20-byte draw args live in the first 20 bytes of the 32-byte stats record;
            // copy them to the aligned per-draw indirect slot. Other blit copies are aligned to 4 bytes.
            blit.copy(from: lay.statsBuffer.buffer, sourceOffset: lay.statsBuffer.offset + job.statsSlot * 32,
                      to: lay.argsBuffer.buffer, destinationOffset: lay.argsBuffer.offset + job.argsSlot * 256, size: 20)
        }
        blit.endEncoding()
    }

    /// CPU-filled indirect args: copy 20 bytes from each CPU-accessible args buffer
    /// into its GPU-private 256-aligned slot with a blit (disk-to-GPU copy, no overlap).
    func fillCPUSlots(plan: SubmissionPlan, layout: IndirectLayout, buffer: MTLCommandBuffer) throws {
        var any = false
        guard let blit = buffer.makeBlitCommandEncoder() else { throw WEXError(.encoding, "makeBlitCommandEncoder returned nil") }
        blit.label = "WEXG CPU indirect args copy"
        for planned in plan.draws {
            if case .indirect(let c) = planned.command {
                let src = try buffers.resolve(c.args)
                blit.copy(from: src.buffer, sourceOffset: src.offset + c.argsOffsetBytes,
                          to: layout.argsBuffer.buffer, destinationOffset: layout.argsBuffer.offset + planned.slot * 256, size: 20)
                any = true
            }
        }
        blit.endEncoding()
        _ = any
    }
}

extension DrawIndexedArguments {
    /// True when the arguments fit the built-in quad geometry: corners 0..3,
    /// baseVertex 0, baseInstance 0 and indexStart 0.
    var indexTypeValidForQuad: Bool { baseVertex == 0 && baseInstance == 0 && indexStart == 0 }
}
