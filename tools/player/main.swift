import UniformTypeIdentifiers
// Local clear video. AVPlayer owns demux, decoder policy and the audio clock.
// The Metal device below is the presentation device only.
import AppKit
import AVFoundation
import CoreVideo
import IOSurface
import MetalKit
import CryptoKit
import Darwin

private let shader = """
#include <metal_stdlib>
using namespace metal;
struct Raster { float4 position [[position]]; float2 uv; };
vertex Raster triangle(uint id [[vertex_id]]) {
    float2 uv = float2(id == 1 ? 2 : 0, id == 2 ? 2 : 0);
    return {float4(2*uv.x-1, 1-2*uv.y, 0, 1), uv};
}
fragment float4 video(Raster p [[stage_in]], texture2d<float> y [[texture(0)]],
                      texture2d<float> uv [[texture(1)]],
                      constant float4 *params [[buffer(0)]]) {
    constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear);
    float4 scale = params[0], color = params[1];
    float luma = (y.sample(s,p.uv).r * scale.x - scale.y) / scale.z;
    float2 chroma = (uv.sample(s,p.uv + color.zw).rg * scale.x - scale.w) / params[2].x;
    float kr = color.x, kb = color.y;
    float r = luma + (2-2*kr)*chroma.y, b = luma + (2-2*kb)*chroma.x;
    float g = (luma-kr*r-kb*b)/(1-kr-kb);
    return float4(r,g,b,1);
}
"""

private enum Failure: Error { case gpu, cache, planes, command, input, arguments }

// Input is native planar 4:2:0. Ten-bit samples are right-aligned, unlike P010.
private let planarShader = """
kernel void checkCodes(texture2d<float, access::read> src [[texture(0)]],
                       device ushort *dst [[buffer(0)]], constant float& scale [[buffer(1)]],
                       uint2 p [[thread_position_in_grid]]) {
    if (p.x < src.get_width() && p.y < src.get_height())
        dst[p.y * src.get_width() + p.x] = ushort(round(src.read(p).r * scale));
}
fragment float4 nativePlanes(Raster p [[stage_in]], texture2d<float> y [[texture(0)]],
                            texture2d<float> u [[texture(1)]], texture2d<float> v [[texture(2)]],
                            constant float4 *params [[buffer(0)]]) {
    constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear);
    float4 scale = params[0], color = params[1];
    float luma = (y.sample(s,p.uv).r * scale.x - scale.y) / scale.z;
    float2 xy = p.uv + color.zw;
    float2 chroma = (float2(u.sample(s,xy).r,v.sample(s,xy).r) * scale.x - scale.w) / params[2].x;
    float kr = color.x, kb = color.y;
    float r = luma + (2-2*kr)*chroma.y, b = luma + (2-2*kb)*chroma.x;
    float g = (luma-kr*r-kb*b)/(1-kr-kb);
    return float4(r,g,b,1);
}
"""

private typealias PlaneAccess = @convention(c) (UnsafeMutableRawPointer, Int32,
    UnsafeMutablePointer<UnsafeMutableRawPointer?>, UnsafeMutablePointer<Int32>) -> Int32

// Keep the dynamic library and decoder allocation alive through Metal's
// last reference, including seeks, cancellation and command failures.
private final class BorrowAPI {
    typealias Acquire = @convention(c) (UnsafeMutableRawPointer, Int32,
        UnsafeMutablePointer<UnsafeMutableRawPointer?>, UnsafeMutablePointer<Int32>,
        UnsafeMutablePointer<Int>, UnsafeMutablePointer<UnsafeMutableRawPointer?>) -> Int32
    typealias Release = @convention(c) (UnsafeMutableRawPointer) -> Void
    let handle: UnsafeMutableRawPointer
    let acquire: Acquire
    let release: Release
    init(_ path: String) throws {
        guard let h = dlopen(path, RTLD_NOW | RTLD_LOCAL) else { throw Failure.input }
        guard let a = dlsym(h, "xe_borrow"), let r = dlsym(h, "xe_release") else {
            dlclose(h)
            throw Failure.input
        }
        handle = h
        acquire = unsafeBitCast(a, to: Acquire.self)
        release = unsafeBitCast(r, to: Release.self)
    }
    deinit { dlclose(handle) }
}

private final class Lease {
    let owner: BorrowAPI
    let token: UnsafeMutableRawPointer
    init(_ owner: BorrowAPI, _ token: UnsafeMutableRawPointer) {
        self.owner = owner
        self.token = token
    }
    deinit { owner.release(token) }
}

private final class Storage {
    let textures: [MTLTexture]
    let staging: [MTLBuffer]
    let strides: [Int]
    let heap: MTLHeap?

    init(_ device: MTLDevice, _ frame: UnsafeMutableRawPointer, _ api: BorrowAPI,
         _ w: Int, _ h: Int, _ bits: Int) throws {
        var buffers = [MTLBuffer](), views = [MTLTexture](), pitches = [Int]()
        let page = Int(getpagesize())
        guard page > 0 else { throw Failure.planes }
        for i in 0...2 {
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: bits == 8 ? .r8Unorm : .r16Unorm,
                width: i == 0 ? w : w/2, height: i == 0 ? h : h/2, mipmapped: false)
            d.storageMode = .shared
            d.usage = .shaderRead
            var base: UnsafeMutableRawPointer?, token: UnsafeMutableRawPointer?
            var stride: Int32 = 0
            var length = 0
            guard api.acquire(frame, Int32(i), &base, &stride, &length, &token) == 0,
                  let token else { throw Failure.planes }
            let lease = Lease(api, token)
            let pitch = Int(stride), align = device.minimumLinearTextureAlignment(for: d.pixelFormat)
            guard let base, Int(bitPattern: base) % page == 0, length % page == 0,
                  align > 0, pitch % align == 0, pitch >= d.width*(bits == 8 ? 1 : 2),
                  length >= pitch*d.height, length <= device.maxBufferLength,
                  let buffer = device.makeBuffer(bytesNoCopy: base, length: length, options: .storageModeShared,
                      deallocator: { [lease] _,_ in withExtendedLifetime(lease) {} }),
                  buffer.contents() == base,
                  let view = buffer.makeTexture(descriptor: d, offset: 0, bytesPerRow: pitch)
            else { throw Failure.planes }
            buffers.append(buffer)
            views.append(view)
            pitches.append(pitch)
        }
        textures = views
        staging = buffers
        strides = pitches
        heap = nil
    }

    init(_ device: MTLDevice, _ w: Int, _ h: Int, _ bits: Int, _ useHeap: Bool) throws {
        var descriptions = [MTLTextureDescriptor]()
        var capacity = 0
        for i in 0...2 {
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: bits == 8 ? .r8Unorm : .r16Unorm,
                width: i == 0 ? w : w/2, height: i == 0 ? h : h/2, mipmapped: false)
            d.usage = .shaderRead
            d.storageMode = useHeap ? .private : .shared
            if useHeap {
                let size = device.heapTextureSizeAndAlign(descriptor: d)
                guard size.size > 0, size.align > 0 else {
                    fputs("heap texture size or alignment unavailable\n", stderr)
                    throw Failure.planes
                }
                capacity += size.size + size.align
            }
            descriptions.append(d)
        }
        var arena: MTLHeap?
        if useHeap {
            let desc = MTLHeapDescriptor()
            desc.storageMode = .private
            desc.hazardTrackingMode = .tracked
            desc.size = capacity
            arena = device.makeHeap(descriptor: desc)
            guard arena != nil else { throw Failure.planes }
        }
        var buffers = [MTLBuffer](), views = [MTLTexture](), pitches = [Int]()
        for d in descriptions {
            let row = d.width * (bits == 8 ? 1 : 2)
            let alignment = max(256, device.minimumLinearTextureAlignment(for: d.pixelFormat))
            let pitch = ((row + alignment - 1) / alignment) * alignment
            guard let buffer = device.makeBuffer(length: pitch*d.height, options: .storageModeShared)
                else { throw Failure.planes }
            let view: MTLTexture?
            if let arena { view = arena.makeTexture(descriptor: d) }
            else { view = buffer.makeTexture(descriptor: d, offset: 0, bytesPerRow: pitch) }
            guard let view else { throw Failure.planes }
            buffers.append(buffer)
            views.append(view)
            pitches.append(pitch)
        }
        textures = views
        staging = buffers
        strides = pitches
        heap = arena
    }
}

// A slot returns only after the queue, optional redraw and all GPU completions
// release their references. No aliasing between outstanding submissions.
private final class PlanePool {
    let device: MTLDevice
    let useHeap: Bool
    private let lock = NSLock()
    private var idle = [Storage]()
    private var allocations = 0
    private var reserved = 0
    init(_ device: MTLDevice, _ useHeap: Bool) {
        self.device = device
        self.useHeap = useHeap
    }
    func take(_ w: Int, _ h: Int, _ bits: Int) throws -> Storage {
        lock.lock()
        let available = idle.popLast()
        lock.unlock()
        if let available { return available }
        let slot = try Storage(device, w, h, bits, useHeap)
        lock.lock()
        allocations += 1
        reserved += slot.staging.reduce(0) { $0 + $1.length } + (slot.heap?.size ?? 0)
        lock.unlock()
        return slot
    }
    func recycle(_ slot: Storage) {
        lock.lock()
        idle.append(slot)
        lock.unlock()
    }
    func stats() -> [String:Int] {
        lock.lock()
        defer { lock.unlock() }
        return ["slots": allocations, "reservedBytes": reserved, "idle": idle.count]
    }
}

