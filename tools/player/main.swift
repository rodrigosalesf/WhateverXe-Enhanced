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

// WXF1 is a single-producer, video-only pipe. Blocking input stays off the
// display thread. Three queued pictures plus two submitted commands bound
// the working set; a slow consumer makes the decoder block on stdout.
private final class FrameStream {
    struct Picture {
        let pts: Double
        let image: CVPixelBuffer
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

    init(halfSpeed: Bool, verify: Bool) {
        rate = halfSpeed ? 0.5 : 1
        self.verify = verify
    }

    func start() {
        DispatchQueue.global(qos: .userInitiated).async { [self] in
            do { try consume() }
            catch {
                fputs("Invalid or incomplete WXF1 video: \(error)\n", stderr)
                condition.lock()
                broken = true
                condition.unlock()
            }
        }
    }

    func cancel() {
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

    func next() throws -> (Picture?, Bool) {
        condition.lock()
        defer { condition.unlock() }
        if broken { throw Failure.input }
        if queue.isEmpty { return (nil, finished) }
        if pausedAt != nil { return (nil, false) }
        let now = CACurrentMediaTime()
        let start = epoch ?? now
        epoch = start
        let deadline = (now - start) * rate
        var ready: Picture?
        while let first = queue.first, first.pts <= deadline {
            if ready != nil { skipped += 1 }
            ready = queue.removeFirst()
        }
        if ready != nil { condition.signal() }
        return (ready, false)
    }

    func report() -> [String: Any] {
        condition.lock()
        defer { condition.unlock() }
        return ["framesRead": count, "codecID": codecID, "queuePeak": highWater,
                "payloadBytes": bytes, "skippedLate": skipped, "cleanEnd": finished,
                "planeSHA256": checksum, "invalid": broken, "pending": queue.count]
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

    private func consume() throws {
        var pool: CVPixelBufferPool?
        var layout: [Int] = []
        var previous: Int64 = -1
        var hash = SHA256()
        while true {
            condition.lock()
            while queue.count >= 3 && !cancelled { condition.wait() }
            let stop = cancelled
            condition.unlock()
            if stop { return }
            var words = [UInt32](repeating: 0, count: 8)
            try words.withUnsafeMutableBytes { try readExactly($0.baseAddress!, $0.count) }
            // Little endian WXF1 / END1. No native struct packing across processes.
            if words[0] == 0x31444e45 {
                guard previous >= 0, words.dropFirst().allSatisfy({ $0 == 0 }) else { throw Failure.input }
                let hex = verify ? hash.finalize().map { String(format: "%02x", $0) }.joined() : ""
                condition.lock()
                checksum = hex
                finished = true
                condition.unlock()
                return
            }
            let w = Int(words[1]), h = Int(words[2]), bits = Int(words[3])
            let matrix = Int(words[4]), codec = Int(words[5])
            let stamp = Int64(bitPattern: UInt64(words[6]) | (UInt64(words[7]) << 32))
            guard words[0] == 0x31465857, (2...3840).contains(w), (2...2160).contains(h),
                  w % 2 == 0, h % 2 == 0, bits == 8 || bits == 10,
                  [601, 709, 2020].contains(matrix), codec == 1 || codec == 9,
                  stamp > previous, previous >= 0 || stamp == 0 else { throw Failure.input }
            previous = stamp
            let key = [w, h, bits, matrix, codec]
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
            let image: CVPixelBuffer = try autoreleasepool {
                var result: CVPixelBuffer?
                guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &result) == kCVReturnSuccess,
                      let buffer = result, CVPixelBufferGetPlaneCount(buffer) == 2,
                      CVPixelBufferLockBaseAddress(buffer, []) == kCVReturnSuccess else { throw Failure.planes }
                defer { CVPixelBufferUnlockBaseAddress(buffer, []) }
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
                        try readExactly(ptr, size)
                        if verify { hash.update(bufferPointer: UnsafeRawBufferPointer(start: ptr, count: size)) }
                    }
                }
                let tag: CFString = matrix == 601 ? kCVImageBufferYCbCrMatrix_ITU_R_601_4 :
                    (matrix == 2020 ? kCVImageBufferYCbCrMatrix_ITU_R_2020 : kCVImageBufferYCbCrMatrix_ITU_R_709_2)
                CVBufferSetAttachment(buffer, kCVImageBufferYCbCrMatrixKey, tag, .shouldPropagate)
                return buffer
            }
            condition.lock()
            queue.append(Picture(pts: Double(stamp) / 1e6, image: image))
            highWater = max(highWater, queue.count)
            codecID = codec
            count += 1
            bytes += row * h * 3 / 2
            condition.unlock()
        }
    }
}

