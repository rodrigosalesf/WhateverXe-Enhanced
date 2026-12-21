// Types.swift — public value types; owned GPU objects are reached only through leases/tickets.
import Foundation
import Metal
import simd

public struct WEXError: Error, CustomStringConvertible, LocalizedError, Equatable {
    public enum Category: String { case configuration, validation, encoding, submission, completion, pipeline, fallback, resource, unsupported }
    public let category: Category
    public let message: String
    public init(_ category: Category, _ message: String) { self.category = category; self.message = message }
    public var description: String { "[\(category.rawValue)] \(message)" }
    public var errorDescription: String? { description }
}

/// Generation-tagged ticket to a pool-owned resource; valid only with the issuing engine.
public struct Handle<T>: Hashable, CustomStringConvertible, Codable {
    public let raw: UInt64
    public init(raw: UInt64) { self.raw = raw }
    public var index: Int { Int(raw >> 20) }
    public var generation: UInt32 { UInt32(truncatingIfNeeded: raw & 0xFFFFF) }
    public static func make(index: Int, generation: UInt32) -> Handle<T> { Handle(raw: UInt64(index) << 20 | UInt64(generation & 0xFFFFF)) }
    public var description: String { "\(T.self)#\(index).\(generation)" }
}
public struct BufferLeaseBox {}
public struct TextureLeaseBox {}
public struct PipelineLeaseBox {}

/// Leased slice `[offset, offset+length)` of a pool buffer. Do not use a slice
/// after releasing its ticket. GPU-private leases return `nil` from `contents`.
public struct BufferSlice {
    public let handle: Handle<BufferLeaseBox>
    public let buffer: MTLBuffer
    public let offset: Int
    public let length: Int
    public let cpuAccessible: Bool
    public let label: String
    public var gpuAddress: UInt64 { buffer.gpuAddress + UInt64(offset) }
    public func contents<T>(as: T.Type = T.self) -> UnsafeMutablePointer<T>? {
        guard cpuAccessible else { return nil }
        return UnsafeMutableRawPointer(buffer.contents()).advanced(by: offset).assumingMemoryBound(to: T.self)
    }
    public var rawContents: UnsafeMutableRawPointer? {
        guard cpuAccessible else { return nil }
        return UnsafeMutableRawPointer(buffer.contents()).advanced(by: offset)
    }
}

public enum BufferRole: String { case storage, vertex, index, uniform, indirect, scratch }

public struct BufferRequest: Hashable {
    public var size: Int
    public var alignment: Int
    public var cpuAccessible: Bool
    public var role: BufferRole
    public init(size: Int, alignment: Int = 256, cpuAccessible: Bool = true, role: BufferRole = .storage) {
        self.size = size; self.alignment = alignment; self.cpuAccessible = cpuAccessible; self.role = role
    }
}

public struct BufferPoolStats: Codable, Equatable, Sendable {
    public var capacityBytes: Int = 0
    public var inUseBytes: Int = 0
    public var freeBytes: Int = 0
    public var allocations: Int = 0
    public var reused: Int = 0
    public var freesToPool: Int = 0
    public var evictions: Int = 0
    public var peakBytes: Int = 0
    public var entries: Int = 0
}

public struct TextureRequest: Hashable {
    public static func == (a: TextureRequest, b: TextureRequest) -> Bool {
        a.width == b.width && a.height == b.height && a.pixelFormat == b.pixelFormat && a.usage == b.usage && a.label == b.label
    }
    public func hash(into h: inout Hasher) { h.combine(width); h.combine(height); h.combine(pixelFormat.rawValue); h.combine(usage.rawValue); h.combine(label) }

