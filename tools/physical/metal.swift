// Standalone controls for persistent argument tables. All slots are read back
// independently, including both chroma lanes and all ten bits of P010.
import Foundation
import Metal
import CoreVideo
import IOSurface

struct Failure: Error { let stage: String }
func need<T>(_ value: T?, _ stage: String) throws -> T {
    guard let value else { throw Failure(stage: stage) }
    return value
}
func now() -> UInt64 { DispatchTime.now().uptimeNanoseconds }
func elapsed(_ t: UInt64) -> Double { Double(now() - t) / 1e6 }

let width = 64
let height = ProcessInfo.processInfo.environment["XE_TALL"] == "1" ? 64 : 32
let pixels = width * height
let slots = 2

struct Frame {
    // Retain both CV wrappers and owner until the final completion.
    let owner: CVPixelBuffer
    let wrappers: [CVMetalTexture]
    let planes: [MTLTexture]
    let id: IOSurfaceID
}

func makeFrame(_ cache: CVMetalTextureCache, _ slot: Int, _ ten: Bool) throws -> Frame {
    var attributes: [CFString: Any] = [
        kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any],
        kCVPixelBufferMetalCompatibilityKey: true
    ]
    if ProcessInfo.processInfo.environment["XE_ALIGN"] == "1" {
        attributes[kCVPixelBufferPlaneAlignmentKey] = 16384
    }
    var image: CVPixelBuffer?
    let fmt = ten ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange :
                    kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
    let status = CVPixelBufferCreate(nil, width, height, fmt, attributes as CFDictionary, &image)
    guard status == kCVReturnSuccess, let buffer = image,
          CVPixelBufferGetPlaneCount(buffer) == 2,
          let surface = CVPixelBufferGetIOSurface(buffer)?.takeUnretainedValue() else {
        throw Failure(stage: "surface-\(status)")
    }
    guard CVPixelBufferLockBaseAddress(buffer, []) == kCVReturnSuccess else { throw Failure(stage: "lock") }
    do {
        defer { CVPixelBufferUnlockBaseAddress(buffer, []) }
        for p in 0..<2 {
            let base = try need(CVPixelBufferGetBaseAddressOfPlane(buffer, p), "base")
            let pitch = CVPixelBufferGetBytesPerRowOfPlane(buffer, p)
            guard pitch >= width * (ten ? 2 : 1) else { throw Failure(stage: "pitch") }
            for row in 0..<CVPixelBufferGetHeightOfPlane(buffer, p) {
                let ptr = base.advanced(by: row * pitch)
                for col in 0..<width {
                    let value = slot * 131 + p * 97 + row * 53 + col * 11
                    if ten {
                        ptr.storeBytes(of: UInt16(value & 1023) << 6, toByteOffset: 2 * col, as: UInt16.self)
                    } else {
                        ptr.storeBytes(of: UInt8(value & 255), toByteOffset: col, as: UInt8.self)
                    }
                }
            }
        }
    }
    var wrappers = [CVMetalTexture](), planes = [MTLTexture]()
    for p in 0..<2 {
        let format: MTLPixelFormat = ten ? (p == 0 ? .r16Unorm : .rg16Unorm) :
                                           (p == 0 ? .r8Unorm : .rg8Unorm)
        var wrapper: CVMetalTexture?
        let result = CVMetalTextureCacheCreateTextureFromImage(nil, cache, buffer, nil, format,
            width >> p, height >> p, p, &wrapper)
        guard result == kCVReturnSuccess, let cv = wrapper, let texture = CVMetalTextureGetTexture(cv) else {
            throw Failure(stage: "wrap-\(p)-\(result)")
        }
        wrappers.append(cv)
        planes.append(texture)
    }
    print("slot=\(slot) height=\(height) yPitch=\(CVPixelBufferGetBytesPerRowOfPlane(buffer,0)) uvPitch=\(CVPixelBufferGetBytesPerRowOfPlane(buffer,1))")
    return Frame(owner: buffer, wrappers: wrappers, planes: planes, id: IOSurfaceGetID(surface))
}