private struct Options {
    var stream = false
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
        if !stream && smoke != nil && url == nil { throw Failure.arguments }
    }
}

private final class Screen: MTKView {
    var handle: ((NSEvent) -> Void)?
    override var acceptsFirstResponder: Bool { true }
    override func keyDown(with event: NSEvent) { handle?(event) }
}

@MainActor
private final class Player: NSObject, MTKViewDelegate, NSWindowDelegate {
    let gpu: MTLDevice
    let queue: MTLCommandQueue
    let state: MTLRenderPipelineState
    let cache: CVMetalTextureCache
    let stream: FrameStream?
    let output: AVPlayerItemVideoOutput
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
    var ticks = 0, polls = 0, freshTicks = 0, nilCopies = 0
    var peakInFlight = 0
    var inputBytes: UInt64 = 0
    var gpuTimes = [Double]()
    var sourceIntervals = [Double]()
    var lastSourceTime: Double?
    var repeatedPTS = 0, missedDrawable = 0
    var formats = Set<String>()
    var start = CACurrentMediaTime()

    init(_ options: Options, _ url: URL) throws {
        self.options = options
        stream = options.stream ? FrameStream(halfSpeed: options.halfSpeed, verify: options.trace) : nil
        let devices = MTLCopyAllDevices().filter { options.id == nil || options.id == $0.registryID }
        guard devices.count == 1, let device = devices.first, let q = device.makeCommandQueue()
        else { throw Failure.gpu }
        gpu = device
        queue = q
        let settings = MTLCompileOptions()
        settings.languageVersion = .version2_3
        let library: MTLLibrary
        if let url = options.libraryURL {
            library = try device.makeLibrary(URL: url)
        } else {
            library = try device.makeLibrary(source: shader, options: settings)
        }
        let pipeline = MTLRenderPipelineDescriptor()
        pipeline.vertexFunction = library.makeFunction(name: "triangle")
        pipeline.fragmentFunction = library.makeFunction(name: "video")
        pipeline.colorAttachments[0].pixelFormat = .bgra8Unorm
        state = try device.makeRenderPipelineState(descriptor: pipeline)
        var created: CVMetalTextureCache?
        guard CVMetalTextureCacheCreate(nil, nil, device, nil, &created) == kCVReturnSuccess,
              let created else { throw Failure.cache }
        cache = created
        let format = options.ten ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange :
                                   kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
        let source = AVPlayerItemVideoOutput(pixelBufferAttributes: [
            kCVPixelBufferPixelFormatTypeKey as String: format,
            kCVPixelBufferMetalCompatibilityKey as String: true,
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()
        ])
        source.suppressesPlayerRendering = true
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
        window.contentView = screen
        window.delegate = self
        window.isReleasedWhenClosed = false
        window.collectionBehavior = .fullScreenPrimary
        window.title = "XePlayer · \(url.lastPathComponent) · Space  ←  →  F  L  Q"
        window.center()
        window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(screen)
        NSApp.activate(ignoringOtherApps: true)
        start = CACurrentMediaTime()
        if let stream {
            window.title = "XePlayer · CPU → Metal · Video only · Space  F  Q"
            stream.start()
        } else if let item {
            let notifications = NotificationCenter.default
            notifications.addObserver(self, selector: #selector(end), name: .AVPlayerItemDidPlayToEndTime, object: item)
            notifications.addObserver(self, selector: #selector(error), name: .AVPlayerItemFailedToPlayToEndTime, object: item)
            if options.halfSpeed { player.defaultRate = 0.5 }
            player.play()
        }
        if let duration = options.smoke {
            DispatchQueue.main.asyncAfter(deadline: .now() + duration) { [weak self] in self?.stop() }
        }
    }

    @objc func end() {
        ended = true
        if looping { restart() }
    }
    @objc func error() {
        fputs("AVPlayer item failed: \(String(describing: player.currentItem?.error))\n", stderr)
        failed = true
        stop()
    }
    func restart() {
        ended = false
        player.seek(to: .zero)
        player.play()
    }
    func key(_ event: NSEvent) {
        guard !stopping else { return }
        switch event.keyCode {
        case 123, 124:
            guard stream == nil else { return }
            let seconds = player.currentTime().seconds + (event.keyCode == 123 ? -5 : 5)
            guard seconds.isFinite else { return }
            ended = false
            player.seek(to: CMTime(seconds: max(0, seconds), preferredTimescale: 600))
        case 53: stop()
        default:
            switch event.charactersIgnoringModifiers?.lowercased() {
            case " ": if let stream { stream.togglePause() } else if ended { restart() } else if player.rate == 0 { player.play() } else { player.pause() }
            case "f": window.toggleFullScreen(nil)
            case "l":
                guard stream == nil else { return }
                looping.toggle()
                window.subtitle = looping ? "Loop" : ""
                if looping && ended { restart() }
            case "q": stop()
            default: break
            }
        }
    }
    func windowWillClose(_ notification: Notification) { stop() }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { resized = true }
    func draw(in view: MTKView) {
        guard !stopping else { return }
        if player.currentItem?.status == .failed { error(); return }
        // Leave frames in AVFoundation when saturated. Pull the current PTS
        // on the next tick instead of building a queue of stale pictures.
        ticks += 1
        guard submitted - completed < 2 else { busy += 1; return }
        polls += 1
        let pullStart = CACurrentMediaTime()
        var displayTime = CMTime.invalid
        var nextImage: CVPixelBuffer?
        if let stream {
            do {
                let (frame, endOfInput) = try stream.next()
                if endOfInput && !resized { stop(); return }
                if let frame {
                    nextImage = frame.image
                    displayTime = CMTime(seconds: frame.pts, preferredTimescale: 1000000)
                }
            } catch {
                failed = true
                stop()
                return
            }
        } else {
            let pts = output.itemTime(forHostTime: pullStart)
            if output.hasNewPixelBuffer(forItemTime: pts) {
                nextImage = output.copyPixelBuffer(forItemTime: pts, itemTimeForDisplay: &displayTime)
                if nextImage == nil { nilCopies += 1; return }
            }
        }
        let fresh = nextImage != nil
        if let image = nextImage {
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
            last = image
        }
        guard let image = last, fresh || resized else { return }
        do {
            try present(image, redraw: !fresh)
        } catch {
            fputs("Render error: \(error)\n", stderr)
            failed = true
            stop()
        }
    }

    private func present(_ image: CVPixelBuffer, redraw: Bool) throws {
        let format = CVPixelBufferGetPixelFormatType(image)
        let ten = format == kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange ||
                  format == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
        let full = format == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange ||
                   format == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
        let w = CVPixelBufferGetWidth(image), h = CVPixelBufferGetHeight(image)
        guard ten || full || format == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
              w > 0, h > 0, CVPixelBufferGetPlaneCount(image) == 2,
              let surface = CVPixelBufferGetIOSurface(image) else { throw Failure.planes }
        func plane(_ i: Int, _ pixel: MTLPixelFormat) throws -> (CVMetalTexture, MTLTexture) {
            var ref: CVMetalTexture?
            let width = i == 0 ? w : (w + 1) / 2, height = i == 0 ? h : (h + 1) / 2
            guard CVPixelBufferGetWidthOfPlane(image, i) == width,
                  CVPixelBufferGetHeightOfPlane(image, i) == height,
                  CVMetalTextureCacheCreateTextureFromImage(nil, cache, image, nil, pixel,
                       width, height, i, &ref) == kCVReturnSuccess,
                  let ref, let texture = CVMetalTextureGetTexture(ref) else { throw Failure.planes }
            return (ref, texture)
        }
        let y = try plane(0, ten ? .r16Unorm : .r8Unorm)
        let uv = try plane(1, ten ? .rg16Unorm : .rg8Unorm)
        func matches(_ key: CFString, _ expected: CFString) -> Bool {
            guard let value = CVBufferGetAttachment(image, key, nil)?.takeUnretainedValue() else { return false }
            return CFEqual(value, expected)
        }
        let matrix = kCVImageBufferYCbCrMatrixKey
        let sd = matches(matrix, kCVImageBufferYCbCrMatrix_ITU_R_601_4)
        let wide = matches(matrix, kCVImageBufferYCbCrMatrix_ITU_R_2020)
        let hd = matches(matrix, kCVImageBufferYCbCrMatrix_ITU_R_709_2)
        let siting = kCVImageBufferChromaLocationTopFieldKey
        let topLeft = matches(siting, kCVImageBufferChromaLocation_TopLeft)
        let left = matches(siting, kCVImageBufferChromaLocation_Left) || topLeft
        // P010 codes occupy bits 6...15. Work in code values before normalizing.
        let scale: Float = ten ? 65535.0 / 64.0 : 255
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
        guard let command = queue.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { throw Failure.command }
        let dx = Double(drawable.texture.width), dy = Double(drawable.texture.height)
        let fit = min(dx/Double(w), dy/Double(h))
        let width = fit*Double(w), height = fit*Double(h)
        encoder.setViewport(MTLViewport(originX: max(0, (dx-width)/2), originY: max(0, (dy-height)/2),
                                        width: width, height: height, znear: 0, zfar: 1))
        encoder.setRenderPipelineState(state)
        encoder.setFragmentTexture(y.1, index: 0)
        encoder.setFragmentTexture(uv.1, index: 1)
        params.withUnsafeBytes { bytes in
            encoder.setFragmentBytes(bytes.baseAddress!, length: bytes.count, index: 0)
        }
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
        let label = sd ? "601" : wide ? "2020" : hd ? "709" : "assumed709"
        formats.insert("\(w)x\(h)/\(format)/\(label) -> \(Int(dx))x\(Int(dy))")
        if surfaces.count < 65536 { surfaces.insert(IOSurfaceGetID(surface.takeUnretainedValue())) }
        if redraw { redraws += 1 }
        submitted += 1
        peakInFlight = max(peakInFlight, submitted - completed)
        inputBytes += UInt64(CVPixelBufferGetDataSize(image))
        let number = submitted, source = currentSource, pullTime = pulled
        resized = false
        drawable.addPresentedHandler { [weak self] d in
            let timestamp = d.presentedTime
            DispatchQueue.main.async {
                guard let self, timestamp.isFinite, timestamp > 0 else { return }
                self.confirmed += 1
                if self.frames.count < 65536 {
                    self.frames.append(Frame(number: number, source: source, redraw: redraw,
                                             pulled: pullTime, presented: timestamp))
                }
            }
        }
        command.addCompletedHandler { [weak self] result in
            withExtendedLifetime((image, y, uv)) {}
            let ok = result.status == .completed
            let elapsed = (result.gpuEndTime - result.gpuStartTime) * 1000
            DispatchQueue.main.async {
                guard let self else { return }
                self.completed += 1
                if !ok { self.failed = true; self.stop() }
                if elapsed.isFinite && elapsed > 0 && self.gpuTimes.count < 65536 {
                    self.gpuTimes.append(elapsed)
                }
            }
        }
        command.present(drawable)
        command.commit()
    }

    func stop() {
        guard !stopping else { return }
        stopping = true
        stream?.cancel()
        screen.isPaused = true
        player.pause()
        NotificationCenter.default.removeObserver(self)
        last = nil
        let duration = CACurrentMediaTime() - start
        // Allow asynchronous GPU and WindowServer callbacks to finish without
        // blocking the UI. Missing confirmations are visible in the summary.
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
            self.report(duration)
        }
    }
    func report(_ duration: Double) {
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
        let smokePassed = inputOK && !failed && submitted == completed && submitted - redraws >= 2 &&
                          unique.count >= 2 && intervals.contains { $0 > 0 }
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
            "uniqueSurfaceIDs": surfaces.count, "formats": formats.sorted(), "appBlits": 0,
            "presentationIntervalMs": quantiles(intervals), "gpuMs": quantiles(gpuTimes),
            "sourceIntervalMs": quantiles(sourceIntervals), "repeatedPTS": repeatedPTS,
            "drawableUnavailable": missedDrawable,
            "intervalsOver60HzBudget": intervals.filter { $0 > 1000.0 / 60 }.count,
            "sampleLimit": 65536, "failed": failed, "smokePassed": smokePassed
        ]
        if let streamStats {
            summary["stream"] = streamStats
            summary["decoder"] = "external-raw-pipe"
            summary["audio"] = false
        }
        if let data = try? JSONSerialization.data(withJSONObject: summary, options: [.sortedKeys]) {
            print(String(decoding: data, as: UTF8.self))
        }
        exit(failed || (options.smoke != nil && !smokePassed) ? 1 : 0)
    }
}

@MainActor private enum Session { static var active: Player? }
@MainActor private func openPlayer() async {
    do {
        let options = try Options()
        if options.stream {
            Session.active = try Player(options, URL(fileURLWithPath: "/dev/null"))
            return
        }
        let url: URL
        if let file = options.url { url = file }
        else {
            let panel = NSOpenPanel()
            panel.allowedContentTypes = [.movie]
            guard panel.runModal() == .OK, let selected = panel.url else { exit(0) }
            url = selected
        }
        guard try url.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile == true else {
            throw Failure.input
        }
        let asset = AVURLAsset(url: url)
        guard try await asset.load(.hasProtectedContent) == false,
              try await asset.loadTracks(withMediaType: .video).isEmpty == false else { throw Failure.input }
        Session.active = try Player(options, url)
    } catch {
        fputs("XePlayer: \(error). Usage: XePlayer [--gpu HEX] [--smoke SECONDS] [--ten] [--trace] [--half-speed] [--library path] [file | --stream]\n", stderr)
        exit(2)
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.regular)
Task { await openPlayer() }
app.run()
