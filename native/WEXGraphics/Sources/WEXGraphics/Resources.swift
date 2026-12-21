// Resources.swift — real GPU pools. Buffer pool: 16 MiB shared slabs with bump
// allocation (no reuse of freed sub-ranges → no aliasing while in flight) and
// dedicated GPU-private entries. Tickets carry a generation; releasing a stale or
// already-released ticket throws. Texture pool: same shape/format/usage reuse;
// all pool textures are `.storageModePrivate`; contents are undefined on fresh and
// resumed leases.
import Foundation
import Metal

@inline(__always) func alignUp(_ value: Int, _ alignment: Int) -> Int { (value + alignment - 1) & ~(alignment - 1) }

public final class BufferPool {
    struct Entry {
        let buffer: MTLBuffer
        let cpuAccessible: Bool
        let capacity: Int
        var bumpUsed: Int
        var generation: UInt32
    }
    private struct Lease { let index: Int; let offset: Int; let length: Int }
    private var entries: [Int: Entry] = [:]
    private var freeSlabs: [Int] = []
    private var generationByIndex: [Int: UInt32] = [:]
    private var liveLeases: [UInt64: Lease] = [:]
    public let maxAlign: Int = 4096
    public let slabBytes: Int = 16 << 20
    public var freeBytesLimit: Int
    private let mutex = NSRecursiveLock()
    private var metrics = BufferPoolStats()
    public var stats: BufferPoolStats { mutex.lock(); defer { mutex.unlock() }; return metrics }
    private unowned let device: MTLDevice
    public var retainAll = false

    init(device: MTLDevice, freeBytesLimit: Int = 128 << 20) {
        self.device = device; self.freeBytesLimit = freeBytesLimit
        self.metrics.freeBytes = freeBytesLimit
    }

    public func setFreeBytesLimit(_ limit: Int) {
        mutex.lock(); defer { mutex.unlock() }; freeBytesLimit = max(0, limit); evictDeadEntries() }

    /// Acquire a buffer for `request.size` writable bytes. CPU-accessible leases are
    /// suballocated at `request.alignment` (<= 4096, power of two); GPU-private
    /// leases are dedicated allocations of the requested size.
    public func lease(_ request: BufferRequest, label: String = "") throws -> BufferSlice {
        mutex.lock(); defer { mutex.unlock() };
        guard request.size > 0, request.size <= device.maxBufferLength, request.alignment <= maxAlign else { throw WEXError(.validation, "buffer request size must be > 0 (got \(request.size))") }
        guard request.alignment > 0, request.alignment & (request.alignment - 1) == 0 else {
            throw WEXError(.validation, "buffer alignment must be a power of two (got \(request.alignment))")
        }
        guard request.alignment <= maxAlign else { throw WEXError(.validation, "buffer alignment \(request.alignment) exceeds pool limit \(maxAlign)") }
        if request.cpuAccessible {
            let align = request.alignment
            for idx in freeSlabs {
                guard var e = entries[idx], e.cpuAccessible, e.capacity >= request.size, e.generation < 0xFFFFF else { continue }
                freeSlabs.removeAll { $0 == idx }
                let off = 0
                e.bumpUsed = request.size
                e.generation += 1
                generationByIndex[idx] = e.generation
                entries[idx] = e
                let handle = Handle<BufferLeaseBox>.make(index: idx, generation: e.generation)
                liveLeases[handle.raw] = Lease(index: idx, offset: off, length: request.size)
                metrics.inUseBytes += request.size
                metrics.reused += 1
                return BufferSlice(handle: handle, buffer: e.buffer, offset: off, length: request.size, cpuAccessible: true, label: label)
            }
            let cap = max(slabBytes, alignUp(request.size, align))
            guard let buf = device.makeBuffer(length: cap, options: .storageModeShared) else {
                throw WEXError(.resource, "Metal buffer allocation failed (\(request.size) bytes)")
            }
            buf.label = "\(label) slab"
            let idx = newIndex()
            let gen = (generationByIndex[idx] ?? 0) &+ 1
            generationByIndex[idx] = gen
            entries[idx] = Entry(buffer: buf, cpuAccessible: true, capacity: cap, bumpUsed: request.size, generation: gen)
            let handle = Handle<BufferLeaseBox>.make(index: idx, generation: gen)
            liveLeases[handle.raw] = Lease(index: idx, offset: 0, length: request.size)
            metrics.capacityBytes += cap
            metrics.allocations += 1
            metrics.inUseBytes += request.size
            return BufferSlice(handle: handle, buffer: buf, offset: 0, length: request.size, cpuAccessible: true, label: label)
        }
        let cap = alignUp(request.size, max(256, request.alignment))
        guard let buf = device.makeBuffer(length: cap, options: .storageModePrivate) else {
            throw WEXError(.resource, "Metal private buffer allocation failed (\(request.size) bytes)")
        }
        buf.label = "\(label) (private)"
        let idx = newIndex()
        let gen = (generationByIndex[idx] ?? 0) &+ 1
        generationByIndex[idx] = gen
        entries[idx] = Entry(buffer: buf, cpuAccessible: false, capacity: cap, bumpUsed: cap, generation: gen)
        let handle = Handle<BufferLeaseBox>.make(index: idx, generation: gen)
        liveLeases[handle.raw] = Lease(index: idx, offset: 0, length: request.size)
        metrics.capacityBytes += cap
        metrics.allocations += 1
        metrics.inUseBytes += request.size
        return BufferSlice(handle: handle, buffer: buf, offset: 0, length: request.size, cpuAccessible: false, label: label)
    }