private final class PlanarFrame {
    let width, height, bits, matrix: Int
    let slot: Storage
    private let pool: PlanePool?
    init(pool: PlanePool, frame: UnsafeMutableRawPointer, access: PlaneAccess, borrow: BorrowAPI?,
         w: Int, h: Int, bits: Int, matrix: Int, verify: Bool, hash: inout SHA256) throws {
        self.pool = borrow == nil ? pool : nil
        width = w
        height = h
        self.bits = bits
        self.matrix = matrix
        if let borrow {
            slot = try Storage(pool.device, frame, borrow, w, h, bits)
            if !verify { return }
        } else {
            slot = try pool.take(w, h, bits)
        }
        for plane in 0...2 {
            var base: UnsafeMutableRawPointer?
            var srcPitch: Int32 = 0
            let row = slot.textures[plane].width * (bits == 8 ? 1 : 2)
            guard access(frame, Int32(plane), &base, &srcPitch) == 0,
                  let base, Int(srcPitch) >= row else { throw Failure.planes }
            let destination = slot.staging[plane].contents()
            let pitch = slot.strides[plane], rows = slot.textures[plane].height
            if borrow != nil {
                guard destination == base, pitch == Int(srcPitch) else { throw Failure.planes }
                for y in 0..<rows {
                    hash.update(bufferPointer: UnsafeRawBufferPointer(start: base.advanced(by: pitch*y), count: row))
                }
            } else if pitch == row && Int(srcPitch) == row {
                memcpy(destination, base, rows*row)
                if verify { hash.update(bufferPointer: UnsafeRawBufferPointer(start: destination, count: rows*row)) }
            } else {
                for y in 0..<rows {
                    let dst = destination.advanced(by: pitch*y)
                    memcpy(dst, base.advanced(by: Int(srcPitch)*y), row)
                    if verify { hash.update(bufferPointer: UnsafeRawBufferPointer(start: dst, count: row)) }
                }
            }
        }
    }
    deinit { pool?.recycle(slot) }
    func upload(_ command: MTLCommandBuffer) throws {
        guard slot.heap != nil else { return }
        guard let blit = command.makeBlitCommandEncoder() else { throw Failure.command }
        for i in 0...2 {
            let texture = slot.textures[i]
            blit.copy(from: slot.staging[i], sourceOffset: 0, sourceBytesPerRow: slot.strides[i],
                      sourceBytesPerImage: slot.strides[i] * texture.height,
                      sourceSize: MTLSize(width: texture.width, height: texture.height, depth: 1),
                      to: texture, destinationSlice: 0, destinationLevel: 0,
                      destinationOrigin: MTLOrigin(x: 0, y: 0, z: 0))
        }
        blit.endEncoding()
    }
}

// WXF1 is a single-producer, video-only pipe. Blocking input stays off the
// display thread. Three queued pictures plus two submitted commands bound
// the working set; a slow consumer makes the decoder block on stdout.
private final class FrameStream {
    struct Picture {
        let pts: Double
        let image: CVPixelBuffer?
        let planar: PlanarFrame?
    }
    private let condition = NSCondition()
    private var queue: [Picture] = []
    private var finished = false
    private var cancelled = false
    private var broken = false
    private var count = 0, codecID = 0, highWater = 0
    private var bytes = 0
    private var checksum = ""
    private let verify: Bool
    // Clock and skip accounting belong exclusively to the view thread.
    private var epoch: Double?
    private var pausedAt: Double?
    private var skipped = 0
    private let rate: Double

    private typealias Callback = @convention(c) (UnsafeMutableRawPointer, UnsafeMutableRawPointer, Int32, Int32, Int32, Int32, Int32, Double) -> Int32
    private typealias Decode = @convention(c) (UnsafePointer<CChar>, Int32, Int32, Double, UnsafeMutableRawPointer, Callback) -> Int32
    private typealias Pack = @convention(c) (UnsafeMutableRawPointer, UnsafeMutableRawPointer, Int32, UnsafeMutableRawPointer, Int32) -> Int32
    private var pack: Pack?
    private let input: URL?
    private let threads: Int32
    private let depth: Int
    private var packingSeconds = 0.0
    private var waitSeconds = 0.0

    private let options: Options
    private let offset: Double
    private var borrowAPI: BorrowAPI?
    private var planeAccess: PlaneAccess?
    private let planePool: PlanePool?
    private var target: Int
    private var underruns = 0
    private var phase = [Double]()
    private var prePull = [Int:Int]()
    private var stable = 0
    private var began = false
    private var uploadSeconds = 0.0
    #if XE_HARDWARE
    private let decoder = HardwareDecoder()
    #endif

    init(options: Options, input: URL?, seek: Double, device: MTLDevice) {
        self.options = options
        self.input = input
        offset = seek
        threads = options.threads
        depth = options.depth
        target = options.adaptive ? min(2, depth) : depth
        rate = options.halfSpeed ? 0.5 : 1
        verify = options.trace && !options.hardware
        planePool = options.planar ? PlanePool(device, options.heap) : nil
    }

    private var length: Double?
    private var passStart: Int64 = 0
    var duration: Double? {
        condition.lock()
        defer { condition.unlock() }
        return length
    }
    private var ready: Bool {
        began || broken || finished || queue.count >= (options.adaptive ? target : 1)
    }
    var isPrimed: Bool {
        condition.lock()
        defer { condition.unlock() }
        return ready
    }

    func start() {
        DispatchQueue.global(qos: .userInitiated).async { [self] in
            do { try runDecoder() }
            catch {
                fputs("Invalid or incomplete video: \(error)\n", stderr)
                condition.lock()
                broken = true
                condition.unlock()
            }
        }
    }

    func cancel() {
        #if XE_HARDWARE
        if options.hardware { decoder.cancel() }
        #endif
        condition.lock()
        cancelled = true
        condition.signal()
        condition.unlock()
    }

    func togglePause() {
        let now = CACurrentMediaTime()
        if let pause = pausedAt {
            if let start = epoch { epoch = start + now - pause }
            pausedAt = nil
        } else { pausedAt = now }
    }

    func next(audioTime: Double? = nil) throws -> (Picture?, Bool) {
        condition.lock()
        defer { condition.unlock() }
        if broken { throw Failure.input }
        if !ready { return (nil, false) }
        if queue.isEmpty {
            if began && !finished && pausedAt == nil {
                underruns += 1
                stable = 0
                if options.adaptive { target = min(depth, target+1) }
                condition.signal()
            }
            return (nil, finished)
        }
        if let pause = pausedAt {
            guard !began else { return (nil, false) }
            // A paused seek consumes exactly one preview. Anchor resume at its PTS.
            began = true
            let preview = queue.removeFirst()
            epoch = pause - max(0, preview.pts - offset) / rate
            condition.signal()
            return (preview, false)
        }
        let now = CACurrentMediaTime()
        began = true
        if let audioTime, audioTime.isFinite {
            epoch = now - max(0, audioTime - offset)/rate
        }
        if epoch == nil { epoch = now }
        let clock = offset + (now - (epoch ?? now)) * rate
        // A small lookahead accommodates the alternating 16/17ms WebM ticks.
        // Never move the epoch to conceal a slow producer.
        let interval = queue.count > 1 ? queue[1].pts - queue[0].pts : 0
        let deadline = clock + (options.adaptive ? min(0.004, interval * 0.22) : 0)
        if options.trace && phase.count < 65536 {
            phase.append((clock - queue[0].pts) * 1000)
            prePull[queue.count, default: 0] += 1
        }
        var ready: Picture?
        while let first = queue.first, first.pts <= deadline {
            if ready != nil { skipped += 1 }
            ready = queue.removeFirst()
        }
        if ready != nil {
            if options.adaptive {
                stable += 1
                if stable >= 120 && queue.count >= target-1 {
                    target = max(min(2,depth), target-1)
                    stable = 0
                }
            }
            condition.signal()
        }
        return (ready, false)
    }

    func report() -> [String: Any] {
        condition.lock()
        defer { condition.unlock() }
        var result: [String:Any] = [
                "transport": options.hardware ? "videotoolbox" : input == nil ? "WXF1" :
                    options.av1Loan ? "av1-borrowed" : options.borrowed ? "vp9-borrowed" : options.heap ? "planar-heap" : options.planar ? "planar-shared" : "in-process",
                "depth": depth, "adaptive": options.adaptive, "queueTarget": target,
                "emptyPolls": underruns, "planeUploadSeconds": uploadSeconds,
                "nativeVP9": options.nativeVP9, "seekOffset": offset,
                "passes": options.passes, "threadsRequested": threads, "packSeconds": packingSeconds, "producerWaitSeconds": waitSeconds,
                "framesRead": count, "codecID": codecID, "queuePeak": highWater,
                "payloadBytes": bytes, "skippedLate": skipped, "cleanEnd": finished,
                "planeSHA256": checksum, "invalid": broken, "pending": queue.count]
        if !phase.isEmpty {
            let samples = phase.sorted()
            result["clockMinusHeadMs"] = ["p05": samples[(samples.count-1)/20],
                                          "median": samples[(samples.count-1)/2],
                                          "p95": samples[(samples.count-1)*19/20]]
            result["prePullDepth"] = Dictionary(uniqueKeysWithValues: prePull.map { (String($0.key), $0.value) })
        }
        if options.borrowed {
            result["decoderPlanesMapped"] = count * 3
            result["appUploadBytes"] = 0
        } else if let pool = planePool {
            result["planePool"] = pool.stats()
            result["appUploadBytes"] = bytes
        }
        #if XE_HARDWARE
        if options.hardware { result["vt"] = decoder.report() }
        #endif
        return result
    }