    public var width: Int
    public var height: Int
    public var pixelFormat: MTLPixelFormat
    public var usage: MTLTextureUsage
    public var label: String
    public init(width: Int, height: Int, pixelFormat: MTLPixelFormat, usage: MTLTextureUsage = [.renderTarget, .shaderRead], label: String = "") {
        self.width = width; self.height = height; self.pixelFormat = pixelFormat; self.usage = usage; self.label = label
    }
    public func descriptor() -> MTLTextureDescriptor {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: pixelFormat, width: width, height: height, mipmapped: false)
        d.usage = usage; d.storageMode = .private
        return d
    }
    public var bytesPerPixel: Int? {
        switch pixelFormat {
        case .rgba8Unorm, .rgba8Unorm_srgb, .bgra8Unorm, .bgra8Unorm_srgb: return 4
        case .rgba16Float: return 8
        case .r32Float: return 4
        case .rgba32Float: return 16
        default: return nil
        }
    }
    public var bytesPerRow: Int? { bytesPerPixel.map { $0 * width } }
    public var byteSize: Int? { bytesPerRow.map { $0 * height } }
    /// A normalised sample coordinate for pixel `(x, y)` from this request; used by readback/verification.
    public func pixel(u x: Int, v y: Int) -> (x: Int, y: Int) { (x, y) }
}

/// Pooled `.private` texture. Fresh and resumed leases have undefined contents;
/// `resume` aliases the same texture with a fresh ticket and does not copy.
public struct TextureLease {
    public let handle: Handle<TextureLeaseBox>
    public let texture: MTLTexture
    public let width: Int
    public let height: Int
    public let pixelFormat: MTLPixelFormat
    public let usage: MTLTextureUsage
    public let poolKey: TextureRequest
    public var label: String { poolKey.label }
}

public struct TexturePoolStats: Codable, Equatable, Sendable {
    public var entries: Int = 0
    public var inUse: Int = 0
    public var free: Int = 0
    public var allocations: Int = 0
    public var reused: Int = 0
    public var freesToPool: Int = 0
    public var evictions: Int = 0
    public var peakEntries: Int = 0
    public var bytesInUse: Int = 0
    public var budgetBytes: Int = 0
}

public enum BlendMode: String, Codable, Hashable { case opaque, alpha, additive }

/// Render pipeline requirements. `constants` are integer function constants
/// (bool = 0/1) specialised into the PSO; stable cache key includes shader library
/// generation, stage functions, format, blend, vertex layout and all constants.
public struct PipelineSpec: Hashable {
    public var material: String
    public var vertexShader: String
    public var fragmentShader: String
    public var pixelFormat: MTLPixelFormat
    public var blend: BlendMode
    /// `scene` (position, colour) or anything else (built-in primitive/instanced layout).
    public var vertexDescriptor: String
    public var constants: [String: Int64]
    public var label: String
    public init(material: String, vertex: String = "materialVertex", fragment: String = "materialFragment",
                pixelFormat: MTLPixelFormat = .rgba8Unorm, blend: BlendMode = .opaque,
                vertexDescriptor: String = "scene", constants: [String: Int64] = [:], label: String = "") {
        self.material = material; self.vertexShader = vertex; self.fragmentShader = fragment
        self.pixelFormat = pixelFormat; self.blend = blend; self.vertexDescriptor = vertexDescriptor
        self.constants = constants; self.label = label
    }
    /// Stable FNV-1a 64-bit cache key (library generation included).
    public func cacheKey(libraryGeneration: UInt64) -> String {
        var parts: [String] = ["lib=\(libraryGeneration)", "kind=\(kind)", "mat=\(material)", "vs=\(vertexShader)", "fs=\(fragmentShader)",
                              "fmt=\(pixelFormat.rawValue)", "blend=\(blend.rawValue)", "vd=\(vertexDescriptor)"]
        for (k, v) in constants.sorted(by: { $0.key < $1.key }) { parts.append("c[\(k)]=\(v)") }
        return parts.joined(separator: "|")
    }
    public var kind: String { fragmentShader.isEmpty ? "depthOnly" : "draw" }
}

public func stableHashHex(_ text: String) -> String {
    var hash: UInt64 = 0xcbf29ce484222325
    for byte in text.utf8 { hash ^= UInt64(byte); hash = hash &* 0x100000001b3 }
    return String(format: "%016llx", hash)
}

// MARK: - Built-in GPU layouts (mirrors of the built-in MSL)

