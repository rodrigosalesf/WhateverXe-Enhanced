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
    let semaphore: DispatchSemaphore
    init(ticket: SubmissionTicket, engine: GraphicsEngine, semaphore: DispatchSemaphore, event: MTLSharedEvent, value: UInt64) {
        self.ticket = ticket; self.engine = engine; self.semaphore = semaphore
        self.sharedEvent = event; self.sharedEventValue = value
    }
    public var isCompleted: Bool { engine.record(for: ticket)?.status == "completed" }
    public var status: String { engine.record(for: ticket)?.status ?? "unknown" }
    public var record: DispatchRecord? { engine.record(for: ticket) }
    /// Block until the GPU finishes (or fails) this ticket. Throws a SubmissionError
    /// on failure with the ticket and underlying Metal error description.
    @discardableResult
    public func wait() throws -> DispatchRecord {
        _ = semaphore.wait(timeout: .distantFuture)
        guard let r = engine.record(for: ticket) else { throw SubmissionError(ticket: ticket, "missing completion record") }
        if r.status != "completed" { throw SubmissionError(ticket: ticket, r.status) }
        return r
    }
    /// Return buffers to their pools only after this ticket has completed. If the
    /// command buffer fails, the resources remain leased (not recycled) to avoid
    /// aliasing work that may have failed incompletely.
    public func release(_ handles: [Handle<BufferLeaseBox>]) {
        engine.addDeferred(ticket, handles)
        if isCompleted { engine.flushDeferredIfCompleted(ticket) }
    }
    public func release(_ handle: Handle<BufferLeaseBox>) { release([handle]) }
}
