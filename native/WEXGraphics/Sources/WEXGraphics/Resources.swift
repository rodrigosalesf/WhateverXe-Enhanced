// One live generation per Metal allocation. Only retired slots may be reused.
// Pool budgets account for requested format bytes, excluding driver overhead.
import Foundation
import Metal

@inline(__always) func alignUp(_ value: Int, _ alignment: Int) -> Int { (value + alignment - 1) & ~(alignment - 1) }

public final class BufferPool {
    struct Entry {
        let buffer: MTLBuffer
        let cpuAccessible: Bool
        let capacity: Int
        var generation: UInt32
    }
    private struct Lease { let index: Int; let offset: Int; let length: Int }
    private var entries: [Int: Entry] = [:]
    private var freeSlabs: [Int] = []
    private var nextIndex = 0
    private var liveLeases: [UInt64: Lease] = [:]
    public let maxAlign: Int = 4096
    public let slabBytes: Int = 16 << 20
    public var freeBytesLimit: Int
    private let mutex = NSRecursiveLock()
    private var metrics = BufferPoolStats()
    public var stats: BufferPoolStats {
        mutex.lock(); defer { mutex.unlock() }
        var result = metrics
        result.entries = entries.count
        result.freeBytes = freeSlabs.reduce(0) { $0 + (entries[$1]?.capacity ?? 0) }
        return result
    }
    private unowned let device: MTLDevice
    public var retainAll = false

    init(device: MTLDevice, freeBytesLimit: Int = 128 << 20) {
        self.device = device; self.freeBytesLimit = freeBytesLimit
    }

    public func setFreeBytesLimit(_ limit: Int) {
        mutex.lock(); defer { mutex.unlock() }; freeBytesLimit = max(0, limit); evictDeadEntries() }

    /// Acquire a whole buffer at offset zero with aligned capacity.
    public func lease(_ request: BufferRequest, label: String = "") throws -> BufferSlice {
        mutex.lock(); defer { mutex.unlock() }
        guard request.size > 0, request.size <= device.maxBufferLength, request.alignment <= maxAlign else { throw WEXError(.validation, "buffer request size must be > 0 (got \(request.size))") }
        guard request.alignment > 0, request.alignment & (request.alignment - 1) == 0 else {
            throw WEXError(.validation, "buffer alignment must be a power of two (got \(request.alignment))")
        }
        guard request.alignment <= maxAlign else { throw WEXError(.validation, "buffer alignment \(request.alignment) exceeds pool limit \(maxAlign)") }
        let cap = alignUp(request.size, max(256, request.alignment))
        let shared = request.cpuAccessible
        // Best fit within the same storage mode. Never wrap a 20-bit ticket.
        let available = freeSlabs.filter {
            guard let entry = entries[$0] else { return false }
            return entry.cpuAccessible == shared && entry.capacity >= cap && entry.generation < 0xFFFFF
        }.min { entries[$0]!.capacity < entries[$1]!.capacity }
        let idx: Int
        let entry: Entry
        if let slot = available, var old = entries[slot] {
            freeSlabs.removeAll { $0 == slot }
            idx = slot
            old.generation += 1
            entry = old
            metrics.reused += 1
        } else {
            guard let buf = device.makeBuffer(length: cap, options: shared ? .storageModeShared : .storageModePrivate) else {
                throw WEXError(.resource, "Metal buffer allocation failed")
            }
            idx = nextIndex
            nextIndex += 1
            entry = Entry(buffer: buf, cpuAccessible: shared, capacity: cap, generation: 1)
            metrics.capacityBytes += cap
            metrics.peakBytes = max(metrics.peakBytes, metrics.capacityBytes)
            metrics.allocations += 1
        }
        entry.buffer.label = label
        entries[idx] = entry
        let handle = Handle<BufferLeaseBox>.make(index: idx, generation: entry.generation)
        liveLeases[handle.raw] = Lease(index: idx, offset: 0, length: request.size)
        metrics.inUseBytes += request.size
        return BufferSlice(handle: handle, buffer: entry.buffer, offset: 0, length: request.size, cpuAccessible: shared, label: label)
    }

    public func makeBuffer(size: Int, alignment: Int = 256, role: BufferRole = .storage, label: String = "") throws -> BufferSlice {
        try lease(BufferRequest(size: size, alignment: alignment, cpuAccessible: true, role: role), label: label)
    }