    private func readExactly(_ target: UnsafeMutableRawPointer, _ length: Int) throws {
        var done = 0
        while done < length {
            let n = Darwin.read(STDIN_FILENO, target.advanced(by: done), length - done)
            if n < 0 && errno == EINTR { continue }
            guard n > 0 else { throw Failure.input }
            done += n
        }
    }

    // One synchronous producer owns the decoder frame until pack returns.
    // The queue and Metal command completion retain the destination independently.
    private var pool: CVPixelBufferPool?
    private var layout: [Int] = []
    private var previous: Int64 = -1
    private var hash = SHA256()

    private func capacity() -> Bool {
        let began = CACurrentMediaTime()
        condition.lock()
        defer { condition.unlock() }
        while queue.count >= target && !cancelled { condition.wait() }
        waitSeconds += CACurrentMediaTime() - began
        return !cancelled
    }

    private func runDecoder() throws {
        if options.hardware {
            #if XE_HARDWARE
            guard let input else { throw Failure.input }
            try decoder.run(url: input, limit: options.limit, requireHardware: !options.vtAuto) { [self] image, pts in
                guard capacity(), pts.isFinite, pts >= 0 else { return false }
                condition.lock()
                defer { condition.unlock() }
                if cancelled { return false }
                queue.append(Picture(pts: pts, image: image, planar: nil))
                count += 1
                highWater = max(highWater, queue.count)
                bytes += CVPixelBufferGetDataSize(image)
                return true
            }
            #else
            throw Failure.input
            #endif
        } else if let input {
            let path = Bundle.main.executableURL!.deletingLastPathComponent()
                .appendingPathComponent("../Frameworks/libXeDecode.dylib").standardizedFileURL.path
            guard let handle = dlopen(path, RTLD_NOW | RTLD_LOCAL) else { throw Failure.input }
            defer { pack = nil; planeAccess = nil; dlclose(handle) }
            if options.borrowed { borrowAPI = try BorrowAPI(path) }
            let entry = options.av1Loan ? "xe_decode_av1_borrowed" :
                        options.borrowed ? "xe_decode_borrowed" : "xe_decode_ex"
            guard let decodeSymbol = dlsym(handle, entry),
                  let accessSymbol = dlsym(handle, "xe_plane"),
                  let packSymbol = dlsym(handle, "xe_pack") else { throw Failure.input }
            planeAccess = unsafeBitCast(accessSymbol, to: PlaneAccess.self)
            pack = unsafeBitCast(packSymbol, to: Pack.self)
            let decode = unsafeBitCast(decodeSymbol, to: Decode.self)
            var span: Int64 = 0
            if options.smoke == nil || options.passes > 1 {
                typealias Duration = @convention(c) (UnsafePointer<CChar>) -> Double
                guard let symbol = dlsym(handle, "xe_duration") else { throw Failure.input }
                let seconds = unsafeBitCast(symbol, to: Duration.self)(input.path)
                if seconds.isFinite && seconds > 0 && seconds < 1e8 {
                    condition.lock()
                    length = seconds
                    condition.unlock()
                    span = Int64((seconds * 1e6).rounded())
                }
                guard options.passes == 1 || span > 0 else { throw Failure.input }
            }
            // Stress mode reopens the demuxer on a continuous presentation timeline.
            for pass in 0..<options.passes {
                passStart = Int64(pass) * span
                let rc = decode(input.path, threads, options.nativeVP9 ? 1 : 0, offset, Unmanaged.passUnretained(self).toOpaque()) {
                    ctx, frame, codec, width, height, bits, matrix, pts in
                    let owner = Unmanaged<FrameStream>.fromOpaque(ctx).takeUnretainedValue()
                    guard owner.capacity(), pts.isFinite, pts >= 0, pts < 1e10 else { return 1 }
                    do {
                        try owner.enqueue(frame, Int(width), Int(height), Int(bits), Int(matrix),
                                          Int(codec), owner.passStart + Int64((pts * 1e6).rounded()))
                        return 0
                    } catch {
                        fputs("enqueue failed: \(error)\n", stderr)
                        return 1
                    }
                }
                condition.lock()
                let stopping = cancelled
                condition.unlock()
                if stopping { return }
                guard rc == 0, previous >= passStart else { throw Failure.input }
            }
        } else {
            try consume()
        }
        let hex = verify ? hash.finalize().map { String(format: "%02x", $0) }.joined() : ""
        condition.lock()
        checksum = hex
        finished = !cancelled
        condition.unlock()
    }

    private func consume() throws {
        while capacity() {
            var words = [UInt32](repeating: 0, count: 8)
            try words.withUnsafeMutableBytes { try readExactly($0.baseAddress!, $0.count) }
            // Little endian WXF1 / END1. No native struct packing across processes.
            if words[0] == 0x31444e45 {
                guard previous >= 0, words.dropFirst().allSatisfy({ $0 == 0 }) else { throw Failure.input }
                return
            }
            let w = Int(words[1]), h = Int(words[2]), bits = Int(words[3])
            let matrix = Int(words[4]), codec = Int(words[5])
            let stamp = Int64(bitPattern: UInt64(words[6]) | (UInt64(words[7]) << 32))
            guard words[0] == 0x31465857 else { throw Failure.input }
            try enqueue(nil, w, h, bits, matrix, codec, stamp)
        }
    }

    private func enqueue(_ frame: UnsafeMutableRawPointer?, _ w: Int, _ h: Int, _ bits: Int,
                         _ matrix: Int, _ codec: Int, _ stamp: Int64) throws {
        guard (2...3840).contains(w), (2...2160).contains(h),
              w % 2 == 0, h % 2 == 0, bits == 8 || bits == 10,
              [601, 709, 2020].contains(matrix), codec == 1 || codec == 9,
              stamp > previous, previous >= 0 || stamp == 0 || offset > 0 else { throw Failure.input }
        previous = stamp
        let key = [w, h, bits, matrix, codec]
        if let planePool, let frame, let planeAccess {
            guard layout.isEmpty || key == layout else { throw Failure.input }
            layout = key
            let begin = CACurrentMediaTime()
            let planes = try PlanarFrame(pool: planePool, frame: frame, access: planeAccess, borrow: borrowAPI,
                w: w, h: h, bits: bits, matrix: matrix, verify: verify, hash: &hash)
            condition.lock()
            defer { condition.unlock() }
            uploadSeconds += CACurrentMediaTime() - begin
            if cancelled { return }
            queue.append(Picture(pts: offset + Double(stamp)/1e6, image: nil, planar: planes))
            highWater = max(highWater, queue.count)
            codecID = codec
            count += 1
            bytes += w*h*3/2 * (bits == 10 ? 2 : 1)
            return
        }
        if pool == nil {
            let fmt = bits == 10 ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange :
                                   kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
            let attr: [String: Any] = [
                kCVPixelBufferWidthKey as String: w, kCVPixelBufferHeightKey as String: h,
                kCVPixelBufferPixelFormatTypeKey as String: fmt,
                kCVPixelBufferMetalCompatibilityKey as String: true,
                kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()
            ]
            guard CVPixelBufferPoolCreate(nil, nil, attr as CFDictionary, &pool) == kCVReturnSuccess
            else { throw Failure.planes }
            layout = key
        }
        guard let pool, key == layout else { throw Failure.input }
        let row = w * (bits == 10 ? 2 : 1)
        var elapsed = 0.0
        let image: CVPixelBuffer = try autoreleasepool {
            var result: CVPixelBuffer?
            guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &result) == kCVReturnSuccess,
                  let buffer = result, CVPixelBufferGetPlaneCount(buffer) == 2,
                  CVPixelBufferLockBaseAddress(buffer, []) == kCVReturnSuccess else { throw Failure.planes }
            defer { CVPixelBufferUnlockBaseAddress(buffer, []) }
            if let frame {
                let begin = CACurrentMediaTime()
                guard let pack, let y = CVPixelBufferGetBaseAddressOfPlane(buffer, 0),
                      let uv = CVPixelBufferGetBaseAddressOfPlane(buffer, 1),
                      pack(frame, y, Int32(CVPixelBufferGetBytesPerRowOfPlane(buffer, 0)),
                           uv, Int32(CVPixelBufferGetBytesPerRowOfPlane(buffer, 1))) == 0
                else { throw Failure.planes }
                elapsed = CACurrentMediaTime() - begin
            }
            for i in 0...1 {
                let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, i)
                let rows = i == 0 ? h : h / 2
                guard let base = CVPixelBufferGetBaseAddressOfPlane(buffer, i),
                      stride >= row, CVPixelBufferGetHeightOfPlane(buffer, i) == rows
                else { throw Failure.planes }
                let contiguous = stride == row
                for y in 0..<(contiguous ? 1 : rows) {
                    let ptr = base.advanced(by: stride * y)
                    let size = contiguous ? rows * row : row
                    if frame == nil { try readExactly(ptr, size) }
                    if verify { hash.update(bufferPointer: UnsafeRawBufferPointer(start: ptr, count: size)) }
                }
            }
            let tag: CFString = matrix == 601 ? kCVImageBufferYCbCrMatrix_ITU_R_601_4 :
                (matrix == 2020 ? kCVImageBufferYCbCrMatrix_ITU_R_2020 : kCVImageBufferYCbCrMatrix_ITU_R_709_2)
            CVBufferSetAttachment(buffer, kCVImageBufferYCbCrMatrixKey, tag, .shouldPropagate)
            return buffer
        }
        condition.lock()
        packingSeconds += elapsed
        queue.append(Picture(pts: offset + Double(stamp) / 1e6, image: image, planar: nil))
        highWater = max(highWater, queue.count)
        codecID = codec
        count += 1
        bytes += row * h * 3 / 2
        condition.unlock()
    }
}