public enum GPULayout {
    public static let vertexStride = 32
    public static let instanceStride = 64
    public static let materialSize = 32
    public static let viewSize = 32
    public static let drawParamsSize = 32
    public static let cullUniformsSize = 32
    public static let cullOutputSize = 32
    public static let drawArgumentsSize = 20

    public static let shaderSource = """
    #include <metal_stdlib>
    using namespace metal;

    struct ViewGPU { float2 viewport; float width; float height; uint hasInstances; uint pad; };
    struct InstanceGPU {
        packed_float2 pos; packed_float2 size; float rotation; uint mask;
        packed_float4 color; uint flags; uint group; float depth; float pad;
    };
    struct MaterialGPU { float4 tint; uint mode; float seed; float2 extra; };
    struct DrawParamsGPU { float4 color; float shade; uint key; float pad0; float pad1; };
    struct CullGPU { uint mask; uint instanceCount; uint maxVisible; uint mode; uint cullMask; uint indexCount; uint baseVertex; uint writeArgs; };
    struct DrawIndexedGPU { uint indexCount; uint instanceCount; uint indexStart; int baseVertex; uint baseInstance; };
    struct CullOut { DrawIndexedGPU args; uint total; uint overflow; uint flags; };

    static float4 materialColor(MaterialGPU m, uint mode) {
        float4 base = m.tint;
        if (mode == 0u) return base;
        if (mode == 1u) return float4(1.0 - base.r, base.g, base.b, base.a);
        if (mode == 2u) return float4(base.g, base.b, base.r, base.a);
        if (mode == 3u) return float4(base.r * base.r, base.g * base.g, base.b * base.b, base.a);
        return float4(base.b, base.r, base.g, base.a);
    }

    static float2 cornerOf(uint vid) { return float2(float(vid & 1u), float((vid >> 1) & 1u)); }

    static float2 toNDC(float2 t) { return float2(t.x * 2.0 - 1.0, t.y * 2.0 - 1.0); }

    struct ColOut { float4 position [[position]]; float4 color; float2 local; };

    struct VOut { float4 position [[position]]; float4 color; float2 local; };
    // Vertex parameters are plain 16-byte line constants (one per attribute) so no
    // struct layout can drift between Swift and MSL: buffer(3)=float4 colour,
    // buffer(4)=float4 (shade, key, 0, 0).
    vertex VOut materialVertex(uint vid [[vertex_id]], constant float4& col [[buffer(3)]], constant float4& p2 [[buffer(4)]]) {
        VOut o;
        o.position = float4(toNDC(cornerOf(vid)), 0.5, 1.0);
        o.color = col; o.local = cornerOf(vid);
        return o;
    }

    vertex VOut instancedVertex(uint vid [[vertex_id]], uint iid [[instance_id]], constant InstanceGPU* instances [[buffer(2)]],
                                constant float4& col [[buffer(3)]], constant float4& p2 [[buffer(4)]]) {
        // Four-vertex strip: (x,y) = (vid>>1, vid&1). Read bytes explicitly so
        // packed_float4 and Swift's SIMD storage/alignment cannot change offsets.
        constant const float* raw = reinterpret_cast<constant const float*>(instances + iid);
        const float2 position = float2(raw[0], raw[1]);
        const float2 size = float2(raw[2], raw[3]);
        const float depth = raw[12];
        // G==0 is a valid channel value, not an extra brightness scale.
        float2 unit = float2(float(vid >> 1), float(vid & 1u));
        float2 corner = float2(unit.x, unit.y);
        float2 ndc = float2(corner.x * 2.0 - 1.0, corner.y * 2.0 - 1.0) * size;
        VOut o;
        o.position = float4(ndc + position, depth, 1.0);
        o.color = float4(float3(raw[6], raw[7], raw[8]) * col.rgb, col.a);
        o.local = corner;
        return o;
    }

    vertex VOut plainVertex(uint vid [[vertex_id]], constant float4& col [[buffer(3)]], constant float4& p2 [[buffer(4)]]) {
        VOut o;
        o.position = float4(toNDC(cornerOf(vid)), 0.5, 1.0);
        o.color = col; o.local = cornerOf(vid);
        return o;
    }

    fragment float4 materialFragment(VOut in [[stage_in]], constant float4& tint [[buffer(0)]], constant float4& p2 [[buffer(1)]]) {
        uint mode = uint(p2.y);
        float4 base = (mode == 0u) ? tint : (mode == 1u) ? float4(1.0 - tint.r, tint.g, tint.b, tint.a) : (mode == 2u) ? float4(tint.g, tint.b, tint.r, tint.a) : float4(tint.b, tint.r, tint.g, tint.a);
        float4 c = in.color * base;
        float shade = p2.x;
        float t = (1.0 - shade * 0.25 + shade * 0.25 * (in.local.x + in.local.y) * 0.5);
        return float4(clamp(c.rgb * t, 0.0, 1.0), clamp(c.a, 0.0, 1.0));
    }

    fragment float4 depthOnlyFragment() { return float4(0.0); }

    kernel void cullInstances(device const InstanceGPU* inInstances [[buffer(0)]],
                              device InstanceGPU* outInstances [[buffer(1)]],
                              constant CullGPU& u [[buffer(2)]],
                              device CullOut* out [[buffer(3)]],
                              uint tid [[thread_index_in_threadgroup]]) {
        if (tid == 0u) {
            uint n = min(u.instanceCount, 4096u);
            uint k = 0u;
            uint overflow = 0u;
            for (uint i = 0u; i < n; ++i) {
                InstanceGPU inst = inInstances[i];
                bool visible = (inst.flags & 1u) == 0u;
                if (u.mode == 1u) visible = visible && ((inst.mask & u.cullMask) != 0u);
                else if (u.mode == 2u) visible = visible && ((inst.mask & u.cullMask) == 0u);
                if (!visible) continue;
                if (k < u.maxVisible) { outInstances[k] = inst; ++k; }
                else { ++overflow; }
            }
            out->args.indexCount = u.indexCount;
            out->args.instanceCount = min(k, u.maxVisible);
            out->args.indexStart = 0u;
            out->args.baseVertex = int(u.baseVertex);
            out->args.baseInstance = 0u;
            out->total = n;
            out->overflow = overflow;
            out->flags = (k == 0u) ? 1u : 0u;
        }
    }
    """
}