// Compile the direct control without any argument-buffer declaration. A Tier 1
// implementation may still run this control if it cannot compile a nested table.
func source(_ mode: String) -> String {
    let nested = mode.hasPrefix("nested")
    let indirect = !mode.hasPrefix("direct")
    // Arrays of texture arguments returned incorrect chroma on the tier-1
    // paravirtual device. Keep the indexed probe explicit and use the
    // same individual texture slots as the player for the direct control.
    let named = mode.hasPrefix("direct") && !mode.hasPrefix("directIndexed")
    let ten = mode.hasSuffix("P010")
    let table = """
    struct Table {
        array<texture2d<float,access::read>,2> y [[id(0)]];
        array<texture2d<float,access::read>,2> uv [[id(2)]];
        device uint *dst [[id(4)]];
        constant uint *seq [[id(5)]];
    };
    """
    let parent = nested ? "struct Parent { constant Table *child [[id(0)]]; };" : ""
    let args = nested ? "constant Parent &root [[buffer(0)]]" : "constant Table &t [[buffer(0)]]"
    let direct = named ? """
        texture2d<float,access::read> y0 [[texture(0)]],
        texture2d<float,access::read> y1 [[texture(1)]],
        texture2d<float,access::read> uv0 [[texture(2)]],
        texture2d<float,access::read> uv1 [[texture(3)]],
        device uint *dst [[buffer(0)]], constant uint *seq [[buffer(1)]]
    """ : """
        array<texture2d<float,access::read>,2> y [[texture(0)]],
        array<texture2d<float,access::read>,2> uv [[texture(2)]],
        device uint *dst [[buffer(0)]], constant uint *seq [[buffer(1)]]
    """
    let ref = indirect ? "t." : ""
    let read = named ?
        "slot == 0 ? float3(y0.read(xy).r, uv0.read(xy / 2u).rg) : float3(y1.read(xy).r, uv1.read(xy / 2u).rg)" :
        "float3(\(ref)y[slot].read(xy).r, \(ref)uv[slot].read(xy / 2u).rg)"
    return """
    #include <metal_stdlib>
    using namespace metal;
    \(indirect ? table : "")
    \(parent)
    kernel void planes(\(indirect ? args : direct), uint i [[thread_position_in_grid]]) {
        \(nested ? "constant Table &t = *root.child;" : "")
        const uint slot = i / \(pixels)u;
        const uint2 xy(i % \(width)u, (i / \(width)u) % \(height)u);
        const float3 value = \(read);
        const uint3 words = uint3(round(value * \(ten ? "65535.f" : "255.f"))) >> \(ten ? 6 : 0);
        const uint packedValue = words.x | (words.y << 10) | (words.z << 20);
        \(ref)dst[i] = packedValue ^ *\(ref)seq;
    }
    """
}