private struct Options {
    var stream = false
    var integrated = false
    var hardware = false, vtAuto = false, warmup = false
    var av1Loan = false, borrowed = false
    var adaptive = false, planar = false, heap = false, nativeVP9 = false
    var limit = 0, passes = 1
    var soundtrack: URL?
    var audio = false
    var threads: Int32 = 2
    var depth = 3
    var id: UInt64?
    var smoke: Double?
    var libraryURL: URL?
    var halfSpeed = false
    var trace = false
    var ten = false
    var url: URL?

    init() throws {
        var args = CommandLine.arguments.dropFirst()
        while let arg = args.popFirst() {
            switch arg {
            case "--stream": stream = true
            case "--integrated": integrated = true
            case "--passes":
                guard let raw = args.popFirst(), let n = Int(raw), (1...200).contains(n) else { throw Failure.arguments }
                passes = n
            case "--adaptive": adaptive = true
            case "--dav1d-planes": av1Loan = true; borrowed = true; planar = true
            case "--borrowed": borrowed = true; planar = true; nativeVP9 = true
            case "--planar": planar = true
            case "--heap": planar = true; heap = true
            case "--native-vp9": nativeVP9 = true
            case "--warmup": warmup = true
            case "--audio": audio = true
            case "--soundtrack":
                guard let path = args.popFirst() else { throw Failure.arguments }
                soundtrack = URL(fileURLWithPath: path)
                audio = true
            #if XE_HARDWARE
            case "--vt-required": guard !hardware else { throw Failure.arguments }; hardware = true
            case "--vt-auto": guard !hardware else { throw Failure.arguments }; hardware = true; vtAuto = true
            case "--limit":
                guard let raw = args.popFirst(), let n = Int(raw), (1...36000).contains(n) else { throw Failure.arguments }
                limit = n
            #endif
            case "--threads":
                guard let str = args.popFirst(), let v = Int32(str), (1...16).contains(v) else { throw Failure.arguments }
                threads = v
            case "--depth":
                guard let str = args.popFirst(), let v = Int(str), (1...8).contains(v) else { throw Failure.arguments }
                depth = v
            case "--gpu":
                guard let raw = args.popFirst()?.lowercased(),
                      let value = UInt64(raw.hasPrefix("0x") ? String(raw.dropFirst(2)) : raw, radix: 16)
                else { throw Failure.arguments }
                id = value
            case "--smoke":
                guard let raw = args.popFirst(), let seconds = Double(raw),
                      (1...3600).contains(seconds) else { throw Failure.arguments }
                smoke = seconds
            case "--library":
                guard let path = args.popFirst(), libraryURL == nil else { throw Failure.arguments }
                libraryURL = URL(fileURLWithPath: path)
            case "--half-speed": halfSpeed = true
            case "--trace": trace = true
            case "--ten": ten = true
            default:
                guard !arg.hasPrefix("-"), url == nil else { throw Failure.arguments }
                url = URL(fileURLWithPath: arg)
            }
        }
        if stream && (url != nil || ten) { throw Failure.arguments }
        if integrated && smoke == nil { audio = true }
        guard !(av1Loan && nativeVP9), !(borrowed && heap), passes == 1 || (integrated && smoke != nil && !audio),
              !((planar || nativeVP9 || audio) && !integrated), !(hardware && integrated),
              !(planar && libraryURL != nil), limit == 0 || hardware else { throw Failure.arguments }
        if integrated || hardware {
            guard !stream, url != nil, !ten else { throw Failure.arguments }
            stream = true
        }
        if !stream && smoke != nil && url == nil { throw Failure.arguments }
    }
}

private final class Screen: MTKView {
    var handle: ((NSEvent) -> Void)?
    var replace: ((URL) -> Void)?
    private func file(_ sender: NSDraggingInfo) -> URL? {
        guard replace != nil, let files = sender.draggingPasteboard.readObjects(
            forClasses: [NSURL.self], options: [.urlReadingFileURLsOnly: true]) as? [URL],
            files.count == 1 else { return nil }
        return files.first
    }

    override func draggingEntered(_ sender: NSDraggingInfo) -> NSDragOperation {
        file(sender) == nil ? [] : .copy
    }

    override func performDragOperation(_ sender: NSDraggingInfo) -> Bool {
        guard let url = file(sender) else { return false }
        replace?(url)
        return true
    }

    override var acceptsFirstResponder: Bool { true }
    override func keyDown(with event: NSEvent) { handle?(event) }
}

@MainActor
private final class Player: NSObject, MTKViewDelegate, NSWindowDelegate {
    let gpu: MTLDevice
    let queue: MTLCommandQueue
    let state: MTLRenderPipelineState
    let cache: CVMetalTextureCache
    var stream: FrameStream?
    var lastPlanar: PlanarFrame?
    var currentFile: URL
    var seekTarget = 0.0
    var paused = false
    var soundTask: Task<Void, Never>?
    var soundStatus = "off"
    var preparingSound = false
    var soundStarted = false
    var soundWait = 0.0
    var lastSoundTime = -1.0
    var soundSamples = 0
    var syncErrors = [Double]()
    var warmSubmitted = 0, warmCompleted = 0, warmReturned = 0
    var warmWaitMs = 0.0
    var observedDuration: Double?
    var durationTask: Task<Void, Never>?
    var soundAdvanced = false
    var warmConfirmed = false, warmTimedOut = false, warmFinished = false
    var output: AVPlayerItemVideoOutput
    var progress: NSSlider?
    var loadTask: Task<Void, Never>?
    var inspecting = false
    var lastUpdate = 0.0
    var previousCount = 0
    var replacements = 0
    var seeks = 0
    let player: AVPlayer
    let screen: Screen
    let window: NSWindow
    let options: Options
    var looping = false
    var ended = false
    var stopping = false
    var failed = false
    var last: CVPixelBuffer?
    var resized = false
    var submitted = 0, completed = 0, busy = 0, redraws = 0
    var surfaces = Set<IOSurfaceID>()
    // Track presentation separately from GPU completion. A resize can present
    // the same source twice and callbacks may arrive out of order.
    struct Frame {
        let number: Int
        let source: Double?
        let redraw: Bool
        let pulled: Double
        let presented: Double
    }
    var frames = [Frame]()
    var currentSource: Double?
    var pulled = 0.0
    var confirmed = 0
    // Keep only scalar identifiers. Retaining drawables here could exhaust
    // the layer's drawable pool and change the phenomenon under test.
    var pending = [Int: Double]()
    var invalidTimes = [Int]()
    var callbackCount = 0
    var afterStopPresentations = 0
    var afterStopDeliveries = 0
    var handlerDelayMs = [Double]()
    var mainQueueDelayMs = [Double]()
    var firstConfirmed = false
    var mostRecentConfirmed = 0
    var confirmedAtStop = 0
    var confirmedAfter500ms = 0
    var stopTime = 0.0
    var reported = false
    var ticks = 0, polls = 0, freshTicks = 0, nilCopies = 0
    var peakInFlight = 0
    var inputBytes: UInt64 = 0
    var gpuTimes = [Double]()
    var sourceIntervals = [Double]()
    var lastSourceTime: Double?
    var repeatedPTS = 0, missedDrawable = 0
    var formats = Set<String>()
    var start = CACurrentMediaTime()

    static func makeOutput(_ ten: Bool) -> AVPlayerItemVideoOutput {
        let format = ten ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange :
                                   kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
        let source = AVPlayerItemVideoOutput(pixelBufferAttributes: [
            kCVPixelBufferPixelFormatTypeKey as String: format,
            kCVPixelBufferMetalCompatibilityKey as String: true,
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()
        ])
        source.suppressesPlayerRendering = true
        return source
    }

    private var codeCheck: MTLComputePipelineState?
    private var verifiedCodes = 0