// MARK: - Scene value types (CPU writer side)

public struct SceneVertex: Equatable, Codable {
    public var x: Float, y: Float, z: Float, w: Float
    public var r: Float, g: Float, b: Float, a: Float
    public init(x: Float, y: Float, z: Float, w: Float = 1, r: Float, g: Float, b: Float, a: Float = 1) {
        self.x = x; self.y = y; self.z = z; self.w = w; self.r = r; self.g = g; self.b = b; self.a = a
    }
}

public struct InstanceData: Equatable, Codable {
    public var position: SIMD2<Float>
    public var size: SIMD2<Float>
    public var rotation: Float
    public var mask: UInt32
    public var color: SIMD4<Float>
    public var flags: UInt32
    public var group: UInt32
    public var depth: Float
    public var padding: Float = 0
    public static let stride = 64
    public init(position: SIMD2<Float>, size: SIMD2<Float>, rotation: Float = 0, mask: UInt32 = 1,
                color: SIMD4<Float> = .init(1, 1, 1, 1), flags: UInt32 = 0, group: UInt32 = 0, depth: Float = 0.5) {
        self.position = position; self.size = size; self.rotation = rotation; self.mask = mask
        self.color = color; self.flags = flags; self.group = group; self.depth = depth
    }
    public var isHidden: Bool { flags & 1 != 0 }
}

public struct MaterialUniforms: Equatable, Codable {
    public var tint: SIMD4<Float>
    public var mode: UInt32
    public var seed: Float
    public var extra: SIMD2<Float>
    public init(tint: SIMD4<Float> = .init(1, 1, 1, 1), mode: UInt32 = 0, seed: Float = 0, extra: SIMD2<Float> = .zero) {
        self.tint = tint; self.mode = mode; self.seed = seed; self.extra = extra
    }
}