    /// Resolve a live ticket (no state change). Throws on stale/released tickets.
    public func resolve(_ handle: Handle<BufferLeaseBox>) throws -> BufferSlice {
        mutex.lock(); defer { mutex.unlock() }
        guard let lease = liveLeases[handle.raw], let e = entries[lease.index], e.generation == handle.generation else {
            throw WEXError(.validation, "buffer ticket \(handle) is not live")
        }
        return BufferSlice(handle: handle, buffer: e.buffer, offset: lease.offset, length: lease.length, cpuAccessible: e.cpuAccessible, label: "")
    }

    /// Return a lease to the pool. Caller must have confirmed completion of all GPU
    /// work reading it (or use deferred release through a CompletionHandle).
    public func release(_ handle: Handle<BufferLeaseBox>) throws {
        mutex.lock(); defer { mutex.unlock() }
        guard let lease = liveLeases.removeValue(forKey: handle.raw), let e = entries[lease.index], e.generation == handle.generation else {
            throw WEXError(.validation, "buffer ticket \(handle) is not live")
        }
        metrics.inUseBytes = max(0, metrics.inUseBytes - lease.length)
        metrics.freesToPool += 1
        freeSlabs.append(lease.index)
        if !retainAll { evictDeadEntries() }
    }
    public func release(_ slice: BufferSlice) throws { try release(slice.handle) }

    private func evict(to limit: Int) {
        var free = stats.freeBytes
        while free > limit, let idx = freeSlabs.first {
            freeSlabs.removeFirst()
            guard let entry = entries.removeValue(forKey: idx) else { continue }
            free -= entry.capacity
            metrics.capacityBytes -= entry.capacity
            metrics.evictions += 1
        }
    }

    public func evictDeadEntries() {
        mutex.lock(); defer { mutex.unlock() }
        if !retainAll { evict(to: freeBytesLimit) }
    }

    public func trim() {
        mutex.lock(); defer { mutex.unlock() }
        evict(to: 0)
    }
}

public final class TexturePool {
    struct Entry { let texture: MTLTexture; let key: TextureRequest; var generation: UInt32; var live: Bool; let cost: Int }
    public let maxTextureBytes: Int
    private var entries: [Int: Entry] = [:]
    private var freeList: [Int] = []
    private var generations: [Int: UInt32] = [:]
    private var bytesLive = 0
    private let mutex = NSRecursiveLock()
    private var metrics = TexturePoolStats()
    public var stats: TexturePoolStats { mutex.lock(); defer { mutex.unlock() }; return metrics }
    unowned let device: MTLDevice
    public var retainAll = false

    init(device: MTLDevice, maxTextureBytes: Int = 512 << 20) {
        self.device = device; self.maxTextureBytes = maxTextureBytes; self.metrics.budgetBytes = maxTextureBytes
    }