    public func makeBuffer(size: Int, alignment: Int = 256, role: BufferRole = .storage, label: String = "") throws -> BufferSlice {
        try lease(BufferRequest(size: size, alignment: alignment, cpuAccessible: true, role: role), label: label)
    }

    private func newIndex() -> Int {
        var i = 0
        while entries[i] != nil || (generationByIndex[i] ?? 0) != 0 { i += 1 }
        return i
    }

    /// Resolve a live ticket (no state change). Throws on stale/released tickets.
    public func resolve(_ handle: Handle<BufferLeaseBox>) throws -> BufferSlice {
        mutex.lock(); defer { mutex.unlock() };
        guard let lease = liveLeases[handle.raw], let e = entries[lease.index], e.generation == handle.generation else {
            throw WEXError(.validation, "buffer ticket \(handle) is not live")
        }
        return BufferSlice(handle: handle, buffer: e.buffer, offset: lease.offset, length: lease.length, cpuAccessible: e.cpuAccessible, label: "")
    }

    /// Return a lease to the pool. Caller must have confirmed completion of all GPU
    /// work reading it (or use deferred release through a CompletionHandle).
    public func release(_ handle: Handle<BufferLeaseBox>) throws {
        mutex.lock(); defer { mutex.unlock() };
        guard let lease = liveLeases.removeValue(forKey: handle.raw), let e = entries[lease.index], e.generation == handle.generation else {
            throw WEXError(.validation, "buffer ticket \(handle) is not live")
        }
        metrics.inUseBytes = max(0, metrics.inUseBytes - lease.length)
        metrics.freesToPool += 1
        if e.cpuAccessible {
            freeSlabs.append(lease.index)
            if !retainAll { evictDeadEntries() }
        } else {
            entries[lease.index] = nil
            metrics.capacityBytes = max(0, metrics.capacityBytes - e.capacity)
            metrics.evictions += 1
        }
    }
    public func release(_ slice: BufferSlice) throws {
        mutex.lock(); defer { mutex.unlock() }; try release(slice.handle) }