/// Per-draw constant block (32 bytes): colour, shade (0..1 variation), primitive
/// key (3 = full target, otherwise the command's own NDC quad geometry).
public struct DrawParamsGPU: Equatable, Codable {
    public var color: SIMD4<Float>
    public var shade: Float
    public var key: UInt32
    public var pad0: Float = 0
    public var pad1: Float = 0
    public init(color: SIMD4<Float> = .init(1, 1, 1, 1), shade: Float = 0, key: UInt32 = 0) {
        self.color = color; self.shade = shade; self.key = key
    }
}

/// Culling kernel parameters (32 bytes, `CullGPU` in MSL). `mode`: 0 keep all,
/// 1 keep `(mask & cullMask) != 0`, 2 keep `(mask & cullMask) == 0`.
public struct CullGPUUniforms: Equatable {
    public var mask: UInt32
    public var instanceCount: UInt32
    public var maxVisible: UInt32
    public var mode: UInt32
    public var cullMask: UInt32
    public var indexCount: UInt32
    public var baseVertex: UInt32
    public var writeArgs: UInt32
    public init(mask: UInt32 = 0, instanceCount: UInt32, maxVisible: UInt32, mode: UInt32 = 1, cullMask: UInt32 = 1,
                indexCount: UInt32 = 0, baseVertex: Int32 = 0, writeArgs: Bool = true) {
        self.mask = mask; self.instanceCount = instanceCount; self.maxVisible = maxVisible; self.mode = mode
        self.cullMask = cullMask; self.indexCount = indexCount; self.baseVertex = UInt32(bitPattern: baseVertex)
        self.writeArgs = writeArgs ? 1 : 0
    }
}

/// Real 20-byte `MTLDrawIndexedPrimitivesIndirectArguments` layout.
public struct DrawIndexedArguments: Equatable, Codable {
    public var indexCount: UInt32
    public var instanceCount: UInt32
    public var indexStart: UInt32
    public var baseVertex: Int32
    public var baseInstance: UInt32
    public static let stride = 20
    public init(indexCount: UInt32, instanceCount: UInt32, indexStart: UInt32 = 0, baseVertex: Int32 = 0, baseInstance: UInt32 = 0) {
        self.indexCount = indexCount; self.instanceCount = instanceCount; self.indexStart = indexStart
        self.baseVertex = baseVertex; self.baseInstance = baseInstance
    }
}

/// 32-byte `CullOut`: 20-byte args, then total tested, overflow, flags (bit 0 = zero visible).
public struct CullGPUOutput: Equatable {
    public var drawArgs: DrawIndexedArguments
    public var total: UInt32
    public var overflow: UInt32
    public var flags: UInt32
    public static let stride = 32
}

// MARK: - Commands

public enum IndirectMapping: String, Equatable, Codable { case instanced, quadPerInstance }

/// One render command. Geometry is a quad per instance from `InstanceData`
/// (instanced) or a CPU-written quad with `DrawParamsGPU`. `pipeline` comes from
/// `GraphicsEngine.pipeline(_:)`. With `instances != nil` the vertex shader is the
/// built-in `instancedVertex` (the pipeline spec selects it) and the instance
/// buffer is read at `instanceOffsetBytes` with stride 64.
public struct DrawCommand: Equatable {
    public var pipeline: Handle<PipelineLeaseBox>
    public var params: DrawParamsGPU
    public var instances: Handle<BufferLeaseBox>?
    public var instanceCount: Int
    public var instanceOffsetBytes: Int
    public var material: MaterialUniforms
    public var viewport: ViewportRect?
    public var scissor: ClipRect?
    public var depthCompare: MTLCompareFunction
    public var depthWrite: Bool
    public var cull: MTLCullMode
    /// Lower layers first; equal layers keep input order (stable sort).
    public var layer: Int
    public var label: String
    public init(pipeline: Handle<PipelineLeaseBox>, params: DrawParamsGPU = .init(), instances: Handle<BufferLeaseBox>? = nil,
                instanceCount: Int = 1, instanceOffsetBytes: Int = 0, material: MaterialUniforms = .init(),
                viewport: ViewportRect? = nil, scissor: ClipRect? = nil, depthCompare: MTLCompareFunction = .lessEqual,
                depthWrite: Bool = true, cull: MTLCullMode = .none, layer: Int = 0, label: String = "") {
        self.pipeline = pipeline; self.params = params; self.instances = instances; self.instanceCount = instanceCount
        self.instanceOffsetBytes = instanceOffsetBytes; self.material = material; self.viewport = viewport; self.scissor = scissor
        self.depthCompare = depthCompare; self.depthWrite = depthWrite; self.cull = cull; self.layer = layer; self.label = label
    }
}

