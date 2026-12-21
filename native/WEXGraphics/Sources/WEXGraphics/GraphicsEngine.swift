// GraphicsEngine.swift — device/queue owner: real completion tickets, shared event
// signalling, pipeline table and the synchronous-encode / asynchronous-completion
// submission path used by CommandEngine.swift.
import Foundation
import Metal

public final class GraphicsEngine: @unchecked Sendable {
    public let device: MTLDevice
    public let queue: MTLCommandQueue
    public let buffers: BufferPool
    public let textures: TexturePool
    let pipelines: PipelineCore
    public let defaultBackend: BackendSelection
    /// GPU shared event signalled by each completed command buffer at its ticket value.
    public let sharedEvent: MTLSharedEvent
    public var eventPort: MTLSharedEventHandle
    private let submissionLock = NSLock()
    private var nextTicketID: UInt64 = 0
    private var proxyByHandle: [Handle<PipelineLeaseBox>: PipelineProxy] = [:]
    private var nextProxyIndex = 0
    private let lock = NSLock()

    public init(device: MTLDevice, backend: BackendSelection = .automatic(.adaptive)) throws {
        guard let q = device.makeCommandQueue() else { throw WEXError(.configuration, "device.makeCommandQueue returned nil") }
        guard let ev = device.makeSharedEvent() else { throw WEXError(.configuration, "device.makeSharedEvent returned nil: shared events unavailable") }
        self.device = device; self.queue = q; self.sharedEvent = ev; self.defaultBackend = backend
        q.label = "WEXGraphics serial queue"; ev.label = "WEXGraphics completion event"; ev.signaledValue = 0
        self.eventPort = ev.makeSharedEventHandle()
        self.buffers = BufferPool(device: device)
        self.textures = TexturePool(device: device)
        self.pipelines = PipelineCore(capacity: 64)
        self.pipelines.engine = self
        let src = GPULayout.shaderSource
        if let dbg = ProcessInfo.processInfo.environment["WEX_DEMO_DEBUG_SOURCE"] { try? src.write(toFile: dbg, atomically: true, encoding: .utf8) }
        let lib: MTLLibrary
        do { lib = try device.makeLibrary(source: src, options: nil) } catch { throw WEXError(.pipeline, "builtin shader compilation failed: \(error)") }
        self.pipelines.install(library: lib)
    }

    /// Compile and install a replacement shader library (invalidates all PSOs).
    public func setShaderLibrary(source: String) throws {
        let lib: MTLLibrary
        do { lib = try device.makeLibrary(source: source, options: nil) } catch { throw WEXError(.pipeline, "shader library compilation failed: \(error)") }
        installLibrary(lib)
    }
    public func installLibrary(_ library: MTLLibrary) {
        submissionLock.lock(); defer { submissionLock.unlock() }
        lock.lock(); defer { lock.unlock() }
        pipelines.install(library: library)
        proxyByHandle.removeAll()
    }
    @discardableResult public func purgePipelines() -> Int { pipelines.purge() }

    /// Compile or reuse a PSO (bounded LRU). Handle is stable per proxy within engine.
    public func pipeline(_ spec: PipelineSpec) throws -> Handle<PipelineLeaseBox> {
        submissionLock.lock(); defer { submissionLock.unlock() }
        let proxy = try pipelines.resolve(spec, pixelFormat: spec.pixelFormat)
        return handle(for: proxy)
    }
    private func handle(for proxy: PipelineProxy) -> Handle<PipelineLeaseBox> {
        lock.lock(); defer { lock.unlock() }
        for (h, p) in proxyByHandle where p.key == proxy.key { proxyByHandle[h] = proxy; return h }
        nextProxyIndex += 1
        let h = Handle<PipelineLeaseBox>.make(index: nextProxyIndex, generation: UInt32(truncatingIfNeeded: pipelines.libraryGeneration))
        proxyByHandle[h] = proxy
        return h
    }
    public func resolvePipeline(_ handle: Handle<PipelineLeaseBox>) throws -> PipelineProxy {
        lock.lock(); defer { lock.unlock() }
        guard let p = proxyByHandle[handle] else { throw WEXError(.validation, "unknown pipeline ticket \(handle)") }
        return p
    }

    // MARK: - Submission

    /// Submit commands for one target. Encoding and commit happen synchronously on
    /// the caller's thread (order == commit order); completion is asynchronous and
    /// returned as a `CompletionHandle`. `selection` overrides the engine default
    /// for this submission (explicit backends never fall back silently: they throw
    /// on unsupported requests). Layer ordering: commands are stably sorted by
    /// `layer` before encoding. The primary pipeline encodes draws in caller order,
    /// with pipeline/depth/scissor/viewport state changed only when values differ.
    /// Returns a handle; call `wait()` to confirm completion (no implicit wait).
    @discardableResult
    public func submit(_ commands: [Command], target: TextureLease, selection: BackendSelection? = nil,
                       depth: TextureLease? = nil, clearColor: SIMD4<Double> = .init(0, 0, 0, 1),
                       clearDepth: Float = 1.0) throws -> CompletionHandle {
        guard target.texture.storageMode == .private else { throw WEXError(.validation, "target must be a pool texture") }
        submissionLock.lock(); defer { submissionLock.unlock() }
        let initial = buffers.stats
        let selected = selection ?? defaultBackend
        let ticketID = nextTicket()
        let ticket = SubmissionTicket(id: ticketID)
        let record = DispatchRecord()
        record.ticket = ticketID; record.requestedBackend = selected.name
        let plan = try buildPlan(commands: commands, target: target, depth: depth, selection: selected, record: record)
        record.pipelineHits = pipelines.stats.hits; record.pipelineMisses = pipelines.stats.misses
        let completion = CompletionHandle(ticket: ticket, engine: self, event: sharedEvent, result: record)
        if let scratch = plan.indirectLayout {
            completion.release([scratch.argsBuffer.handle, scratch.visibleBuffer.handle, scratch.statsBuffer.handle])
        }
        let t0 = DispatchTime.now().uptimeNanoseconds
        do {
            let buffer = try encode(plan: plan, record: record, clearColor: clearColor, clearDepth: clearDepth)
            record.encodeSeconds = seconds(since: t0)
            record.bufferAllocations = buffers.stats.allocations - initial.allocations
            record.bufferCapacityBytes = buffers.stats.capacityBytes
            buffer.label = "WEXG \(ticketID) \(plan.backend.rawValue)"
            buffer.encodeSignalEvent(sharedEvent, value: ticketID)
            buffer.addCompletedHandler { cb in
                completion.finish(cb, since: t0)
            }
            completion.commit(buffer)
            return completion
        } catch {
            completion.cancelEncoding()
            throw SubmissionError(ticket: ticket, "\(error)")
        }
    }

    func seconds(since ns: UInt64) -> Double { Double(DispatchTime.now().uptimeNanoseconds - ns) / 1e9 }
    private func nextTicket() -> UInt64 { nextTicketID += 1; return nextTicketID }
}