    /// Drop dead slabs/dedicated entries when the free budget is exceeded (oldest first).
    public func evictDeadEntries() {
        mutex.lock(); defer { mutex.unlock() };
        guard !retainAll else { return }
        while metrics.capacityBytes - metrics.inUseBytes > freeBytesLimit {
            let candidates = freeSlabs.sorted { (entries[$0]?.bumpUsed ?? 0) < (entries[$1]?.bumpUsed ?? 0) }
            var dropped: Int? = nil
            for i in candidates where entries[i] != nil {
                // only dead entries (no live leases reference this entry)
                do {
                    let e = entries[i]!
                    // shared slabs may still host live leases; check liveness by lease indexes
                    if liveLeases.values.contains(where: { $0.index == i }) { continue }
                    dropped = i; metrics.capacityBytes = max(0, metrics.capacityBytes - e.capacity); break
                }
            }
            guard let i = dropped else { break }
            entries[i] = nil; freeSlabs.removeAll { $0 == i }; metrics.evictions += 1
        }
    }
    public func trim() {
        mutex.lock(); defer { mutex.unlock() }; for i in freeSlabs { if let e = entries[i] { entries[i] = nil; metrics.capacityBytes = max(0, metrics.capacityBytes - e.capacity); metrics.evictions += 1 } }; freeSlabs.removeAll() }
}

public final class TexturePool {
    struct Entry { let texture: MTLTexture; let key: TextureRequest; var generation: UInt32; var live: Bool }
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
        mutex.lock(); defer { mutex.unlock() };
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
        for idx in freeList {
            guard var e = entries[idx], e.generation < 0xFFFFF, !e.live, e.key.width == req.width, e.key.height == req.height,
                  e.key.pixelFormat == req.pixelFormat, e.key.usage == req.usage else { continue }
            e.generation += 1
            generations[idx] = e.generation
            freeList.removeAll { $0 == idx }
            entries[idx] = Entry(texture: e.texture, key: e.key, generation: e.generation, live: true)
            metrics.reused += 1; bytesLive += req.byteSize ?? 0; refresh()
            return TextureLease(handle: Handle.make(index: idx, generation: e.generation), texture: e.texture,
                                width: req.width, height: req.height, pixelFormat: req.pixelFormat, usage: req.usage, poolKey: req)
        }
        let nbytes = req.byteSize ?? 0
        if nbytes > 0 && bytesLive + nbytes > maxTextureBytes { throw WEXError(.resource, "texture pool exhausted") }
        guard let tex = device.makeTexture(descriptor: req.descriptor()) else { throw WEXError(.resource, "texture allocation failed") }
        tex.label = req.label
        let idx = newIndex(); let gen = (generations[idx] ?? 0) &+ 1; generations[idx] = gen
        entries[idx] = Entry(texture: tex, key: req, generation: gen, live: true)
        metrics.allocations += 1; bytesLive += nbytes; refresh()
        return TextureLease(handle: Handle.make(index: idx, generation: gen), texture: tex, width: req.width, height: req.height,
                            pixelFormat: req.pixelFormat, usage: req.usage, poolKey: req)
    }
    private func newIndex() -> Int { var i = 0; while entries[i] != nil { i += 1 }; return i }
    public func createTexture(_ request: TextureRequest) throws -> TextureLease { try lease(request) }
    public func resume(_ previous: TextureLease) throws { try lease(previous.poolKey, resume: previous) }

    public func release(_ lease: TextureLease) throws {
        mutex.lock(); defer { mutex.unlock() };
        guard let e = entries[lease.handle.index], e.generation == lease.handle.generation, e.live else {
            throw WEXError(.validation, "texture ticket \(lease.handle) is not live")
        }
        entries[lease.handle.index] = Entry(texture: e.texture, key: e.key, generation: e.generation, live: false)
        freeList.append(lease.handle.index)
        metrics.freesToPool += 1
        bytesLive = max(0, bytesLive - (lease.poolKey.byteSize ?? 0))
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
        mutex.lock(); defer { mutex.unlock() };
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