/// Indexed quad command: `indices` holds uint32 corner indices; `indexCount`
/// must be a multiple of 6 (two triangles per quad).
public struct IndexedDrawCommand: Equatable {
    public var pipeline: Handle<PipelineLeaseBox>
    public var params: DrawParamsGPU
    public var indices: Handle<BufferLeaseBox>
    public var indexCount: Int
    public var indexOffsetBytes: Int
    public var instances: Handle<BufferLeaseBox>?
    public var instanceCount: Int
    public var instanceOffsetBytes: Int
    public var material: MaterialUniforms
    public var viewport: ViewportRect?
    public var scissor: ClipRect?
    public var depthCompare: MTLCompareFunction
    public var depthWrite: Bool
    public var cull: MTLCullMode
    public var layer: Int
    public var label: String
    public init(pipeline: Handle<PipelineLeaseBox>, indices: Handle<BufferLeaseBox>, indexCount: Int, indexOffsetBytes: Int = 0,
                params: DrawParamsGPU = .init(), instances: Handle<BufferLeaseBox>? = nil, instanceCount: Int = 1,
                instanceOffsetBytes: Int = 0, material: MaterialUniforms = .init(), viewport: ViewportRect? = nil,
                scissor: ClipRect? = nil, depthCompare: MTLCompareFunction = .lessEqual, depthWrite: Bool = true,
                cull: MTLCullMode = .none, layer: Int = 0, label: String = "") {
        self.pipeline = pipeline; self.indices = indices; self.indexCount = indexCount; self.indexOffsetBytes = indexOffsetBytes
        self.params = params; self.instances = instances; self.instanceCount = instanceCount; self.instanceOffsetBytes = instanceOffsetBytes
        self.material = material; self.viewport = viewport; self.scissor = scissor; self.depthCompare = depthCompare
        self.depthWrite = depthWrite; self.cull = cull; self.layer = layer; self.label = label
    }
}

/// CPU-filled indirect draw. `args` holds a 20-byte `DrawIndexedArguments` at
/// `argsOffsetBytes` (any 4-byte offset allowed); the engine copies them to a
/// 256-byte aligned per-draw slot at encode time. `indexCapacity` is the usable
/// index count after `indexOffsetBytes`; args are validated against it before commit.
public struct CPUDraw: Equatable {
    public var pipeline: Handle<PipelineLeaseBox>
    public var indices: Handle<BufferLeaseBox>
    public var indexOffsetBytes: Int
    public var indexCapacity: Int
    public var args: Handle<BufferLeaseBox>
    public var argsOffsetBytes: Int
    public var instances: Handle<BufferLeaseBox>?
    public var instanceOffsetBytes: Int
    public var instanceCapacity: Int
    public var params: DrawParamsGPU
    public var material: MaterialUniforms
    public var viewport: ViewportRect?
    public var scissor: ClipRect?
    public var depthCompare: MTLCompareFunction
    public var depthWrite: Bool
    public var cull: MTLCullMode
    public var layer: Int
    public var label: String
    public init(pipeline: Handle<PipelineLeaseBox>, indices: Handle<BufferLeaseBox>, indexOffsetBytes: Int = 0, indexCapacity: Int,
                args: Handle<BufferLeaseBox>, argsOffsetBytes: Int = 0, params: DrawParamsGPU = .init(),
                instances: Handle<BufferLeaseBox>? = nil, instanceOffsetBytes: Int = 0, instanceCapacity: Int = 0,
                material: MaterialUniforms = .init(), viewport: ViewportRect? = nil, scissor: ClipRect? = nil,
                depthCompare: MTLCompareFunction = .lessEqual, depthWrite: Bool = true, cull: MTLCullMode = .none,
                layer: Int = 0, label: String = "") {
        self.pipeline = pipeline; self.indices = indices; self.indexOffsetBytes = indexOffsetBytes; self.indexCapacity = indexCapacity
        self.args = args; self.argsOffsetBytes = argsOffsetBytes; self.params = params; self.instances = instances
        self.instanceOffsetBytes = instanceOffsetBytes; self.instanceCapacity = instanceCapacity; self.material = material
        self.viewport = viewport; self.scissor = scissor; self.depthCompare = depthCompare; self.depthWrite = depthWrite
        self.cull = cull; self.layer = layer; self.label = label
    }
}