    // Trace only. Use the actual Metal views before drawing the first frame.
    private func checkPlanes(_ frame: PlanarFrame, _ pipeline: MTLComputePipelineState) throws {
        guard let command = queue.makeCommandBuffer() else { throw Failure.command }
        try frame.upload(command)
        var results = [MTLBuffer]()
        var scale: Float = frame.bits == 10 ? 65535 : 255
        for texture in frame.slot.textures {
            guard let out = gpu.makeBuffer(length: texture.width * texture.height * 2, options: .storageModeShared),
                  let e = command.makeComputeCommandEncoder() else { throw Failure.command }
            e.setComputePipelineState(pipeline)
            e.setTexture(texture, index: 0)
            e.setBuffer(out, offset: 0, index: 0)
            e.setBytes(&scale, length: 4, index: 1)
            e.dispatchThreadgroups(MTLSize(width: (texture.width+7)/8, height: (texture.height+7)/8, depth: 1),
                                   threadsPerThreadgroup: MTLSize(width: 8, height: 8, depth: 1))
            e.endEncoding()
            results.append(out)
        }
        command.commit()
        command.waitUntilCompleted()
        guard command.status == .completed else { throw Failure.command }
        for (i, out) in results.enumerated() {
            let texture = frame.slot.textures[i]
            let codes = out.contents().assumingMemoryBound(to: UInt16.self)
            for y in 0..<texture.height {
                let row = frame.slot.staging[i].contents().advanced(by: y * frame.slot.strides[i])
                for x in 0..<texture.width {
                    let expected = frame.bits == 10 ? row.load(fromByteOffset: x*2, as: UInt16.self)
                                                    : UInt16(row.load(fromByteOffset: x, as: UInt8.self))
                    guard expected == codes[y*texture.width+x] else {
                        fputs("Metal plane mismatch at \(i) \(x) \(y)\n", stderr)
                        throw Failure.planes
                    }
                }
            }
            verifiedCodes += texture.width * texture.height
        }
    }

