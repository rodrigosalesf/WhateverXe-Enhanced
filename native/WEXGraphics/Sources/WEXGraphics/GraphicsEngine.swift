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
    private let renderQueue: DispatchQueue
    private var nextTicketID: UInt64 = 0
    private var eventValue: UInt64 = 0
    private var proxyByHandle: [Handle<PipelineLeaseBox>: PipelineProxy] = [:]
    private var nextProxyIndex = 0
    private var timeline: [UInt64: DispatchRecord] = [:]
    private var semaphores: [UInt64: DispatchSemaphore] = [:]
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
        self.renderQueue = DispatchQueue(label: "wex.graphics.engine.serial", qos: .userInitiated)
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
        pipelines.install(library: lib)
    }
    public func installLibrary(_ library: MTLLibrary) { pipelines.install(library: library) }
    @discardableResult public func purgePipelines() -> Int { pipelines.purge() }

    /// Compile or reuse a PSO (bounded LRU). Handle is stable per proxy within engine.
    public func pipeline(_ spec: PipelineSpec) throws -> Handle<PipelineLeaseBox> {
        let proxy = try pipelines.resolve(spec, pixelFormat: spec.pixelFormat)
        return handle(for: proxy)
    }
    private func handle(for proxy: PipelineProxy) -> Handle<PipelineLeaseBox> {
        for (h, p) in proxyByHandle where p.key == proxy.key { proxyByHandle[h] = proxy; return h }
        nextProxyIndex += 1
        let h = Handle<PipelineLeaseBox>.make(index: nextProxyIndex, generation: UInt32(truncatingIfNeeded: pipelines.libraryGeneration))
        proxyByHandle[h] = proxy
        return h
    }
    public func resolvePipeline(_ handle: Handle<PipelineLeaseBox>) throws -> PipelineProxy {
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
        let selected = selection ?? defaultBackend
        let ticketID = nextTicket()
        let ticket = SubmissionTicket(id: ticketID)
        let record = DispatchRecord()
        record.ticket = ticketID; record.requestedBackend = selected.name
        let plan = try buildPlan(commands: commands, target: target, depth: depth, selection: selected, record: record)
        record.pipelineHits = pipelines.stats.hits; record.pipelineMisses = pipelines.stats.misses
        let semaphore = DispatchSemaphore(value: 0)
        eventValue += 1
        let value = eventValue
        lock.lock(); timeline[ticketID] = record; semaphores[ticketID] = semaphore; lock.unlock()
        let t0 = DispatchTime.now().uptimeNanoseconds
        var encodeStart = 0.0
        do {
            let buffer = try encode(plan: plan, record: record, clearColor: clearColor, clearDepth: clearDepth)
            encodeStart = seconds(since: t0)
            record.encodeSeconds = encodeStart
            buffer.label = "WEXG \(ticketID) \(plan.backend.rawValue)"
            let capturedTicket = ticketID
            let myTicket: UInt64 = ticketID
            buffer.addCompletedHandler { [weak self] cb in
                let ok = cb.status == .completed
                var msg = ""
                if let err = cb.error { msg = "\(err)" }
                if !ok && msg.isEmpty { msg = "command buffer status \(cb.status.rawValue)" }
                self?.finish(ticket: capturedTicket, ok: ok, message: msg, eventValue: 0, sharedRel: nil, signal: true)
            }
            let ts = DispatchTime.now().uptimeNanoseconds
            if let evBuf = buffer as? MTLCommandBuffer? {
                _ = evBuf
            }
            buffer.encodeSignalEvent(sharedEvent, value: value)
            buffer.commit()
            _ = myTicket
            record.submitSeconds = seconds(since: ts)
            record.status = "submitted"
            let now = DispatchTime.now().uptimeNanoseconds
            _ = now
            update(record)
            return CompletionHandle(ticket: ticket, engine: self, semaphore: semaphore, event: sharedEvent, value: value)
        } catch {
            finish(ticket: ticketID, ok: false, message: "\(error)", eventValue: value, sharedRel: nil, signal: false)
            throw SubmissionError(ticket: ticket, "\(error)")
        }
    }

    func seconds(since ns: UInt64) -> Double { Double(DispatchTime.now().uptimeNanoseconds - ns) / 1e9 }

    func nextTicket() -> UInt64 { lock.lock(); defer { lock.unlock() }; nextTicketID += 1; return nextTicketID }
    func record(for ticket: SubmissionTicket) -> DispatchRecord? { lock.lock(); defer { lock.unlock() }; return timeline[ticket.id] }
    func update(_ record: DispatchRecord) { lock.lock(); timeline[record.ticket] = record; lock.unlock() }

    func finish(ticket: UInt64, ok: Bool, message: String, eventValue: UInt64, sharedRel: AnyObject?, signal: Bool) {
        lock.lock()
        if var r = timeline[ticket] {
            r.status = ok ? "completed" : "failed: \(message)"
            timeline[ticket] = r
            let sem = semaphores.removeValue(forKey: ticket)
            let deferred = deferredReleases[ticket] ?? []
            if ok { deferredReleases.removeValue(forKey: ticket) }
            let t = DispatchTime.now().uptimeNanoseconds
            _ = t
            lock.unlock()
            if ok { for h in deferred { do { try buffers.release(h) } catch { } } }
            sem?.signal()
        } else { lock.unlock() }
        _ = sharedRel; _ = signal; _ = eventValue; _ = message
    }

    private var deferredReleases: [UInt64: [Handle<BufferLeaseBox>]] = [:]
    func addDeferred(_ ticket: SubmissionTicket, _ handles: [Handle<BufferLeaseBox>]) {
        lock.lock(); deferredReleases[ticket.id, default: []].append(contentsOf: handles); lock.unlock()
    }
    func flushDeferredIfCompleted(_ ticket: SubmissionTicket) {
        lock.lock()
        guard let r = timeline[ticket.id], r.status == "completed", let hs = deferredReleases.removeValue(forKey: ticket.id) else { lock.unlock(); return }
        lock.unlock()
        for h in hs { do { try buffers.release(h) } catch { } }
    }
}
