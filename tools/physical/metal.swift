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

let env = ProcessInfo.processInfo.environment
let flat = env["XE_FLAT"] == "1"
let width = env["XE_WIDE"] == "1" ? 96 : 64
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
        let origin = try need(CVPixelBufferGetBaseAddressOfPlane(buffer, 0), "origin")
        for p in 0..<2 {
            let base = try need(CVPixelBufferGetBaseAddressOfPlane(buffer, p), "base")
            print("slot=\(slot) plane=\(p) relativeBytes=\(origin.distance(to: base))")
            let pitch = CVPixelBufferGetBytesPerRowOfPlane(buffer, p)
            guard pitch >= width * (ten ? 2 : 1) else { throw Failure(stage: "pitch") }
            for row in 0..<CVPixelBufferGetHeightOfPlane(buffer, p) {
                let ptr = base.advanced(by: row * pitch)
                for col in 0..<width {
                    let value = flat ? (slot * 131 + p * (97 + 11 * (col % 2))) :
                                       (slot * 131 + p * 97 + row * 53 + col * 11)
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
    let named = (!indirect && !mode.hasPrefix("directIndexed")) || mode.contains("Named")
    let ten = mode.hasSuffix("P010")
    // Keep bindings at the original indices even when only one array is
    // dynamically addressed. In Hybrid, UV bypasses argument encoding.
    let hybrid = mode.hasPrefix("tableHybrid")
    let yNamed = named || mode.contains("IndexedUV")
    let uvNamed = named || mode.contains("IndexedY") || hybrid
    let fixed = mode.contains("IndexedFixed")
    func declaration(_ symbol: String, _ offset: Int, _ explicit: Bool, _ field: Bool) -> String {
        let tag = field ? "id" : "texture"
        let end = field ? ";" : ","
        let type = "texture2d<float,access::read>"
        if explicit {
            return (0..<2).map { "\(type) \(symbol)\($0) [[\(tag)(\(offset+$0))]]\(end)" }.joined(separator: " ")
        }
        return "array<\(type),2> \(symbol) [[\(tag)(\(offset))]]\(end)"
    }
    let fields = declaration("y", 0, yNamed, true) + (hybrid ? "" : declaration("uv", 2, uvNamed, true))
    let table = """
    struct Table {
        \(fields)
        device uint *dst [[id(4)]];
        constant uint *seq [[id(5)]];
    };
    """
    let parent = nested ? "struct Parent { constant Table *child [[id(0)]]; };" : ""
    let args = nested ? "constant Parent &root [[buffer(0)]]" :
        (hybrid ? declaration("uv", 2, true, false) : "") + "constant Table &t [[buffer(0)]]"
    let direct = declaration("y", 0, yNamed, false) + declaration("uv", 2, uvNamed, false) +
        "device uint *dst [[buffer(0)]], constant uint *seq [[buffer(1)]]"
    let ref = indirect ? "t." : ""
    func expression(_ name: String, _ explicit: Bool, _ coord: String, _ lanes: String) -> String {
        let prefix = name == "uv" && hybrid ? "" : ref
        func access(_ index: String) -> String {
            let sub = explicit ? index : "[\(index)]"
            return "\(prefix)\(name)\(sub).read(\(coord)).\(lanes)"
        }
        if !explicit && !fixed { return access("slot") }
        return "(slot == 0 ? \(access("0")) : \(access("1")))"
    }
    let read = "float3(" + expression("y", yNamed, "xy", "r") + "," +
        expression("uv", uvNamed, "xy/2u", "rg") + ")"
    let rgb = mode == "directRGBP010" ? """
        for (uint j=0; j<4; ++j) {
            bool limited = (j & 1u) != 0;
            float yv = (float(words.x) - (limited ? 64.f : 0.f)) / (limited ? 876.f : 1023.f);
            float2 c = (float2(words.yz) - 512.f) / (limited ? 896.f : 1023.f);
            float3 rgb = j < 2 ?
                float3(yv + 1.5748f*c.y, yv - 0.18732427f*c.x - 0.46812427f*c.y, yv + 1.8556f*c.x) :
                float3(yv + 1.4746f*c.y, yv - 0.16455313f*c.x - 0.57135313f*c.y, yv + 1.8814f*c.x);
            for (uint k=0; k<3; ++k)
                dst[\(pixels * slots)u + 12u*i + 3u*j + k] = as_type<uint>(rgb[k]);
        }
    """ : ""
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
        \(rgb)
    }
    """
}

// Unclipped nonlinear RGB. Matrix/range math is independent of display transfer.
func verifyRGB(_ words: UnsafePointer<UInt32>, _ expected: [UInt32]) throws {
    var maximum = 0.0
    for (i, packed) in expected.enumerated() {
        for j in 0..<4 {
            let kr = j < 2 ? 0.2126 : 0.2627
            let kb = j < 2 ? 0.0722 : 0.0593
            let limited = j % 2 == 1
            let y = (Double(packed & 1023) - (limited ? 64 : 0)) / (limited ? 876 : 1023)
            let u = (Double((packed >> 10) & 1023) - 512) / (limited ? 896 : 1023)
            let v = (Double((packed >> 20) & 1023) - 512) / (limited ? 896 : 1023)
            let r = y + 2 * (1 - kr) * v
            let b = y + 2 * (1 - kb) * u
            let g = (y - kr * r - kb * b) / (1 - kr - kb)
            for (k, value) in [r,g,b].enumerated() {
                let actual = Double(Float(bitPattern: words[12*i + 3*j + k]))
                guard actual.isFinite else { throw Failure(stage: "rgb-nonfinite") }
                maximum = max(maximum, abs(value - actual))
            }
        }
    }
    print("BT709+BT2020-NCL full+limited maxAbsRGB=\(maximum)")
    // 16 FP32 ulps at unity for the matrix only. Integer plane reads stay exact.
    guard maximum <= 16 * Double(Float.ulpOfOne) else { throw Failure(stage: "rgb-matrix") }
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
    options.languageVersion = mode.hasPrefix("direct30") ? .version3_0 : mode.contains("24") ? .version2_4 : .version2_3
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
    let rgb = mode == "directRGBP010"
    let size = pixels * slots * 4 * (rgb ? 13 : 1)
    // Isolate plane-offset handling by copying only chroma to independent
    // textures. The same indexed shader, encoder layout and samples remain.
    var uv = frames.map { $0.planes[1] }
    var heap: MTLHeap?
    let split = mode.hasPrefix("directIndexedSplit") || mode.hasPrefix("tableSplit")
    if split {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: uv[0].pixelFormat,
            width: width/2, height: height/2, mipmapped: false)
        d.usage = .shaderRead
        d.storageMode = .private
        uv = try (0..<slots).map { _ in try need(gpu.makeTexture(descriptor: d), "split-uv") }
        print("independent chromaCopyBytesPerPass=\(width * height * slots * (ten ? 2 : 1) / 2)")
    } else if mode.hasPrefix("heap") || mode.hasPrefix("directIndexedHeap") {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: uv[0].pixelFormat,
            width: width/2, height: height/2, mipmapped: false)
        d.usage = .shaderRead
        d.storageMode = .private
        let req = gpu.heapTextureSizeAndAlign(descriptor: d)
        guard req.size > 0, req.align > 0 else { throw Failure(stage: "heap-layout") }
        let hd = MTLHeapDescriptor()
        hd.storageMode = .private
        hd.hazardTrackingMode = .tracked
        hd.size = ((req.size + req.align - 1) / req.align) * req.align * slots
        let pool = try need(gpu.makeHeap(descriptor: hd), "heap")
        heap = pool
        uv = try (0..<slots).map { _ in try need(pool.makeTexture(descriptor: d), "heap-uv") }
        print("heapUsed=\(pool.usedSize) maxFree=\(pool.maxAvailableSize(alignment: req.align)) chromaCopyBytesPerPass=\(width * height * slots * (ten ? 2 : 1) / 2)")
    }
    let dst = try need(gpu.makeBuffer(length: size, options: .storageModeShared), "dst")
    let seq = try need(gpu.makeBuffer(length: 4, options: .storageModeShared), "seq")
    var binding: MTLBuffer?, child: MTLBuffer?, dynamic: MTLArgumentEncoder?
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
            if !mode.hasPrefix("tableHybrid") { table.setTexture(uv[slot], index: slot + slots) }
        }
        if mode.hasPrefix("rotate") { dynamic = table }
        table.setBuffer(dst, offset: 0, index: 4)
        table.setBuffer(seq, offset: 0, index: 5)
    }
    print("setupMS=\(elapsed(setup))")
    let mask = ten ? 1023 : 255
    var reference = [UInt32]()
    for slot in 0..<slots {
        for row in 0..<height {
            for col in 0..<width {
                let luma = (slot * 131 + (flat ? 0 : row * 53 + col * 11)) & mask
                let u = slot * 131 + 97 + (flat ? 0 : (row / 2) * 53 + (col / 2) * 22)
                let packed = luma | ((u & mask) << 10) | (((u + 11) & mask) << 20)
                reference.append(UInt32(packed))
            }
        }
    }
    let swapped: [UInt32] = dynamic == nil ? [] : Array(reference[pixels...]) + Array(reference[..<pixels])
    var encode = 0.0, gpuMS = 0.0, timed = 0
    for iteration in 1...iterations {
        try autoreleasepool {
            let expected = dynamic != nil && iteration.isMultiple(of: 2) ? swapped : reference
            let seed = UInt32(iteration) &* 2654435761
            seq.contents().storeBytes(of: seed, as: UInt32.self)
            memset(dst.contents(), 255, size)
            let t = now()
            let cmd = try need(queue.makeCommandBuffer(), "command")
            if let dynamic {
                // The previous dispatch has completed before any table changes.
                let shift = (iteration - 1) % slots
                for i in 0..<slots {
                    let j = (i + shift) % slots
                    dynamic.setTexture(frames[j].planes[0], index: i)
                    dynamic.setTexture(uv[j], index: i + slots)
                }
            }
            if heap != nil || split {
                let blit = try need(cmd.makeBlitCommandEncoder(), "uv-blit")
                for i in 0..<slots {
                    blit.copy(from: frames[i].planes[1], sourceSlice: 0, sourceLevel: 0,
                              sourceOrigin: MTLOrigin(), sourceSize: MTLSize(width: width/2, height: height/2, depth: 1),
                              to: uv[i], destinationSlice: 0, destinationLevel: 0, destinationOrigin: MTLOrigin())
                }
                blit.endEncoding()
            }
            let enc = try need(cmd.makeComputeCommandEncoder(), "encoder")
            enc.setComputePipelineState(pipeline)
            if let binding {
                enc.setBuffer(binding, offset: 0, index: 0)
                if let child { enc.useResource(child, usage: .read) }
                enc.useResource(seq, usage: .read)
                enc.useResource(dst, usage: .write)
                if let heap { enc.useHeap(heap) }
                for i in 0..<slots {
                    enc.useResource(frames[i].planes[0], usage: .read)
                    if mode.hasPrefix("tableHybrid") { enc.setTexture(uv[i], index: slots+i) }
                    else { enc.useResource(uv[i], usage: .read) }
                }
            } else {
                enc.setBuffer(dst, offset: 0, index: 0)
                enc.setBuffer(seq, offset: 0, index: 1)
                for slot in 0..<slots {
                    enc.setTexture(frames[slot].planes[0], index: slot)
                    enc.setTexture(uv[slot], index: slots + slot)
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
                var mismatches = [0, 0, 0]
                for j in expected.indices {
                    let diff = values[j] ^ seed ^ expected[j]
                    for k in 0..<3 where (diff >> (10*k)) & 1023 != 0 { mismatches[k] += 1 }
                }
                let actual = values[i] ^ seed
                print("DIVERGED slot=\(i/pixels) x=\(i%width) y=\((i%pixels)/width) YUVerrors=\(mismatches)")
                for k in 0..<3 {
                    print("channel=\(k) got=\((actual >> (10*k)) & 1023) expected=\((expected[i] >> (10*k)) & 1023)")
                }
                throw Failure(stage: "pixel-\(iteration)-\(i)-actual-\(values[i])-expected-\(expected[i] ^ seed)")
            }
            if rgb { try verifyRGB(values.advanced(by: expected.count), expected) }
            if iteration == 1 { print("verified") }
        }
    }
    print("PASS \(mode) repetitions=\(iterations) pixelsPerPass=\(pixels * slots) encodeMS=\(encode) gpuMS=\(gpuMS) timed=\(timed)")
}

setbuf(stdout, nil)
let args = CommandLine.arguments
let modes = ["directIndexed", "direct", "table", "nested", "tableNamed", "rotateNamed", "nestedNamed", "heap", "direct24", "direct30", "directIndexedHeap", "directIndexedSplit", "tableSplit",
             "directIndexedFixed", "directIndexedY", "directIndexedUV", "directIndexed24",
             "tableIndexedFixed", "tableIndexedY", "tableIndexedUV", "tableHybrid", "table24"]
guard args.count == 4, args[2].hasPrefix("0x"), let id = UInt64(args[2].dropFirst(2), radix: 16),
      let count = Int(args[3]), (1...1000).contains(count),
      args[1] == "directRGBP010" || modes.contains(where: { args[1] == $0+"NV12" || args[1] == $0+"P010" }),
      let gpu = MTLCopyAllDevices().first(where: { $0.registryID == id }) else { exit(2) }
print("device=\(gpu.name) id=\(gpu.registryID) feature=\(args[1]) msl=\(args[1].hasPrefix("direct30") ? "3.0" : args[1].contains("24") ? "2.4" : "2.3") tier=\(gpu.argumentBuffersSupport.rawValue + 1) unified=\(gpu.hasUnifiedMemory)")
do {
    try run(gpu, args[1], count)
} catch {
    print("FAIL \(args[1]) \(error)")
    if let f = error as? Failure, f.stage.hasPrefix("pixel-") || f.stage.hasPrefix("rgb-") { exit(65) }
    exit(1)
}