    init(_ options: Options, _ url: URL) throws {
        self.options = options
        currentFile = url
        let devices = MTLCopyAllDevices().filter { options.id == nil || options.id == $0.registryID }
        guard devices.count == 1, let device = devices.first, let q = device.makeCommandQueue()
        else { throw Failure.gpu }
        gpu = device
        if options.stream {
            stream = FrameStream(options: options, input: options.url, seek: 0, device: device)
        }
        queue = q
        let settings = MTLCompileOptions()
        settings.languageVersion = .version2_3
        let library: MTLLibrary
        if let url = options.libraryURL {
            library = try device.makeLibrary(URL: url)
        } else {
            library = try device.makeLibrary(source: shader + (options.planar ? "\n" + planarShader : ""), options: settings)
        }
        if options.trace && options.planar {
            guard let kernel = library.makeFunction(name: "checkCodes") else { throw Failure.planes }
            codeCheck = try device.makeComputePipelineState(function: kernel)
        }
        let pipeline = MTLRenderPipelineDescriptor()
        pipeline.vertexFunction = library.makeFunction(name: "triangle")
        pipeline.fragmentFunction = library.makeFunction(name: options.planar ? "nativePlanes" : "video")
        pipeline.colorAttachments[0].pixelFormat = .bgra8Unorm
        state = try device.makeRenderPipelineState(descriptor: pipeline)
        var created: CVMetalTextureCache?
        guard CVMetalTextureCacheCreate(nil, nil, device, nil, &created) == kCVReturnSuccess,
              let created else { throw Failure.cache }
        cache = created
        let source = Self.makeOutput(options.ten)
        output = source
        let item = options.stream ? nil : AVPlayerItem(url: url)
        item?.add(source)
        if let item { player = AVPlayer(playerItem: item) } else { player = AVPlayer() }
        let rect = NSRect(x: 0, y: 0, width: 960, height: 540)
        screen = Screen(frame: rect, device: device)
        window = NSWindow(contentRect: rect, styleMask: [.titled, .resizable, .miniaturizable, .closable],
                          backing: .buffered, defer: false)
        super.init()
        screen.colorPixelFormat = .bgra8Unorm
        screen.clearColor = MTLClearColorMake(0, 0, 0, 1)
        screen.preferredFramesPerSecond = 60
        screen.delegate = self
        screen.handle = { [weak self] in self?.key($0) }
        if (!options.stream || options.integrated) && options.smoke == nil {
            screen.registerForDraggedTypes([.fileURL])
            screen.replace = { [weak self] in self?.load($0) }
            let slider = NSSlider(value: 0, minValue: 0, maxValue: 1, target: self, action: #selector(scrub(_:)))
            slider.isContinuous = false
            slider.isEnabled = false
            slider.frame = NSRect(x: 12, y: 8, width: rect.width - 24, height: 20)
            slider.autoresizingMask = [.width, .maxYMargin]
            screen.addSubview(slider)
            progress = slider
        }
        window.contentView = screen
        window.delegate = self
        window.isReleasedWhenClosed = false
        window.collectionBehavior = .fullScreenPrimary
        title(url)
        window.center()
        window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(screen)
        NSApp.activate(ignoringOtherApps: true)
        start = CACurrentMediaTime()
        if let stream {
            if !options.integrated { window.title = "XePlayer · Video only · Space  F  I  Q" }
            if options.halfSpeed { player.defaultRate = 0.5 }
            stream.start()
            readDuration(url)
            prepareSound(url, startAt: 0)
        } else if let item {
            observe(item)
            if options.halfSpeed { player.defaultRate = 0.5 }
            player.play()
        }
        if let duration = options.smoke {
            DispatchQueue.main.asyncAfter(deadline: .now() + duration) { [weak self] in self?.stop() }
        }
    }

    func title(_ url: URL) {
        window.title = "XePlayer · \(url.lastPathComponent) · Space  ← →  ↑ ↓  M  F  L  I  O  Q"
    }

    func observe(_ item: AVPlayerItem) {
        let notifications = NotificationCenter.default
        notifications.addObserver(self, selector: #selector(playbackEvent(_:)), name: .AVPlayerItemDidPlayToEndTime, object: item)
        notifications.addObserver(self, selector: #selector(playbackEvent(_:)), name: .AVPlayerItemFailedToPlayToEndTime, object: item)
    }

    // Only an audio track enters AVPlayer. Suppressing rendering alone
    // wouldn't guarantee that AVFoundation avoids a second video decode.
    func prepareSound(_ url: URL, startAt target: Double) {
        guard let stream, options.audio, options.integrated else { return }
        let sidecar = replacements == 0 ? options.soundtrack : nil
        preparingSound = true
        soundStatus = "preparing"
        soundTask = Task { [weak self, weak stream] in
            do {
                let source = sidecar ?? url
                guard try source.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile == true else {
                    throw Failure.input
                }
                let asset = AVURLAsset(url: source)
                guard try await asset.load(.hasProtectedContent) == false,
                      let audio = try await asset.loadTracks(withMediaType: .audio).first else {
                    throw Failure.input
                }
                let range = try await audio.load(.timeRange)
                var origin = CMTime.zero
                if sidecar == nil {
                    guard let video = try await asset.loadTracks(withMediaType: .video).first else {
                        throw Failure.input
                    }
                    let videoRange = try await video.load(.timeRange)
                    origin = videoRange.start
                }
                guard origin.isNumeric, range.start.isNumeric, range.end.isNumeric else { throw Failure.input }
                let begin = CMTimeMaximum(range.start, origin)
                let length = CMTimeSubtract(range.end, begin)
                let offset = CMTimeSubtract(begin, origin)
                guard length.seconds > 0, target < length.seconds + offset.seconds else { throw Failure.input }
                let composition = AVMutableComposition()
                guard let track = composition.addMutableTrack(withMediaType: .audio,
                    preferredTrackID: kCMPersistentTrackID_Invalid) else { throw Failure.input }
                try track.insertTimeRange(CMTimeRange(start: begin, duration: length), of: audio, at: offset)
                guard !Task.isCancelled, let self, let stream, self.stream === stream, !self.stopping else { return }
                let item = AVPlayerItem(asset: composition)
                self.player.replaceCurrentItem(with: item)
                self.observe(item)
                self.soundStatus = sidecar == nil ? "embedded" : "sidecar"
                if target > 0 {
                    let ok = await self.player.seek(to: CMTime(seconds: target, preferredTimescale: 60000),
                                                    toleranceBefore: .zero, toleranceAfter: .zero)
                    guard !Task.isCancelled, self.stream === stream, !self.stopping else { return }
                    if !ok { throw Failure.input }
                }
                self.preparingSound = false
            } catch {
                guard !Task.isCancelled, let self, let stream, self.stream === stream, !self.stopping else { return }
                self.detachSound("unavailable")
            }
        }
    }

    func detachSound(_ reason: String) {
        soundTask?.cancel()
        soundTask = nil
        preparingSound = false
        soundStarted = false
        soundWait = 0
        lastSoundTime = -1
        player.pause()
        NotificationCenter.default.removeObserver(self)
        player.currentItem?.cancelPendingSeeks()
        player.replaceCurrentItem(with: nil)
        soundStatus = reason
        if reason != "ended" && reason != "off" {
            window.subtitle = "Audio \(reason) · video only"
        }
    }

    func startIntegrated(_ url: URL, at target: Double) {
        stream?.cancel()
        detachSound("off")
        // Do not carry a calibrated codec or allocator to a different input.
        // Direct dav1d is sequential. Seek uses the FFmpeg path and the
        // same three-texture shader, so no pipeline switch is needed.
        var chosen = options
        if replacements > 0 || (options.av1Loan && target > 0) {
            chosen.borrowed = false
            chosen.av1Loan = false
            chosen.nativeVP9 = false
        }
        let replacement = FrameStream(options: chosen, input: url, seek: target, device: gpu)
        stream = replacement
        if url != currentFile { readDuration(url) }
        currentFile = url
        currentSource = nil
        last = nil
        lastPlanar = nil
        lastSourceTime = nil
        ended = false
        seekTarget = target
        replacement.start()
        prepareSound(url, startAt: target)
    }

    var playhead: Double {
        stream == nil ? player.currentTime().seconds : currentSource ?? seekTarget
    }

    func readDuration(_ url: URL) {
        guard options.integrated, options.smoke == nil else { return }
        durationTask?.cancel()
        observedDuration = nil
        durationTask = Task { [weak self] in
            let asset = AVURLAsset(url: url)
            guard let time = try? await asset.load(.duration), time.seconds.isFinite, time.seconds > 0,
                  !Task.isCancelled else { return }
            self?.observedDuration = time.seconds
        }
    }

    var movieDuration: Double? {
        stream == nil ? player.currentItem?.duration.seconds : stream?.duration ?? observedDuration
    }

    func togglePlayback() {
        if ended { restart(); return }
        guard let stream else {
            if player.rate == 0 { player.play() } else { player.pause() }
            return
        }
        paused.toggle()
        stream.togglePause()
        if paused { player.pause(); soundWait = 0 }
        else if soundStarted { soundWait = 0; player.play() }
    }

    // This drawable is a black clear, never source frame 1. Wait for a
    // callback or a bounded interval before starting the media clock.
    func waitingForDisplay() -> Bool {
        guard options.warmup, stream != nil, !warmFinished else { return false }
        if CACurrentMediaTime() - start >= 0.5 {
            warmFinished = true
            warmTimedOut = true
            warmWaitMs = (CACurrentMediaTime() - start) * 1000
            return false
        }
        guard warmSubmitted == warmReturned, warmSubmitted == warmCompleted,
              let pass = screen.currentRenderPassDescriptor, let drawable = screen.currentDrawable,
              let command = queue.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { return true }
        encoder.endEncoding()
        warmSubmitted += 1
        drawable.addPresentedHandler { [weak self] d in
            let timestamp = d.presentedTime
            DispatchQueue.main.async {
                guard let self else { return }
                self.warmConfirmed = timestamp.isFinite && timestamp > 0
                self.warmReturned += 1
                self.warmFinished = self.warmConfirmed || self.warmReturned == 3
                self.warmWaitMs = (CACurrentMediaTime() - self.start) * 1000
            }
        }
        command.addCompletedHandler { [weak self] command in
            let ok = command.status == .completed
            DispatchQueue.main.async {
                self?.warmCompleted += 1
                if !ok { self?.failed = true; self?.stop() }
            }
        }
        command.present(drawable)
        command.commit()
        return true
    }

    func load(_ url: URL) {
        guard !stopping, options.smoke == nil else { return }
        loadTask?.cancel()
        if options.integrated {
            guard (try? url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true else {
                window.subtitle = "Not a local file"
                return
            }
            replacements += 1
            paused = false
            title(url)
            window.subtitle = ""
            startIntegrated(url, at: 0)
            return
        }
        guard stream == nil else { return }
        loadTask = Task { [weak self] in
            do {
                let asset = try await clearMovie(url)
                guard !Task.isCancelled, let self, !self.stopping else { return }
                let item = AVPlayerItem(asset: asset)
                let source = Self.makeOutput(self.options.ten)
                item.add(source)
                self.player.pause()
                NotificationCenter.default.removeObserver(self)
                self.player.currentItem?.cancelPendingSeeks()
                self.player.replaceCurrentItem(with: item)
                self.output = source
                self.observe(item)
                self.replacements += 1
                self.ended = false
                self.last = nil
                self.lastSourceTime = nil
                self.title(url)
                self.window.subtitle = ""
                self.player.play()
            } catch {
                if !Task.isCancelled { self?.window.subtitle = "Cannot open this file" }
            }
        }
    }

    func seek(_ seconds: Double) {
        guard !stopping, seconds.isFinite else { return }
        if options.integrated {
            let target = min(max(0, seconds), max(0, (movieDuration ?? .infinity) - 0.1))
            seeks += 1
            startIntegrated(currentFile, at: target)
            if paused { stream?.togglePause() }
            return
        }
        guard let duration = movieDuration, duration.isFinite, duration > 0 else { return }
        ended = false
        lastSourceTime = nil
        seeks += 1
        player.seek(to: CMTime(seconds: min(duration, max(0, seconds)), preferredTimescale: 600),
                    toleranceBefore: .zero, toleranceAfter: .zero)
    }

    @objc func scrub(_ slider: NSSlider) {
        if let duration = movieDuration { seek(slider.doubleValue * duration) }
        window.makeFirstResponder(screen)
    }

    func updateControls() {
        guard inspecting || progress != nil else { return }
        let now = CACurrentMediaTime()
        guard now - lastUpdate >= 0.5 else { return }
        if let slider = progress, slider.cell?.isHighlighted != true {
            let t = playhead
            let duration = movieDuration ?? 0
            slider.isEnabled = duration.isFinite && duration > 0 && t.isFinite
            slider.doubleValue = slider.isEnabled ? t / duration : 0
        }
        if inspecting && lastUpdate > 0 {
            let fps = Double(confirmed - previousCount) / (now - lastUpdate)
            let ms = gpuTimes.last.map { String(format: "%.2f ms", $0) } ?? "n/a"
            window.subtitle = "\(gpu.name) · \(String(format: "%.1f", fps)) presented/s · GPU \(ms) · \(busy) busy ticks · \(surfaces.count) surfaces"
        }
        previousCount = confirmed
        lastUpdate = now
    }

    // Item notifications may arrive off the main thread or after replacement.
    @objc nonisolated func playbackEvent(_ note: Notification) {
        guard let item = note.object as? AVPlayerItem else { return }
        let didFail = note.name == .AVPlayerItemFailedToPlayToEndTime
        DispatchQueue.main.async { [weak self] in
            guard let self, !self.stopping, self.player.currentItem === item else { return }
            if self.options.integrated {
                self.detachSound(didFail ? "failed" : "ended")
                return
            }
            if didFail { self.error(); return }
            self.ended = true
            if self.looping { self.restart() }
        }
    }
    func error() {
        fputs("AVPlayer item failed: \(String(describing: player.currentItem?.error))\n", stderr)
        failed = true
        stop()
    }
    func restart() {
        ended = false
        paused = false
        seek(0)
        if !options.integrated { player.play() }
    }
    func key(_ event: NSEvent) {
        guard !stopping else { return }
        switch event.keyCode {
        case 123, 124:
            guard stream == nil || options.integrated else { return }
            let seconds = playhead + (event.keyCode == 123 ? -5 : 5)
            seek(seconds)
        case 125, 126:
            guard stream == nil || options.integrated else { return }
            player.volume = min(1, max(0, player.volume + (event.keyCode == 125 ? -0.05 : 0.05)))
            player.isMuted = false
        case 53: stop()
        default:
            switch event.charactersIgnoringModifiers?.lowercased() {
            case " ": togglePlayback()
            case "f": window.toggleFullScreen(nil)
            case "l":
                guard stream == nil || options.integrated else { return }
                looping.toggle()
                window.subtitle = looping ? "Loop" : ""
                if looping && ended { restart() }
            case "o":
                guard stream == nil || options.integrated, options.smoke == nil else { return }
                let panel = NSOpenPanel()
                panel.allowedContentTypes = [.movie] + ["webm", "mkv", "ivf"].compactMap { UTType(filenameExtension: $0) }
                if panel.runModal() == .OK, let url = panel.url { load(url) }
            case "m":
                if stream == nil || options.integrated { player.isMuted.toggle() }
            case "i":
                inspecting.toggle()
                lastUpdate = 0
                window.subtitle = looping ? "Loop" : ""
            case "q": stop()
            default: break
            }
        }
    }
    func windowWillClose(_ notification: Notification) { stop() }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { resized = true }
    func draw(in view: MTKView) {
        guard !stopping else { return }
        if waitingForDisplay() { return }
        if player.currentItem?.status == .failed {
            if options.integrated { detachSound("failed") } else { error(); return }
        }
        // Leave frames in AVFoundation when saturated. Pull the current PTS
        // on the next tick instead of building a queue of stale pictures.
        updateControls()
        ticks += 1
        guard submitted - completed < 2 else { busy += 1; return }
        polls += 1
        let pullStart = CACurrentMediaTime()
        var displayTime = CMTime.invalid
        var nextImage: CVPixelBuffer?
        var nextPlanar: PlanarFrame?
        if let stream {
            do {
                var clock: Double?
                if !ended && !paused && (preparingSound || player.currentItem != nil) {
                    guard soundStarted || stream.isPrimed else { return }
                    let t = player.currentTime().seconds
                    if soundStarted && t.isFinite && lastSoundTime >= 0 && t > lastSoundTime {
                        soundAdvanced = true
                    }
                    if soundWait == 0 || (t.isFinite && t > lastSoundTime) {
                        soundWait = pullStart
                        if t.isFinite { lastSoundTime = t }
                    }
                    if pullStart - soundWait > 5 {
                        detachSound("stalled")
                    } else {
                        guard !preparingSound, player.currentItem?.status == .readyToPlay,
                              t.isFinite else { return }
                        if !soundStarted { player.play(); soundStarted = true }
                        clock = t
                        soundSamples += 1
                    }
                }
                if !ended && (!paused || (last == nil && lastPlanar == nil)) {
                    let (frame, endOfInput) = try stream.next(audioTime: clock)
                    if endOfInput && (!resized || (last == nil && lastPlanar == nil)) {
                        if !options.integrated || options.smoke != nil { stop(); return }
                        player.pause()
                        ended = true
                        if looping { restart() }
                        return
                    }
                    if let frame {
                        nextPlanar = frame.planar
                        nextImage = frame.image
                        displayTime = CMTime(seconds: frame.pts, preferredTimescale: 1000000)
                        if let clock, syncErrors.count < 65536 {
                            syncErrors.append(abs(frame.pts - clock) * 1000)
                        }
                    }
                }
            } catch {
                if options.integrated && options.smoke == nil {
                    detachSound("off")
                    stream.cancel()
                    ended = true
                    looping = false
                    window.subtitle = "Decode failed · O to open another file"
                } else {
                    failed = true
                    stop()
                }
                return
            }
        } else {
            let pts = output.itemTime(forHostTime: pullStart)
            if output.hasNewPixelBuffer(forItemTime: pts) {
                nextImage = output.copyPixelBuffer(forItemTime: pts, itemTimeForDisplay: &displayTime)
                if nextImage == nil { nilCopies += 1; return }
            }
        }
        let fresh = nextImage != nil || nextPlanar != nil
        if fresh {
            freshTicks += 1
            pulled = pullStart
            currentSource = displayTime.isNumeric ? displayTime.seconds : nil
            if displayTime.isNumeric {
                let current = displayTime.seconds
                if let previous = lastSourceTime {
                    if current == previous { repeatedPTS += 1 }
                    if current > previous && sourceIntervals.count < 65536 {
                        sourceIntervals.append((current - previous) * 1000)
                    }
                }
                lastSourceTime = current
            }
            last = nextImage
            lastPlanar = nextPlanar
        }
        guard last != nil || lastPlanar != nil, fresh || resized else { return }
        do {
            try present(last, planar: lastPlanar, redraw: !fresh)
        } catch {
            fputs("Render error: \(error)\n", stderr)
            failed = true
            stop()
        }
    }

    private func present(_ image: CVPixelBuffer?, planar: PlanarFrame?, redraw: Bool) throws {
        guard (image != nil) != (planar != nil), (planar != nil) == options.planar else { throw Failure.planes }
        let format = image.map { CVPixelBufferGetPixelFormatType($0) } ?? 0
        let ten = planar?.bits == 10 || format == kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange ||
                  format == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
        let full = format == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange ||
                   format == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
        let w = planar?.width ?? image.map { CVPixelBufferGetWidth($0) } ?? 0
        let h = planar?.height ?? image.map { CVPixelBufferGetHeight($0) } ?? 0
        if let image {
            guard ten || full || format == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                  w > 0, h > 0, CVPixelBufferGetPlaneCount(image) == 2,
                  CVPixelBufferGetIOSurface(image) != nil else { throw Failure.planes }
        }
        func plane(_ i: Int, _ pixel: MTLPixelFormat) throws -> (CVMetalTexture, MTLTexture) {
            var ref: CVMetalTexture?
            let width = i == 0 ? w : (w + 1) / 2, height = i == 0 ? h : (h + 1) / 2
            guard let image, CVPixelBufferGetWidthOfPlane(image, i) == width,
                  CVPixelBufferGetHeightOfPlane(image, i) == height,
                  CVMetalTextureCacheCreateTextureFromImage(nil, cache, image, nil, pixel,
                       width, height, i, &ref) == kCVReturnSuccess,
                  let ref, let texture = CVMetalTextureGetTexture(ref) else { throw Failure.planes }
            return (ref, texture)
        }
        var wrapped = [(CVMetalTexture,MTLTexture)]()
        if image != nil {
            wrapped = [try plane(0, ten ? .r16Unorm : .r8Unorm), try plane(1, ten ? .rg16Unorm : .rg8Unorm)]
        }
        if let planar, let codeCheck, verifiedCodes == 0 { try checkPlanes(planar, codeCheck) }
        let textures = planar?.slot.textures ?? wrapped.map { $0.1 }
        func matches(_ key: CFString, _ expected: CFString) -> Bool {
            guard let image, let value = CVBufferGetAttachment(image, key, nil)?.takeUnretainedValue() else { return false }
            return CFEqual(value, expected)
        }
        let matrix = kCVImageBufferYCbCrMatrixKey
        let sd = planar?.matrix == 601 || matches(matrix, kCVImageBufferYCbCrMatrix_ITU_R_601_4)
        let wide = planar?.matrix == 2020 || matches(matrix, kCVImageBufferYCbCrMatrix_ITU_R_2020)
        let hd = planar?.matrix == 709 || matches(matrix, kCVImageBufferYCbCrMatrix_ITU_R_709_2)
        let siting = kCVImageBufferChromaLocationTopFieldKey
        let topLeft = matches(siting, kCVImageBufferChromaLocation_TopLeft)
        let left = matches(siting, kCVImageBufferChromaLocation_Left) || topLeft
        // P010 codes occupy bits 6...15. Work in code values before normalizing.
        let scale: Float = ten ? (planar == nil ? 65535.0 / 64.0 : 65535.0) : 255
        let step: Float = ten ? 4 : 1
        let limit: Float = ten ? 1023 : 255
        let params: [SIMD4<Float>] = [
            SIMD4(scale, full ? 0 : 16*step, full ? limit : 219*step, 128*step),
            SIMD4(sd ? 0.299 : wide ? 0.2627 : 0.2126, sd ? 0.114 : wide ? 0.0593 : 0.0722,
                  left ? 0.5/Float(w) : 0, topLeft ? 0.5/Float(h) : 0),
            SIMD4(full ? limit : 224*step, 0, 0, 0)
        ]
        guard let pass = screen.currentRenderPassDescriptor, let drawable = screen.currentDrawable
        else { missedDrawable += 1; resized = true; return }
        guard let command = queue.makeCommandBuffer() else { throw Failure.command }
        try planar?.upload(command)
        guard let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { throw Failure.command }
        let dx = Double(drawable.texture.width), dy = Double(drawable.texture.height)
        let fit = min(dx/Double(w), dy/Double(h))
        let width = fit*Double(w), height = fit*Double(h)
        encoder.setViewport(MTLViewport(originX: max(0, (dx-width)/2), originY: max(0, (dy-height)/2),
                                        width: width, height: height, znear: 0, zfar: 1))
        encoder.setRenderPipelineState(state)
        for (index, texture) in textures.enumerated() { encoder.setFragmentTexture(texture, index: index) }
        params.withUnsafeBytes { bytes in
            encoder.setFragmentBytes(bytes.baseAddress!, length: bytes.count, index: 0)
        }
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
        let label = sd ? "601" : wide ? "2020" : hd ? "709" : "assumed709"
        formats.insert("\(w)x\(h)/\(format)/\(label) -> \(Int(dx))x\(Int(dy))")
        if let image, let surface = CVPixelBufferGetIOSurface(image), surfaces.count < 65536 { surfaces.insert(IOSurfaceGetID(surface.takeUnretainedValue())) }
        if redraw { redraws += 1 }
        submitted += 1
        peakInFlight = max(peakInFlight, submitted - completed)
        inputBytes += UInt64(image.map { CVPixelBufferGetDataSize($0) } ?? (w*h*3/2 * (ten ? 2 : 1)))
        let number = submitted, source = currentSource, pullTime = pulled
        resized = false
        if number <= 65536 { pending[number] = source ?? -1 }
        drawable.addPresentedHandler { [weak self] d in
            let delivered = CACurrentMediaTime()
            let timestamp = d.presentedTime
            DispatchQueue.main.async {
                guard let self else { return }
                self.callbackCount += 1
                self.pending.removeValue(forKey: number)
                guard timestamp.isFinite, timestamp > 0 else {
                    if self.invalidTimes.count < 65536 { self.invalidTimes.append(number) }
                    self.finishIfReady()
                    return
                }
                if number == 1 { self.firstConfirmed = true }
                self.mostRecentConfirmed = max(self.mostRecentConfirmed, number)
                let observed = CACurrentMediaTime()
                if self.stopping {
                    if timestamp >= self.stopTime { self.afterStopPresentations += 1 }
                    if delivered >= self.stopTime { self.afterStopDeliveries += 1 }
                    if observed - self.stopTime > 0.5 { self.confirmedAfter500ms += 1 }
                }
                if self.options.trace && self.mainQueueDelayMs.count < 65536 {
                    if delivered >= timestamp { self.handlerDelayMs.append((delivered - timestamp) * 1000) }
                    self.mainQueueDelayMs.append((observed - delivered) * 1000)
                }
                self.confirmed += 1
                if self.frames.count < 65536 {
                    self.frames.append(Frame(number: number, source: source, redraw: redraw,
                                             pulled: pullTime, presented: timestamp))
                }
                self.finishIfReady()
            }
        }
        command.addCompletedHandler { [weak self, wrapped, planar] result in
            withExtendedLifetime((image, wrapped, planar)) {}
            let ok = result.status == .completed
            let elapsed = (result.gpuEndTime - result.gpuStartTime) * 1000
            DispatchQueue.main.async {
                guard let self else { return }
                self.completed += 1
                if !ok { self.failed = true; self.stop() }
                if elapsed.isFinite && elapsed > 0 && self.gpuTimes.count < 65536 {
                    self.gpuTimes.append(elapsed)
                }
                self.finishIfReady()
            }
        }
        command.present(drawable)
        command.commit()
    }

    func stop() {
        guard !stopping else { return }
        stopping = true
        stopTime = CACurrentMediaTime()
        confirmedAtStop = confirmed
        loadTask?.cancel()
        soundTask?.cancel()
        durationTask?.cancel()
        lastPlanar = nil
        stream?.cancel()
        screen.isPaused = true
        player.pause()
        NotificationCenter.default.removeObserver(self)
        last = nil
        // Keep the main run loop servicing callbacks. Drain GPU completions
        // and presentation handlers independently, with a hard observation cap.
        DispatchQueue.main.asyncAfter(deadline: .now() + 2) { self.finishIfReady(timeout: true) }
        finishIfReady()
    }

    func finishIfReady(timeout: Bool = false) {
        guard stopping, !reported,
              timeout || (completed == submitted && callbackCount == submitted) else { return }
        reported = true
        let duration = stopTime - start
        let drainMs = (CACurrentMediaTime() - stopTime) * 1000
        let ordered = frames.sorted { $0.presented < $1.presented }
        let sorted = ordered.map { $0.presented }
        let fresh = ordered.filter { !$0.redraw && $0.source != nil }
        let unique = Set(fresh.compactMap { $0.source })
        let latency = fresh.filter { $0.presented >= $0.pulled }.map { ($0.presented - $0.pulled) * 1000 }
        if options.trace {
            print("frame,pts_s,redraw,pull_s,present_s")
            for f in ordered {
                let pts = f.source.map { String($0) } ?? ""
                print("\(f.number),\(pts),\(f.redraw),\(f.pulled-start),\(f.presented-start)")
            }
        }
        let intervals = zip(sorted.dropFirst(), sorted).map { ($0.0 - $0.1) * 1000 }
        func quantiles(_ values: [Double]) -> [String: Double] {
            let v = values.sorted()
            if v.isEmpty { return [:] }
            return ["p50": v[(v.count-1)/2], "p95": v[(95*v.count-1)/100], "p99": v[(99*v.count-1)/100]]
        }
        let streamStats = stream?.report()
        let inputOK = streamStats == nil || (streamStats?["cleanEnd"] as? Bool == true &&
                                               streamStats?["pending"] as? Int == 0 &&
                                               streamStats?["invalid"] as? Bool == false)
        let audioOK = !options.integrated || !options.audio || options.smoke == nil ||
                      (soundAdvanced && ["sidecar", "embedded", "ended"].contains(soundStatus))
        let single = options.hardware && options.limit == 1
        let observed = single ? (submitted - redraws == 1 && unique.count == 1) :
            (submitted - redraws >= 2 && unique.count >= 2 && intervals.contains { $0 > 0 })
        let smokePassed = inputOK && audioOK && !failed && submitted == completed && observed
        var summary: [String: Any] = [
            "ticks": ticks, "polls": polls, "freshTicks": freshTicks, "nilCopies": nilCopies,
            "halfSpeed": options.halfSpeed,
            "shader": options.libraryURL == nil ? "runtime" : "metallib",
            "gpu": gpu.name, "registryID": String(gpu.registryID, radix: 16), "decoder": "unknown",
            "elapsedSeconds": duration, "submitted": submitted, "completedCallbacks": completed,
            "positivePresentationTimes": confirmed, "unconfirmed": submitted - confirmed,
            "distinctFreshPTS": unique.count, "pullToPresentMs": quantiles(latency),
            "peakInFlight": peakInFlight, "submittedInputBackingBytes": inputBytes,
            "presentationSamplesTruncated": confirmed > frames.count, "redraws": redraws, "busyTicks": busy,
            "uniqueSurfaceIDs": surfaces.count, "formats": formats.sorted(), "appBlits": options.heap ? 3 * submitted : 0,
            "presentationIntervalMs": quantiles(intervals), "gpuMs": quantiles(gpuTimes),
            "sourceIntervalMs": quantiles(sourceIntervals), "repeatedPTS": repeatedPTS,
            "drawableUnavailable": missedDrawable,
            "intervalsOver60HzBudget": intervals.filter { $0 > 1000.0 / 60 }.count,
            "sampleLimit": 65536, "failed": failed, "smokePassed": smokePassed
        ]
        summary["presentationDrain"] = [
            "timeout": timeout, "elapsedMs": drainMs,
            "positiveHandlersAfterStop": afterStopDeliveries, "presentedAfterStop": afterStopPresentations,
            "handlerDelayMs": quantiles(handlerDelayMs), "mainQueueDelayMs": quantiles(mainQueueDelayMs),
            "confirmedAtStop": confirmedAtStop, "confirmedDuringDrain": confirmed - confirmedAtStop,
            "confirmedAfter500ms": confirmedAfter500ms, "callbacks": callbackCount,
            "missingCallbacks": submitted - callbackCount, "invalidTimestamps": callbackCount - confirmed,
            "invalidTimestampIDs": invalidTimes.sorted(), "missingIDs": pending.keys.sorted(),
            "missingPTS": pending.keys.sorted().compactMap { pending[$0] },
            "firstConfirmed": firstConfirmed, "lastConfirmed": submitted > 0 && mostRecentConfirmed == submitted,
            "idCoverageThrough": min(submitted, 65536)
        ] as [String: Any]
        summary["warmup"] = ["submitted": warmSubmitted, "completed": warmCompleted,
            "returned": warmReturned, "confirmed": warmConfirmed, "timedOut": warmTimedOut,
            "waitMs": warmWaitMs] as [String: Any]
        summary["unifiedMemory"] = gpu.hasUnifiedMemory
        summary["firstFrameCodesVerified"] = verifiedCodes
        summary["verificationBlits"] = options.heap && verifiedCodes > 0 ? 3 : 0
        summary["seeks"] = seeks
        summary["fileChanges"] = replacements
        if let streamStats {
            summary["stream"] = streamStats
            summary["decoder"] = options.hardware ? "VideoToolbox" :
                (options.integrated ? "in-process-software" : "external-raw-pipe")
            if options.hardware { summary["vtRequest"] = options.vtAuto ? "automatic" : "hardware-required" }
            summary["audio"] = soundAdvanced
            summary["audioState"] = soundStatus
            summary["audioClockSamples"] = soundSamples
            summary["absPTSMinusAudioClockAtPullMs"] = quantiles(syncErrors)
        }
        if let data = try? JSONSerialization.data(withJSONObject: summary, options: [.sortedKeys]) {
            print(String(decoding: data, as: UTF8.self))
        }
        exit(failed || (options.smoke != nil && !smokePassed) ? 1 : 0)
    }
}

private func clearMovie(_ url: URL) async throws -> AVURLAsset {
    guard try url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile == true else {
        throw Failure.input
    }
    let asset = AVURLAsset(url: url)
    guard try await asset.load(.hasProtectedContent) == false,
          try await asset.loadTracks(withMediaType: .video).isEmpty == false else { throw Failure.input }
    return asset
}

@MainActor private enum Session { static var active: Player? }
@MainActor private func openPlayer() async {
    do {
        var options = try Options()
        if options.stream {
            if let source = options.url,
               try source.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile != true {
                throw Failure.input
            }
            Session.active = try Player(options, options.url ?? URL(fileURLWithPath: "/dev/null"))
            return
        }
        let url: URL
        if let file = options.url { url = file }
        else {
            let panel = NSOpenPanel()
            panel.allowedContentTypes = [.movie] + ["webm", "mkv", "ivf"].compactMap { UTType(filenameExtension: $0) }
            guard panel.runModal() == .OK, let selected = panel.url else { exit(0) }
            url = selected
        }
        if options.smoke == nil && ["webm", "mkv", "ivf"].contains(url.pathExtension.lowercased()),
           let frameworks = Bundle.main.privateFrameworksURL,
           FileManager.default.fileExists(atPath: frameworks.appendingPathComponent("libXeDecode.dylib").path) {
            options.integrated = true
            options.audio = true
            options.stream = true
            options.url = url
            Session.active = try Player(options, url)
            return
        }
        _ = try await clearMovie(url)
        Session.active = try Player(options, url)
    } catch {
        fputs("XePlayer: \(error). Usage: XePlayer [--gpu HEX] [--smoke SECONDS] [--ten] [--trace] [--half-speed] [--library path] [file | --stream | --integrated file]\n", stderr)
        exit(2)
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.regular)
Task { await openPlayer() }
app.run()