    /// Acquire a private texture. `resume` (optional) must match shape/format and
    /// only re-validates the existing lease; contents are undefined either way.
    public func lease(_ request: TextureRequest, resume: TextureLease? = nil, label: String? = nil) throws -> TextureLease {
        mutex.lock(); defer { mutex.unlock() }
        guard (1...16384).contains(request.width), (1...16384).contains(request.height) else { throw WEXError(.validation, "texture dimensions must be > 0") }
        guard request.usage.contains(.renderTarget) || request.usage.contains(.shaderRead) else {
            throw WEXError(.validation, "texture usage must include renderTarget or shaderRead")
        }
        var req = request; if let l = label { req.label = l }
        if let r = resume {
            guard r.width == req.width, r.height == req.height, r.pixelFormat == req.pixelFormat else {
                throw WEXError(.validation, "resume shape mismatch: existing \(r.width)x\(r.height), requested \(req.width)x\(req.height)")
            }
            guard req.usage.isSubset(of: r.usage) else { throw WEXError(.validation, "resume usage not supported by existing texture") }
            guard let e = entries[r.handle.index], e.generation == r.handle.generation, e.live else {
                throw WEXError(.validation, "cannot resume texture \(r.handle): lease is not live")
            }
            metrics.reused += 1
            return TextureLease(handle: r.handle, texture: e.texture, width: r.width, height: r.height, pixelFormat: r.pixelFormat, usage: r.usage, poolKey: req)
        }
        let nbytes = req.byteSize ?? device.heapTextureSizeAndAlign(descriptor: req.descriptor()).size
        guard nbytes > 0, nbytes <= maxTextureBytes - bytesLive else {
            throw WEXError(.resource, "texture pool exhausted")
        }
        for idx in freeList {
            guard var e = entries[idx], e.generation < 0xFFFFF, !e.live, e.key.width == req.width, e.key.height == req.height,
                  e.key.pixelFormat == req.pixelFormat, e.key.usage == req.usage else { continue }
            e.generation += 1
            generations[idx] = e.generation
            freeList.removeAll { $0 == idx }
            entries[idx] = Entry(texture: e.texture, key: e.key, generation: e.generation, live: true, cost: e.cost)
            metrics.reused += 1; bytesLive += e.cost; refresh()
            return TextureLease(handle: Handle.make(index: idx, generation: e.generation), texture: e.texture,
                                width: req.width, height: req.height, pixelFormat: req.pixelFormat, usage: req.usage, poolKey: req)
        }
        var retained = entries.values.reduce(0) { $0 + $1.cost }
        while retained > maxTextureBytes - nbytes, let victim = freeList.first {
            freeList.removeFirst()
            if let entry = entries.removeValue(forKey: victim) { retained -= entry.cost }
        }
        refresh()
        guard let tex = device.makeTexture(descriptor: req.descriptor()) else { throw WEXError(.resource, "texture allocation failed") }
        tex.label = req.label
        let idx = newIndex(); let gen = (generations[idx] ?? 0) &+ 1; generations[idx] = gen
        entries[idx] = Entry(texture: tex, key: req, generation: gen, live: true, cost: nbytes)
        metrics.allocations += 1; bytesLive += nbytes; refresh()
        return TextureLease(handle: Handle.make(index: idx, generation: gen), texture: tex, width: req.width, height: req.height,
                            pixelFormat: req.pixelFormat, usage: req.usage, poolKey: req)
    }
    private func newIndex() -> Int { var i = 0; while entries[i] != nil || (generations[i] ?? 0) >= 0xFFFFF { i += 1 }; return i }
    public func createTexture(_ request: TextureRequest) throws -> TextureLease { try lease(request) }
    public func resume(_ previous: TextureLease) throws { _ = try lease(previous.poolKey, resume: previous) }

    public func release(_ lease: TextureLease) throws {
        mutex.lock(); defer { mutex.unlock() }
        guard let e = entries[lease.handle.index], e.generation == lease.handle.generation, e.live else {
            throw WEXError(.validation, "texture ticket \(lease.handle) is not live")
        }
        entries[lease.handle.index] = Entry(texture: e.texture, key: e.key, generation: e.generation, live: false, cost: e.cost)
        freeList.append(lease.handle.index)
        metrics.freesToPool += 1
        bytesLive = max(0, bytesLive - e.cost)
        refresh()
    }
    private func refresh() {
        var live = 0, free = 0
        for e in entries.values { if e.live { live += 1 } else { free += 1 } }
        metrics.entries = live + free; metrics.inUse = live; metrics.free = free
        metrics.peakEntries = max(metrics.peakEntries, metrics.entries); metrics.bytesInUse = bytesLive
    }

    /// Read texture bytes to host memory through a private staging buffer.
    public func readback(_ lease: TextureLease) throws -> [UInt8] {
        mutex.lock(); defer { mutex.unlock() }
        guard let entry = entries[lease.handle.index], entry.live, entry.generation == lease.handle.generation, entry.texture === lease.texture, let bpr = lease.poolKey.bytesPerRow, let queue = device.makeCommandQueue() else {
            throw WEXError(.unsupported, "readback for pixel format \(lease.pixelFormat.rawValue) not implemented")
        }
        let total = bpr * lease.height
        guard let staging = queue.makeCommandBuffer(), let blit = staging.makeBlitCommandEncoder(),
              let buf = device.makeBuffer(length: total, options: .storageModeShared) else {
            throw WEXError(.resource, "could not create readback staging resources")
        }
        blit.copy(from: lease.texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(x: 0, y: 0, z: 0),
                  sourceSize: MTLSize(width: lease.width, height: lease.height, depth: 1), to: buf, destinationOffset: 0,
                  destinationBytesPerRow: bpr, destinationBytesPerImage: total)
        blit.endEncoding(); staging.label = "texture readback"
        staging.enqueue(); staging.commit(); staging.waitUntilCompleted()
        if let e = staging.error { throw WEXError(.completion, "texture readback failed: \(e)") }
        return Array(UnsafeRawBufferPointer(start: buf.contents(), count: total))
    }
}
