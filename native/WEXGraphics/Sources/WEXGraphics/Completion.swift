// Completion.swift — submission tickets, real GPU completion, shared event.
import Foundation
import Metal

/// Handle to one submitted command buffer. `wait` blocks until the command buffer
/// has completed and raises its errors; `isCompleted` is updated by the GPU
/// completion handler. `sharedEventValue` is the value the command buffer signals
/// on the shared event at completion (useful to an external consumer waiting).
public final class CompletionHandle {
    public let ticket: SubmissionTicket
    public let sharedEvent: MTLSharedEvent
    public let sharedEventValue: UInt64
    let engine: GraphicsEngine
    private let result: DispatchRecord
    private let lock = NSCondition()
    private var done = false
    private var deferred: [Handle<BufferLeaseBox>] = []

    init(ticket: SubmissionTicket, engine: GraphicsEngine, event: MTLSharedEvent, result: DispatchRecord) {
        self.ticket = ticket
        self.engine = engine
        self.sharedEvent = event
        self.sharedEventValue = ticket.id
        self.result = result
    }

    func commit(_ buffer: MTLCommandBuffer) {
        lock.lock(); defer { lock.unlock() }
        result.status = "submitted"
        let start = DispatchTime.now().uptimeNanoseconds
        buffer.commit()
        result.submitSeconds = engine.seconds(since: start)
    }

    func finish(_ buffer: MTLCommandBuffer, since start: UInt64) {
        lock.lock(); defer { lock.unlock() }
        result.totalSeconds = engine.seconds(since: start)
        result.completionSeconds = max(0, result.totalSeconds - result.encodeSeconds - result.submitSeconds)
        result.gpuSeconds = max(0, buffer.gpuEndTime - buffer.gpuStartTime)
        result.status = buffer.status == .completed ? "completed" : "failed: \(String(describing: buffer.error))"
        if buffer.status == .completed { recycle(deferred) }
        deferred.removeAll()
        done = true
        lock.broadcast()
    }

    private func recycle(_ handles: [Handle<BufferLeaseBox>]) {
        for h in handles { try? engine.buffers.release(h) }
    }

    // Encoding threw before commit. No GPU command can reference this scratch.
    func cancelEncoding() { recycle(deferred) }

    public var isCompleted: Bool { status == "completed" }
    public var status: String { lock.lock(); defer { lock.unlock() }; return result.status }
    // Publish only terminal records. The encoder still owns pending statistics.
    public var record: DispatchRecord? { lock.lock(); defer { lock.unlock() }; return done ? result : nil }

    @discardableResult
    public func wait() throws -> DispatchRecord {
        lock.lock(); defer { lock.unlock() }
        while !done { lock.wait() }
        guard result.status == "completed" else { throw SubmissionError(ticket: ticket, result.status) }
        return result
    }

    public func release(_ handles: [Handle<BufferLeaseBox>]) {
        lock.lock(); defer { lock.unlock() }
        if !done { deferred.append(contentsOf: handles) }
        else if result.status == "completed" { recycle(handles) }
    }
    public func release(_ handle: Handle<BufferLeaseBox>) { release([handle]) }
}
