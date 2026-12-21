// Pipelines.swift — bounded real-PSO LRU with stable keys and explicit invalidation.
// No binary archives: Int32 constants go through MTLFunctionConstantValues.
import Foundation
import Metal

public struct PipelineCacheStats: Codable, Equatable, Sendable {
    public var capacity: Int = 0
    public var entries: Int = 0
    public var hits: Int = 0
    public var misses: Int = 0
    public var evictions: Int = 0
    public var invalidations: Int = 0
    public var compilations: Int = 0
    public var peakEntries: Int = 0
}

/// Real compiled render PSO and the spec/key it was built from.
public final class PipelineProxy {
    public let spec: PipelineSpec
    public let key: String
    public let pso: MTLRenderPipelineState
    init(spec: PipelineSpec, key: String, pso: MTLRenderPipelineState) { self.spec = spec; self.key = key; self.pso = pso }
    public var pipeline: MTLRenderPipelineState { pso }
}

final class PipelineCore {
    weak var engine: GraphicsEngine?
    var cache: [String: PipelineProxy] = [:]
    var order: [String] = []
    let capacity: Int
    private let mutex = NSLock()
    private var counters = PipelineCacheStats()
    private var installed: MTLLibrary?
    private var generation: UInt64 = 1
    var stats: PipelineCacheStats { mutex.withLock { counters } }
    var library: MTLLibrary? { mutex.withLock { installed } }
    var libraryGeneration: UInt64 { mutex.withLock { generation } }

    init(capacity: Int) {
        self.capacity = max(1, capacity)
        counters.capacity = max(1, capacity)
    }

    @discardableResult
    func install(library: MTLLibrary) -> Int {
        mutex.lock(); defer { mutex.unlock() }
        let n = cache.count
        cache.removeAll(); order.removeAll()
        counters.entries = 0; counters.invalidations += n
        installed = library; generation &+= 1
        return n
    }

    @discardableResult
    func purge() -> Int {
        mutex.lock(); defer { mutex.unlock() }
        let n = cache.count
        cache.removeAll(); order.removeAll(); counters.entries = 0; counters.evictions += n
        return n
    }

    func resolve(_ spec: PipelineSpec, pixelFormat: MTLPixelFormat = .rgba8Unorm) throws -> PipelineProxy {
        mutex.lock(); defer { mutex.unlock() }
        guard spec.pixelFormat == pixelFormat else {
            throw WEXError(.pipeline, "pipeline pixelFormat \(spec.pixelFormat.rawValue) differs from target \(pixelFormat.rawValue)")
        }
        let key = spec.cacheKey(libraryGeneration: generation)
        if let hit = cache[key] {
            if let i = order.firstIndex(of: key) { order.remove(at: i); order.append(key) }
            counters.hits += 1
            return hit
        }
        counters.misses += 1
        guard let library = installed else { throw WEXError(.pipeline, "no shader library loaded") }
        guard let pso = try makePSO(spec: spec, library: library) else { throw WEXError(.pipeline, "empty pipeline spec") }
        counters.compilations += 1
        let proxy = PipelineProxy(spec: spec, key: key, pso: pso)
        if cache.count >= capacity, let oldest = order.first { order.removeFirst(); cache.removeValue(forKey: oldest); counters.evictions += 1 }
        cache[key] = proxy; order.append(key)
        counters.entries = cache.count; counters.peakEntries = max(counters.peakEntries, cache.count)
        return proxy
    }

    private func makePSO(spec: PipelineSpec, library: MTLLibrary) throws -> MTLRenderPipelineState? {
        var vs: MTLFunction
        var fs: MTLFunction?
        do {
            if spec.constants.isEmpty {
                guard let v = library.makeFunction(name: spec.vertexShader) else { throw WEXError(.pipeline, "vertex function '\(spec.vertexShader)' not found") }
                vs = v
                if !spec.fragmentShader.isEmpty {
                    guard let f = library.makeFunction(name: spec.fragmentShader) else { throw WEXError(.pipeline, "fragment function '\(spec.fragmentShader)' not found") }
                    fs = f
                }
            } else {
                let values = MTLFunctionConstantValues()
                for (name, value) in spec.constants {
                    guard var v = Int32(exactly: value) else {
                        throw WEXError(.pipeline, "function constant exceeds Int32")
                    }
                    values.setConstantValue(&v, type: .int, withName: name)
                }
                vs = try library.makeFunction(name: spec.vertexShader, constantValues: values)
                if !spec.fragmentShader.isEmpty { fs = try library.makeFunction(name: spec.fragmentShader, constantValues: values) }
            }
        } catch let e as WEXError { throw e } catch { throw WEXError(.pipeline, "function constant specialisation failed: \(error)") }
        let desc = MTLRenderPipelineDescriptor()
        desc.label = spec.label.isEmpty ? spec.material : spec.label
        desc.vertexFunction = vs; desc.fragmentFunction = fs
        desc.colorAttachments[0].pixelFormat = spec.pixelFormat
        switch spec.blend {
        case .opaque: desc.colorAttachments[0].isBlendingEnabled = false
        case .alpha:
            desc.colorAttachments[0].isBlendingEnabled = true
            desc.colorAttachments[0].rgbBlendOperation = .add; desc.colorAttachments[0].alphaBlendOperation = .add
            desc.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha; desc.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
            desc.colorAttachments[0].sourceAlphaBlendFactor = .one; desc.colorAttachments[0].destinationAlphaBlendFactor = .oneMinusSourceAlpha
        case .additive:
            desc.colorAttachments[0].isBlendingEnabled = true
            desc.colorAttachments[0].rgbBlendOperation = .add; desc.colorAttachments[0].alphaBlendOperation = .add
            desc.colorAttachments[0].sourceRGBBlendFactor = .one; desc.colorAttachments[0].destinationRGBBlendFactor = .one
            desc.colorAttachments[0].sourceAlphaBlendFactor = .one; desc.colorAttachments[0].destinationAlphaBlendFactor = .one
        }
        desc.depthAttachmentPixelFormat = .invalid
        do {
            guard let device = engine?.device else { throw WEXError(.pipeline, "pipeline cache without engine") }
            return try device.makeRenderPipelineState(descriptor: desc)
        } catch let e as WEXError { throw e } catch { throw WEXError(.pipeline, "makeRenderPipelineState failed for \(spec.cacheKey(libraryGeneration: generation)): \(error)") }
    }
}