func run(_ gpu: MTLDevice, _ mode: String, _ iterations: Int) throws {
    let nested = mode.hasPrefix("nested"), direct = mode.hasPrefix("direct")
    let ten = mode.hasSuffix("P010")
    if nested && gpu.argumentBuffersSupport != .tier2 {
        print("BLOCKED requires Tier 2")
        exit(77)
    }
    if !direct && gpu.name.lowercased().contains("paravirt") &&
        !gpu.supportsFamily(.mac2) && gpu.argumentBuffersSupport == .tier1 {
        print("BLOCKED known PV argument encoder abort")
        exit(77)
    }
    let options = MTLCompileOptions()
    options.languageVersion = .version2_3
    print("compile")
    let library = try gpu.makeLibrary(source: source(mode), options: options)
    let function = try need(library.makeFunction(name: "planes"), "planes")
    let pipeline = try gpu.makeComputePipelineState(function: function)
    let queue = try need(gpu.makeCommandQueue(), "queue")
    var cache: CVMetalTextureCache?
    guard CVMetalTextureCacheCreate(nil, nil, gpu, nil, &cache) == kCVReturnSuccess,
          let cache else { throw Failure(stage: "cache") }
    print("surfaces")
    let frames = try (0..<slots).map { try makeFrame(cache, $0, ten) }
    defer { withExtendedLifetime((frames, cache)) {} }
    guard Set(frames.map { $0.id }).count == slots else { throw Failure(stage: "alias") }
    let size = pixels * slots * 4
    let dst = try need(gpu.makeBuffer(length: size, options: .storageModeShared), "dst")
    let seq = try need(gpu.makeBuffer(length: 4, options: .storageModeShared), "seq")
    var binding: MTLBuffer?, child: MTLBuffer?
    let setup = now()
    if !direct {
        func allocate(_ encoder: MTLArgumentEncoder) throws -> MTLBuffer {
            print("encodedLength=\(encoder.encodedLength) alignment=\(encoder.alignment)")
            guard encoder.encodedLength > 0, encoder.alignment > 0 else { throw Failure(stage: "layout") }
            let buffer = try need(gpu.makeBuffer(length: encoder.encodedLength, options: .storageModeShared), "table")
            encoder.setArgumentBuffer(buffer, offset: 0)
            return buffer
        }
        print("argument-encoder")
        let root = function.makeArgumentEncoder(bufferIndex: 0)
        binding = try allocate(root)
        let table: MTLArgumentEncoder
        if nested {
            table = try need(root.makeArgumentEncoderForBuffer(atIndex: 0), "nested")
            child = try allocate(table)
            root.setBuffer(child, offset: 0, index: 0)
        } else {
            table = root
        }
        for slot in 0..<slots {
            table.setTexture(frames[slot].planes[0], index: slot)
            table.setTexture(frames[slot].planes[1], index: slot + slots)
        }
        table.setBuffer(dst, offset: 0, index: 4)
        table.setBuffer(seq, offset: 0, index: 5)
    }
    print("setupMS=\(elapsed(setup))")
    let mask = ten ? 1023 : 255
    var expected = [UInt32]()
    for slot in 0..<slots {
        for row in 0..<height {
            for col in 0..<width {
                let luma = (slot * 131 + row * 53 + col * 11) & mask
                let u = slot * 131 + 97 + (row / 2) * 53 + (col / 2) * 22
                let packed = luma | ((u & mask) << 10) | (((u + 11) & mask) << 20)
                expected.append(UInt32(packed))
            }
        }
    }
    var encode = 0.0, gpuMS = 0.0, timed = 0
    for iteration in 1...iterations {
        try autoreleasepool {
            let seed = UInt32(iteration) &* 2654435761
            seq.contents().storeBytes(of: seed, as: UInt32.self)
            memset(dst.contents(), 255, size)
            let t = now()
            let cmd = try need(queue.makeCommandBuffer(), "command")
            let enc = try need(cmd.makeComputeCommandEncoder(), "encoder")
            enc.setComputePipelineState(pipeline)
            if let binding {
                enc.setBuffer(binding, offset: 0, index: 0)
                if let child { enc.useResource(child, usage: .read) }
                enc.useResource(seq, usage: .read)
                enc.useResource(dst, usage: .write)
                for frame in frames {
                    for texture in frame.planes { enc.useResource(texture, usage: .read) }
                }
            } else {
                enc.setBuffer(dst, offset: 0, index: 0)
                enc.setBuffer(seq, offset: 0, index: 1)
                for slot in 0..<slots {
                    enc.setTexture(frames[slot].planes[0], index: slot)
                    enc.setTexture(frames[slot].planes[1], index: slots + slot)
                }
            }
            enc.dispatchThreadgroups(MTLSize(width: pixels * slots / 32, height: 1, depth: 1),
                                     threadsPerThreadgroup: MTLSize(width: 32, height: 1, depth: 1))
            enc.endEncoding()
            encode += elapsed(t)
            if iteration == 1 { print("submitted") }
            cmd.commit()
            cmd.waitUntilCompleted()
            if let error = cmd.error { throw error }
            guard cmd.status == .completed else { throw Failure(stage: "execution") }
            if cmd.gpuEndTime > cmd.gpuStartTime {
                gpuMS += (cmd.gpuEndTime - cmd.gpuStartTime) * 1000
                timed += 1
            }
            let values = dst.contents().assumingMemoryBound(to: UInt32.self)
            if iteration == 1 {
                for i in [0,1,width,pixels,pixels+1] {
                    print("index=\(i) packed=\(values[i] ^ seed) expected=\(expected[i])")
                }
            }
            for i in expected.indices where values[i] != (expected[i] ^ seed) {
                throw Failure(stage: "pixel-\(iteration)-\(i)-actual-\(values[i])-expected-\(expected[i] ^ seed)")
            }
            if iteration == 1 { print("verified") }
        }
    }
    print("PASS \(mode) repetitions=\(iterations) pixelsPerPass=\(pixels * slots) encodeMS=\(encode) gpuMS=\(gpuMS) timed=\(timed)")
}

setbuf(stdout, nil)
let args = CommandLine.arguments
guard args.count == 4, args[2].hasPrefix("0x"), let id = UInt64(args[2].dropFirst(2), radix: 16),
      let count = Int(args[3]), (1...1000).contains(count),
      ["directIndexedNV12", "directIndexedP010", "directNV12", "directP010", "tableNV12", "tableP010", "nestedNV12", "nestedP010"].contains(args[1]),
      let gpu = MTLCopyAllDevices().first(where: { $0.registryID == id }) else { exit(2) }
print("device=\(gpu.name) id=\(gpu.registryID) feature=\(args[1]) msl=2.3 tier=\(gpu.argumentBuffersSupport.rawValue + 1) unified=\(gpu.hasUnifiedMemory)")
do {
    try run(gpu, args[1], count)
} catch {
    print("FAIL \(args[1]) \(error)")
    exit(1)
}