/// GPU-produced indirect draw: the culling kernel scans `sourceInstances`
/// (<= 4096), compacts visible `InstanceData` into a pool buffer and writes a
/// 20-byte `DrawIndexedArguments`. `indices` supplies the shared quad index list.
/// `maxVisible` is the fixed output cap: overflow is counted in the stats and
/// never drawn. Zero visible is a legal no-draw state.
public struct GPUIndirect: Equatable {
    public var pipeline: Handle<PipelineLeaseBox>
    public var sourceInstances: Handle<BufferLeaseBox>
    public var sourceOffsetBytes: Int
    public var sourceCount: Int
    public var maxVisible: Int
    public var mode: UInt32
    public var cullMask: UInt32
    public var indices: Handle<BufferLeaseBox>
    public var indexOffsetBytes: Int
    public var indexCapacity: Int
    public var indicesPerInstance: Int
    public var params: DrawParamsGPU
    public var material: MaterialUniforms
    public var viewport: ViewportRect?
    public var scissor: ClipRect?
    public var layer: Int
    public var label: String
    public var mapping: IndirectMapping
    public init(pipeline: Handle<PipelineLeaseBox>, sourceInstances: Handle<BufferLeaseBox>, sourceOffsetBytes: Int = 0,
                sourceCount: Int, maxVisible: Int, mode: UInt32 = 1, cullMask: UInt32 = 1,
                indices: Handle<BufferLeaseBox>, indexOffsetBytes: Int = 0, indexCapacity: Int, indicesPerInstance: Int = 6,
                params: DrawParamsGPU = .init(), material: MaterialUniforms = .init(), viewport: ViewportRect? = nil,
                scissor: ClipRect? = nil, layer: Int = 0, label: String = "", mapping: IndirectMapping = .instanced) {
        self.pipeline = pipeline; self.sourceInstances = sourceInstances; self.sourceOffsetBytes = sourceOffsetBytes
        self.sourceCount = sourceCount; self.maxVisible = maxVisible; self.mode = mode; self.cullMask = cullMask
        self.indices = indices; self.indexOffsetBytes = indexOffsetBytes; self.indexCapacity = indexCapacity
        self.indicesPerInstance = indicesPerInstance; self.params = params; self.material = material
        self.viewport = viewport; self.scissor = scissor; self.layer = layer; self.label = label; self.mapping = mapping
    }
}

public enum Command: Equatable {
    /// Non-indexed quad draw (instanced when `instances != nil`).
    case draw(DrawCommand)
    /// Indexed quad draw (instanced when `instances != nil`).
    case drawIndexed(IndexedDrawCommand)
    /// CPU-filled indirect indexed draw (20-byte args in a buffer, aligned slot at encode).
    case indirect(CPUDraw)
    /// GPU culling + compaction; args written by the kernel and consumed by
    /// `drawIndexedPrimitives(indirectBuffer:indirectBufferOffset:)`.
    case gpuIndirect(GPUIndirect)
}

/// Distinct submission strategies; none touches `MTLIndirectCommandBuffer` (ICB).
public enum DrawBackend: String, Codable, CaseIterable, Hashable {
    /// One draw call per command; PSO state cached across runs.
    case direct
    /// Contiguous compatible commands collapse: same PSO/geometry/mask/material/scissor/viewport into
    /// one instanced draw (using the instance-buffer path; indexed uses its element buffer).
    case instanced
    /// CPU-filled `DrawIndexedArguments` per draw at 256-byte aligned slots,
    /// `drawIndexedPrimitives(primitiveType:indexType:indexBuffer:indexBufferOffset:indirectBuffer:indirectBufferOffset:)`.
    case indirect
    /// GPU culling+compaction fills visible instances and a 20-byte draw args struct;
    /// the render pass draws from that buffer.
    case gpuArguments
}

public enum AutoStrategy: String, Codable { case direct, adaptive }

public enum BackendSelection: Codable, Hashable {
    case automatic(AutoStrategy)
    case direct
    case instanced
    case indirect
    case gpuArguments
    public var forcedBackend: DrawBackend? {
        switch self { case .direct: return .direct; case .instanced: return .instanced; case .indirect: return .indirect; case .gpuArguments: return .gpuArguments; case .automatic: return nil }
    }
    public var name: String {
        switch self { case .automatic(let s): return "automatic.\(s.rawValue)"; case .direct: return "direct"; case .instanced: return "instanced"; case .indirect: return "indirect"; case .gpuArguments: return "gpuArguments" }
    }
}

// MARK: - Completion

public struct SubmissionTicket: Hashable, Codable, CustomStringConvertible {
    public let id: UInt64
    public init(id: UInt64) { self.id = id }
    public var description: String { "submission#\(id)" }
}

public final class DispatchRecord: Codable, CustomStringConvertible {
    public var ticket: UInt64 = 0
    public var backend: DrawBackend = .direct
    public var requestedBackend: String = ""
    public var requests: Int = 0
    public var drawCalls: Int = 0
    public var indirectCalls: Int = 0
    public var instancesSubmitted: Int = 0
    public var encodeSeconds: Double = 0
    public var submitSeconds: Double = 0
    public var completionSeconds: Double = 0
    public var totalSeconds: Double = 0
    public var gpuSeconds: Double = 0
    public var allocations: Int = 0
    public var bufferAllocations: Int = 0
    public var bufferEvictions: Int = 0
    public var pipelineHits: Int = 0
    public var pipelineMisses: Int = 0
    public var pipelineEvictions: Int = 0
    public var pipelineCompilations: Int = 0
    public var textureHits: Int = 0
    public var textureMisses: Int = 0
    public var bufferHighWaterBytes: Int = 0
    public var bufferCapacityBytes: Int = 0
    public var fallback: String? = nil
    public var status: String = "pending"
    public init() {}
    public var description: String { "ticket \(ticket) \(backend.rawValue) status=\(status) draws=\(drawCalls)" }
}

public struct SubmissionError: Error, CustomStringConvertible, LocalizedError {
    public let ticket: SubmissionTicket?
    public let underlying: String
    public init(ticket: SubmissionTicket?, _ underlying: String) { self.ticket = ticket; self.underlying = underlying }
    public var description: String { "\(ticket.map { "ticket \($0.id): " } ?? "")\(underlying)" }
    public var errorDescription: String? { description }
}

public struct ClipRect: Equatable, Codable, Hashable {
    public var x: Int, y: Int, width: Int, height: Int
    public init(x: Int, y: Int, width: Int, height: Int) { self.x = x; self.y = y; self.width = width; self.height = height }
    public func intersect(_ other: ClipRect) -> ClipRect {
        let x0 = max(x, other.x), y0 = max(y, other.y)
        let x1 = min(x + width, other.x + other.width), y1 = min(y + height, other.y + other.height)
        return ClipRect(x: x0, y: y0, width: max(0, x1 - x0), height: max(0, y1 - y0))
    }
}

public struct ViewportRect: Equatable, Codable, Hashable {
    public var x: Double, y: Double, width: Double, height: Double
    public init(x: Double, y: Double, width: Double, height: Double) { self.x = x; self.y = y; self.width = width; self.height = height }
    public var clip: ClipRect { ClipRect(x: Int(x.rounded()), y: Int(y.rounded()), width: Int(width.rounded()), height: Int(height.rounded())) }
}
