import UniformTypeIdentifiers
// Local clear video. AVPlayer owns demux, decoder policy and the audio clock.
// The Metal device below is the presentation device only.
import AppKit
import AVFoundation
import CoreVideo
import IOSurface
import MetalKit
import MetalFX
import CryptoKit
import Darwin
#if WEX_MOTION
import WEXMotionCore
#endif
#if WEX_GRAPHICS
import WEXGraphics
#endif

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
fragment float4 scaledVideo(Raster p [[stage_in]], texture2d<float> rgb [[texture(0)]]) {
    constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear);
    return rgb.sample(s,p.uv);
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

    private typealias Callback = @convention(c) (UnsafeMutableRawPointer, UnsafeMutableRawPointer, Int32, Int32, Int32, Int32, Int32, Double) -> Int32
    private typealias Decode = @convention(c) (UnsafePointer<CChar>, Int32, UnsafeMutableRawPointer, Callback) -> Int32
    private typealias Pack = @convention(c) (UnsafeMutableRawPointer, UnsafeMutableRawPointer, Int32, UnsafeMutableRawPointer, Int32) -> Int32
    private var pack: Pack?
    private let input: URL?
    private let threads: Int32
    private let depth: Int
    private var packingSeconds = 0.0
    private var waitSeconds = 0.0

    init(halfSpeed: Bool, verify: Bool, input: URL?, threads: Int32, depth: Int) {
        self.input = input
        self.threads = threads
        self.depth = depth
        rate = halfSpeed ? 0.5 : 1
        self.verify = verify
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

    func next(preserveOriginals: Bool = false, lookahead: Double = 0) throws -> (Picture?, Bool) {
        condition.lock()
        defer { condition.unlock() }
        if broken { throw Failure.input }
        if queue.isEmpty { return (nil, finished) }
        if pausedAt != nil { return (nil, false) }
        let now = CACurrentMediaTime()
        let start = epoch ?? now
        epoch = start
        let deadline = (now + lookahead - start) * rate
        var ready: Picture?
        while let first = queue.first, first.pts <= deadline {
            if ready != nil { skipped += 1 }
            ready = queue.removeFirst()
            if preserveOriginals { break }
        }
        if ready != nil { condition.signal() }
        return (ready, false)
    }

    func hasDueOriginal(at host: Double) -> Bool {
        condition.lock()
        defer { condition.unlock() }
        guard let epoch, let first = queue.first else { return false }
        return first.pts <= (host - epoch) * rate
    }

    func report() -> [String: Any] {
        condition.lock()
        defer { condition.unlock() }
        return ["transport": input == nil ? "WXF1" : "in-process", "depth": depth,
                "threadsRequested": threads, "packSeconds": packingSeconds, "producerWaitSeconds": waitSeconds,
                "framesRead": count, "codecID": codecID, "queuePeak": highWater,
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
        while queue.count >= depth && !cancelled { condition.wait() }
        waitSeconds += CACurrentMediaTime() - began
        return !cancelled
    }

    private func runDecoder() throws {
        if let input {
            let path = Bundle.main.executableURL!.deletingLastPathComponent()
                .appendingPathComponent("../Frameworks/libXeDecode.dylib").standardizedFileURL.path
            guard let handle = dlopen(path, RTLD_NOW | RTLD_LOCAL) else { throw Failure.input }
            defer { pack = nil; dlclose(handle) }
            guard let decodeSymbol = dlsym(handle, "xe_decode"),
                  let packSymbol = dlsym(handle, "xe_pack") else { throw Failure.input }
            pack = unsafeBitCast(packSymbol, to: Pack.self)
            let decode = unsafeBitCast(decodeSymbol, to: Decode.self)
            let rc = decode(input.path, threads, Unmanaged.passUnretained(self).toOpaque()) {
                ctx, frame, codec, width, height, bits, matrix, pts in
                let owner = Unmanaged<FrameStream>.fromOpaque(ctx).takeUnretainedValue()
                guard owner.capacity(), pts.isFinite, pts >= 0, pts < 1e10 else { return 1 }
                do {
                    try owner.enqueue(frame, Int(width), Int(height), Int(bits), Int(matrix),
                                      Int(codec), Int64((pts * 1e6).rounded()))
                    return 0
                } catch { return 1 }
            }
            condition.lock()
            let stopping = cancelled
            condition.unlock()
            if stopping { return }
            guard rc == 0, previous >= 0 else { throw Failure.input }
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
              [601, 709, 2020].contains(matrix), [1, 8, 9].contains(codec),
              codec != 8 || bits == 8,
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
        queue.append(Picture(pts: Double(stamp) / 1e6, image: image))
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
    var threads: Int32 = 2
    var depth = 3
    var id: UInt64?
    var smoke: Double?
    var libraryURL: URL?
    var halfSpeed = false
    var trace = false
    var ten = false
    var spatial = false
#if WEX_MOTION
    var motionURL: URL?
    var p010Motion = false
#endif
#if WEX_GRAPHICS
    var pooled = false
#endif
    var url: URL?

    init() throws {
        var args = CommandLine.arguments.dropFirst()
        while let arg = args.popFirst() {
            switch arg {
            case "--stream": stream = true
            case "--integrated": integrated = true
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
            case "--metalfx-spatial": spatial = true
#if WEX_MOTION
#if WEX_GRAPHICS
            case "--wex-graphics": pooled = true
#endif
            case "--p010-fg": p010Motion = true; ten = true
            case "--frame-gen":
                guard let path = args.popFirst(), motionURL == nil else { throw Failure.arguments }
                motionURL = URL(fileURLWithPath: path)
#endif
            default:
                guard !arg.hasPrefix("-"), url == nil else { throw Failure.arguments }
                url = URL(fileURLWithPath: arg)
            }
        }
#if WEX_MOTION
        if p010Motion && motionURL == nil { throw Failure.arguments }
#endif
        if stream && (url != nil || ten) { throw Failure.arguments }
        if integrated {
            guard !stream, url != nil, !ten else { throw Failure.arguments }
            stream = true
        }
        if !stream && smoke != nil && url == nil { throw Failure.arguments }
    }
}

// The cache is keyed by the decoded frame and fitted viewport. All accesses
// are encoded on the same queue with Metal's default tracked textures.
private final class VideoUpscaler {
    struct Size: Equatable {
        let width: Int
        let height: Int
        let fitWidth: Int
        let fitHeight: Int
    }

    struct Resources {
        let scaler: MTLFXSpatialScaler
        let input: MTLTexture
        let output: MTLTexture
    }

    let display: MTLRenderPipelineState
    private let device: MTLDevice
    private var lastSize: Size?
    private var lastResources: Resources?

    init?(device: MTLDevice, library: MTLLibrary) {
        guard MTLFXSpatialScalerDescriptor.supportsDevice(device),
              let display = Self.displayPipeline(device: device, library: library) else { return nil }
        self.device = device
        self.display = display
    }

    static func displayPipeline(device: MTLDevice, library: MTLLibrary) -> MTLRenderPipelineState? {
        guard let vertex = library.makeFunction(name: "triangle"),
              let fragment = library.makeFunction(name: "scaledVideo") else { return nil }
        let pipeline = MTLRenderPipelineDescriptor()
        pipeline.vertexFunction = vertex
        pipeline.fragmentFunction = fragment
        pipeline.colorAttachments[0].pixelFormat = .bgra8Unorm
        return try? device.makeRenderPipelineState(descriptor: pipeline)
    }

    func resources(for size: Size) -> Resources? {
        if size == lastSize { return lastResources }
        lastSize = size
        lastResources = nil
        guard size.fitWidth > size.width, size.fitHeight > size.height,
              size.fitWidth <= 3840, size.fitHeight <= 2160 else { return nil }
        let settings = MTLFXSpatialScalerDescriptor()
        settings.inputWidth = size.width
        settings.inputHeight = size.height
        settings.outputWidth = size.fitWidth
        settings.outputHeight = size.fitHeight
        settings.colorTextureFormat = .bgra8Unorm
        settings.outputTextureFormat = .bgra8Unorm
        guard let scaler = settings.makeSpatialScaler(device: device) else { return nil }
        func texture(_ width: Int, _ height: Int, _ usage: MTLTextureUsage) -> MTLTexture? {
            let descriptor = MTLTextureDescriptor.texture2DDescriptor(
                pixelFormat: .bgra8Unorm, width: width, height: height, mipmapped: false
            )
            descriptor.storageMode = .private
            descriptor.usage = usage
            return device.makeTexture(descriptor: descriptor)
        }
        guard let input = texture(size.width, size.height, scaler.colorTextureUsage.union(.renderTarget)),
              let output = texture(size.fitWidth, size.fitHeight, scaler.outputTextureUsage.union(.shaderRead))
        else { return nil }
        scaler.inputContentWidth = size.width
        scaler.inputContentHeight = size.height
        scaler.colorTexture = input
        scaler.outputTexture = output
        let resources = Resources(scaler: scaler, input: input, output: output)
        lastResources = resources
        return resources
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
    let stream: FrameStream?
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
    private let upscaler: VideoUpscaler?
    private var scaledFrames = 0
    private var spatialFailures = 0
#if WEX_GRAPHICS
    private let engine: GraphicsEngine?
    private var motionOutputPool: [TextureLease] = []
    private var pooledSlots: [UInt64] = []
    private var pooledReused = 0
    private var pooledTotal = 0
#endif
#if WEX_MOTION
    private struct PendingOriginal {
        let image: CVPixelBuffer
        let pts: Double
        let pulledAt: Double
        let at: Double
        let expiry: Double
    }

    private let motion: MotionCore?
    private let motionDisplay: MTLRenderPipelineState?
    private let motionFloatConversion: MTLRenderPipelineState?
    private var pacer = FramePacer()
    private var pendingOriginal: PendingOriginal?
    private var motionFailures = 0
    private var motionFallbacks = 0
    private var lateOriginals = 0
    private var droppedMidpoints = 0
    private var synthesisGPU = 0.004
    private var decodeReadMs = [Double]()
    private var drawableMs = [Double]()
    private var encodeMs = [Double]()
    private var submissionToCompleteMs = [Double]()
    private var duplicateInputs = 0
    private var motionSourceFPS: Double?
    private var playbackEpoch = 0
#endif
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
        let kind: String
        let scheduled: Double?
        let videoClockLag: Double?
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

    init(_ options: Options, _ url: URL, nominalFPS: Double? = nil) throws {
        self.options = options
        stream = options.stream ? FrameStream(halfSpeed: options.halfSpeed, verify: options.trace, input: options.url, threads: options.threads, depth: options.depth) : nil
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
        upscaler = options.spatial ? VideoUpscaler(device: device, library: library) : nil
#if WEX_GRAPHICS
        engine = options.pooled ? try GraphicsEngine(device: device) : nil
#endif
#if WEX_MOTION
        motionSourceFPS = nominalFPS
        if let motionURL = options.motionURL {
            let motionLibrary = try device.makeLibrary(URL: motionURL)
            motion = try MotionCore(device: device, library: motionLibrary)
            guard let preview = VideoUpscaler.displayPipeline(device: device, library: library) else {
                throw MotionFailure("The player render library lacks the scaledVideo presenter")
            }
            motionDisplay = preview
            if options.p010Motion {
                let precision = MTLRenderPipelineDescriptor()
                precision.vertexFunction = pipeline.vertexFunction
                precision.fragmentFunction = pipeline.fragmentFunction
                precision.colorAttachments[0].pixelFormat = .rgba16Float
                motionFloatConversion = try device.makeRenderPipelineState(descriptor: precision)
            } else {
                motionFloatConversion = nil
            }
        } else {
            motion = nil
            motionDisplay = nil
            motionFloatConversion = nil
        }
#endif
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
        if !options.stream && options.smoke == nil {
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
        updateDrawableBudget()
        window.makeKeyAndOrderFront(nil)
        window.makeFirstResponder(screen)
        NSApp.activate(ignoringOtherApps: true)
        start = CACurrentMediaTime()
        if let stream {
            window.title = "XePlayer · CPU → Metal · Video only · Space  F  Q"
            stream.start()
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

    func load(_ url: URL) {
        guard stream == nil, !stopping, options.smoke == nil else { return }
        loadTask?.cancel()
        loadTask = Task { [weak self] in
            do {
                let asset = try await clearMovie(url)
#if WEX_MOTION
                let nominalFPS = self?.motion != nil ? await videoNominalFPS(asset) : nil
#endif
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
                self.resetMotion()
#if WEX_MOTION
                self.motionSourceFPS = nominalFPS
                self.updateDrawableBudget()
#endif
                self.title(url)
                self.window.subtitle = ""
                self.player.play()
            } catch {
                if !Task.isCancelled { self?.window.subtitle = "Cannot open this file" }
            }
        }
    }

    func seek(_ seconds: Double) {
        guard !stopping, seconds.isFinite, let duration = player.currentItem?.duration.seconds,
              duration.isFinite, duration > 0 else { return }
        ended = false
        lastSourceTime = nil
        resetMotion()
        last = nil
        seeks += 1
        player.seek(to: CMTime(seconds: min(duration, max(0, seconds)), preferredTimescale: 600),
                    toleranceBefore: .zero, toleranceAfter: .zero)
    }

    @objc func scrub(_ slider: NSSlider) {
        if let duration = player.currentItem?.duration.seconds { seek(slider.doubleValue * duration) }
        window.makeFirstResponder(screen)
    }

    func updateControls() {
        guard inspecting || progress != nil else { return }
        let now = CACurrentMediaTime()
        guard now - lastUpdate >= 0.5 else { return }
        if let slider = progress, slider.cell?.isHighlighted != true {
            let t = player.currentTime().seconds
            let duration = player.currentItem?.duration.seconds ?? 0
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
        seek(0)
        player.play()
    }
    func key(_ event: NSEvent) {
        guard !stopping else { return }
        switch event.keyCode {
        case 123, 124:
            guard stream == nil else { return }
            let seconds = player.currentTime().seconds + (event.keyCode == 123 ? -5 : 5)
            seek(seconds)
        case 125, 126:
            guard stream == nil else { return }
            player.volume = min(1, max(0, player.volume + (event.keyCode == 125 ? -0.05 : 0.05)))
            player.isMuted = false
        case 53: stop()
        default:
            switch event.charactersIgnoringModifiers?.lowercased() {
            case " ": resetMotion(); if let stream { stream.togglePause() } else if ended { restart() } else if player.rate == 0 { player.play() } else { player.pause() }
            case "f": window.toggleFullScreen(nil)
            case "l":
                guard stream == nil else { return }
                looping.toggle()
                window.subtitle = looping ? "Loop" : ""
                if looping && ended { restart() }
            case "o":
                guard stream == nil, options.smoke == nil else { return }
                let panel = NSOpenPanel()
                panel.allowedContentTypes = [.movie]
                if panel.runModal() == .OK, let url = panel.url { load(url) }
            case "m":
                if stream == nil { player.isMuted.toggle() }
            case "i":
                inspecting.toggle()
                lastUpdate = 0
                window.subtitle = looping ? "Loop" : ""
            case "q": stop()
            default: break
            }
        }
    }
    private func resetMotion() {
#if WEX_MOTION
        pendingOriginal = nil
        playbackEpoch += 1
        pacer.reset()
#endif
    }

    private func updateDrawableBudget() {
#if WEX_MOTION
        guard motion != nil, let layer = screen.layer as? CAMetalLayer else { return }
        let refresh = Double(window.screen?.maximumFramesPerSecond ?? NSScreen.main?.maximumFramesPerSecond ?? 60)
        let fps = (motionSourceFPS ?? 0) * (options.halfSpeed ? 0.5 : 1)
        layer.maximumDrawableCount = (!options.ten || options.p010Motion) && fps <= refresh / 1.8 ? 2 : 3
#endif
    }

    func windowDidChangeScreen(_ notification: Notification) {
        resetMotion()
        updateDrawableBudget()
    }

    func windowWillClose(_ notification: Notification) { stop() }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) { resized = true }
    func draw(in view: MTKView) {
        guard !stopping else { return }
        if player.currentItem?.status == .failed { error(); return }
        // Leave frames in AVFoundation when saturated. Pull the current PTS
        // on the next tick instead of building a queue of stale pictures.
        updateControls()
        ticks += 1
        guard submitted - completed < 2 else { busy += 1; return }
#if WEX_MOTION
        if let queued = pendingOriginal {
            let now = CACurrentMediaTime()
            let target = OriginalPriority.originalTarget(now: now, scheduled: queued.at, expiry: queued.expiry)
            do {
                let result = try present(queued.image, redraw: false, pts: queued.pts,
                                         pulledAt: queued.pulledAt, targetTime: target)
                if result != .unavailable {
                    if target == nil { lateOriginals += 1 }
                    pendingOriginal = nil
                }
            } catch {
                fputs("Render error: \(error)\n", stderr)
                failed = true
                stop()
            }
            return
        }
        let previousImage = last
#endif
        polls += 1
        let pullStart = CACurrentMediaTime()
        var displayTime = CMTime.invalid
        var nextImage: CVPixelBuffer?
        if let stream {
            do {
#if WEX_MOTION
                let activeMotion = motion != nil && motionFailures == 0
                let (frame, endOfInput) = try stream.next(preserveOriginals: activeMotion,
                                                        lookahead: activeMotion ? 1 / 60.0 : 0)
#else
                let (frame, endOfInput) = try stream.next()
#endif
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
#if WEX_MOTION
            var sampleHost = pullStart
            var extraLookahead = 0.0
            let refresh = Double(window.screen?.maximumFramesPerSecond ?? 60)
            if motion != nil, motionFailures == 0, (!options.ten || options.p010Motion), player.rate > 0,
               let motionSourceFPS, motionSourceFPS * Double(player.rate) <= refresh / 1.8 {
                sampleHost += 1 / refresh
                if (last.map(CVPixelBufferGetWidth) ?? 0) >= 1280 { extraLookahead = 1 / refresh }
            }
#else
            let sampleHost = pullStart
            let extraLookahead = 0.0
#endif
            var pts = output.itemTime(forHostTime: sampleHost)
            // Take a nearer decoded original first. A farther probe is only
            // useful if that nearer request still maps to the previous frame.
            if extraLookahead > 0, !output.hasNewPixelBuffer(forItemTime: pts) {
                pts = output.itemTime(forHostTime: sampleHost + extraLookahead)
            }
            if output.hasNewPixelBuffer(forItemTime: pts) {
                nextImage = output.copyPixelBuffer(forItemTime: pts, itemTimeForDisplay: &displayTime)
                if nextImage == nil { nilCopies += 1; return }
            }
        }
        let fresh = nextImage != nil
#if WEX_MOTION
        if motion != nil, fresh, decodeReadMs.count < 65536 {
            decodeReadMs.append((CACurrentMediaTime() - pullStart) * 1000)
        }
#endif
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
#if WEX_MOTION
            if fresh, motion != nil, motionFailures == 0 {
                let rate = stream == nil ? Double(player.rate) : (options.halfSpeed ? 0.5 : 1)
                let refresh = Double(window.screen?.maximumFramesPerSecond ?? 60)
                switch pacer.observe(pts: currentSource, host: pullStart, rate: rate, refresh: refresh, nominalFPS: motionSourceFPS) {
                case .duplicate:
                    duplicateInputs += 1
                    last = previousImage
                    return
                case .pair(let plan):
                    let now = CACurrentMediaTime()
                    if let previousImage, let currentSource,
                       OriginalPriority.admitMidpoint(now: now, pendingPresentations: submitted - callbackCount,
                                                       queuedOriginalDue: stream?.hasDueOriginal(at: now) ?? false,
                                                       originalAt: plan.originalAt, estimatedGPU: synthesisGPU) {
                        let result = try present(image, redraw: false, pts: currentSource,
                                                 pulledAt: pullStart, targetTime: nil,
                                                 earlier: previousImage, midpointPTS: plan.midpointPTS, midpointAt: plan.midpointAt)
                        if result == .midpoint {
                            pendingOriginal = PendingOriginal(image: image, pts: currentSource, pulledAt: pullStart,
                                                              at: plan.originalAt, expiry: plan.expiresAt)
                        }
                        if result != .unavailable { return }
                    }
                    droppedMidpoints += 1
                case .native:
                    break
                }
            }
#endif
            _ = try present(image, redraw: !fresh, pts: currentSource, pulledAt: pulled, targetTime: nil)
        } catch {
            fputs("Render error: \(error)\n", stderr)
            failed = true
            stop()
        }
    }

    private struct VideoFrame {
        let image: CVPixelBuffer
        let y: (CVMetalTexture, MTLTexture)
        let uv: (CVMetalTexture, MTLTexture)
        let surfaceID: IOSurfaceID
        let width: Int
        let height: Int
        let format: OSType
        let colorLabel: String
        let params: [SIMD4<Float>]
        let sdr8: Bool
        let motionSDR: Bool
        let transferTag: String?
        let primariesTag: String?
    }

    // Only retained by the command completion handler; all texture access is
    // encoded on the player queue before that handler can release these owners.
    private struct FrameLease: @unchecked Sendable {
        let frame: VideoFrame
        let previous: VideoFrame?
        let scaled: VideoUpscaler.Resources?
#if WEX_GRAPHICS
        let pooled: TextureLease?
#else
        let pooled: Void
#endif
    }

    // The GPU writes once; read only after a drawable has a positive presentation timestamp.
    private struct SceneReadback: @unchecked Sendable {
        let cut: MTLBuffer
    }

    private enum Presentation { case unavailable, original, midpoint }

    private func videoFrame(_ image: CVPixelBuffer) throws -> VideoFrame {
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
            guard let value = CVBufferCopyAttachment(image, key, nil) else { return false }
            return CFEqual(value, expected)
        }
        let transfer = kCVImageBufferTransferFunctionKey
        let hdr = matches(transfer, kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ) ||
            matches(transfer, kCVImageBufferTransferFunction_ITU_R_2100_HLG)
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
#if WEX_MOTION
        return VideoFrame(image: image, y: y, uv: uv, surfaceID: IOSurfaceGetID(surface.takeUnretainedValue()),
                          width: w, height: h, format: format, colorLabel: sd ? "601" : wide ? "2020" : hd ? "709" : "assumed709",
                          params: params, sdr8: !ten && !wide && !hdr,
                                                motionSDR: !wide && !hdr && (!ten || options.p010Motion),
                          transferTag: CVBufferCopyAttachment(image, transfer, nil) as? String,
                          primariesTag: CVBufferCopyAttachment(image, kCVImageBufferColorPrimariesKey, nil) as? String)
#else
        return VideoFrame(image: image, y: y, uv: uv, surfaceID: IOSurfaceGetID(surface.takeUnretainedValue()),
    width: w, height: h, format: format, colorLabel: sd ? "601" : wide ? "2020" : hd ? "709" : "assumed709",
    params: params, sdr8: !ten && !wide && !hdr,
                          motionSDR: !wide && !hdr && false,
                          transferTag: CVBufferCopyAttachment(image, transfer, nil) as? String,
                          primariesTag: CVBufferCopyAttachment(image, kCVImageBufferColorPrimariesKey, nil) as? String)
#endif
    }

    private func present(
        _ image: CVPixelBuffer, redraw: Bool, pts: Double?, pulledAt: Double, targetTime: Double?,
        earlier: CVPixelBuffer? = nil, midpointPTS: Double? = nil, midpointAt: Double? = nil
    ) throws -> Presentation {
        let frame = try videoFrame(image)
        let w = frame.width, h = frame.height
        let acquireStart = CACurrentMediaTime()
        guard let pass = screen.currentRenderPassDescriptor, let drawable = screen.currentDrawable
        else { missedDrawable += 1; resized = true; return .unavailable }
        let encodeStart = CACurrentMediaTime()
#if WEX_MOTION
        if motion != nil, drawableMs.count < 65536 { drawableMs.append((encodeStart - acquireStart) * 1000) }
#endif
        guard var command = queue.makeCommandBuffer() else { throw Failure.command }
        var earlierFrame: VideoFrame?
        var motionTexture: MTLTexture?
        var cutBuffer: MTLBuffer?
        var displayPipeline: MTLRenderPipelineState?
#if WEX_GRAPHICS
        var pooledDisplay: TextureLease?
#endif
#if WEX_MOTION
        if let earlier, midpointPTS != nil, let motion, frame.motionSDR, w <= 1920, h <= 1080,
           let previous = try? videoFrame(earlier), previous.motionSDR, previous.width == w, previous.height == h,
           previous.format == frame.format, previous.params == frame.params,
           previous.transferTag == frame.transferTag, previous.primariesTag == frame.primariesTag {
            let conversionPipeline = frame.y.1.pixelFormat == .r16Unorm ? motionFloatConversion : state
            do {
                let result = try motion.encode(first: previous.y.1, second: frame.y.1, in: command, scale: w >= 1280 ? 2 : 1) { a, b in
                    for (texture, source) in [(a, previous), (b, frame)] {
                        let conversion = MTLRenderPassDescriptor()
                        conversion.colorAttachments[0].texture = texture
                        conversion.colorAttachments[0].loadAction = .dontCare
                        conversion.colorAttachments[0].storeAction = .store
                        guard let encoder = command.makeRenderCommandEncoder(descriptor: conversion) else {
                            throw Failure.command
                        }
                        self.encodeVideo(encoder, luma: source.y.1, chroma: source.uv.1, params: source.params, pipeline: conversionPipeline)
                        encoder.endEncoding()
                    }
                }
                earlierFrame = previous
                if let engine {
                    // Acquire only after MotionCore's render target is ready;
                    // the final shader writes the midpoint into an engine pool
                    // texture. No synchronous wait or CPU round trip.
                    let request = TextureRequest(width: result.texture.width,
                        height: result.texture.height, pixelFormat: result.texture.pixelFormat,
                        usage: [.shaderWrite, .shaderRead], label: "player.motion")
                    let lease = try engine.textures.lease(request, label: "player.motion")
                    let finalPass = MTLRenderPassDescriptor()
                    finalPass.colorAttachments[0].texture = lease.texture
                    finalPass.colorAttachments[0].loadAction = .dontCare
                    finalPass.colorAttachments[0].storeAction = .store
                    guard let copy = command.makeRenderCommandEncoder(descriptor: finalPass) else {
                        try? engine.textures.release(lease)
                        throw Failure.command
                    }
                    copy.setRenderPipelineState(motionDisplay!)
                    copy.setFragmentTexture(result.texture, index: 0)
                    copy.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
                    copy.endEncoding()
                    pooledDisplay = lease
                    motionTexture = lease.texture
                } else {
                    motionTexture = result.texture
                }
                cutBuffer = result.cut
                displayPipeline = motionDisplay
            } catch {
                motionFailures += 1
                resetMotion()
                // Discard the partially encoded command. The drawable is still unused.
                guard let fallback = queue.makeCommandBuffer() else { throw Failure.command }
                command = fallback
                fputs("Frame Generation disabled after an encode failure: \(error)\n", stderr)
            }
        }
        if midpointPTS != nil && motionTexture == nil { motionFallbacks += 1 }
#endif
        let dx = Double(drawable.texture.width), dy = Double(drawable.texture.height)
        let fit = min(dx/Double(w), dy/Double(h))
        let width = fit*Double(w), height = fit*Double(h)
        let fitSize = VideoUpscaler.Size(width: w, height: h,
                                          fitWidth: Int(width.rounded()), fitHeight: Int(height.rounded()))
        var scaled: VideoUpscaler.Resources?
        if motionTexture == nil, frame.sdr8, spatialFailures == 0, let upscaler, let resources = upscaler.resources(for: fitSize) {
            let conversion = MTLRenderPassDescriptor()
            conversion.colorAttachments[0].texture = resources.input
            conversion.colorAttachments[0].loadAction = .dontCare
            conversion.colorAttachments[0].storeAction = .store
            if let encoder = command.makeRenderCommandEncoder(descriptor: conversion) {
                encodeVideo(encoder, luma: frame.y.1, chroma: frame.uv.1, params: frame.params)
                encoder.endEncoding()
                resources.scaler.encode(commandBuffer: command)
                scaled = resources
                scaledFrames += 1
            }
        }
        guard let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { throw Failure.command }
        encoder.setViewport(MTLViewport(originX: max(0, (dx-width)/2), originY: max(0, (dy-height)/2),
                                        width: width, height: height, znear: 0, zfar: 1))
        if let motionTexture, let displayPipeline {
            encoder.setRenderPipelineState(displayPipeline)
            encoder.setFragmentTexture(motionTexture, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        } else if let scaled, let upscaler {
            encoder.setRenderPipelineState(upscaler.display)
            encoder.setFragmentTexture(scaled.output, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        } else {
            encodeVideo(encoder, luma: frame.y.1, chroma: frame.uv.1, params: frame.params)
        }
        encoder.endEncoding()
        formats.insert("\(w)x\(h)/\(frame.format)/\(frame.colorLabel) -> \(Int(dx))x\(Int(dy))")
        if surfaces.count < 65536 { surfaces.insert(frame.surfaceID) }
        if redraw { redraws += 1 }
        submitted += 1
        peakInFlight = max(peakInFlight, submitted - completed)
        inputBytes += UInt64(CVPixelBufferGetDataSize(image))
        if let earlierFrame { inputBytes += UInt64(CVPixelBufferGetDataSize(earlierFrame.image)) }
        let isMidpoint = motionTexture != nil
        let number = submitted
        let source = isMidpoint ? midpointPTS : pts
        let scheduled = isMidpoint ? midpointAt : targetTime
        let pullTime = pulledAt
        resized = false
        if number <= 65536 { pending[number] = source ?? -1 }
#if WEX_MOTION
        let submittedEpoch = playbackEpoch
#endif
        let readback = cutBuffer.map { SceneReadback(cut: $0) }
        drawable.addPresentedHandler { [weak self, readback] d in
            let delivered = CACurrentMediaTime()
            let timestamp = d.presentedTime
            let kind: String
            if let readback, timestamp.isFinite, timestamp > 0 {
                switch readback.cut.contents().load(as: UInt32.self) {
                case 0: kind = "generated"
                case 1: kind = "cut-hold"
                case 2: kind = "unchanged-hold"
                default: kind = "unqualified"
                }
            } else {
                kind = "original"
            }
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
                var videoClockLag: Double?
#if WEX_MOTION
                if self.motion != nil, self.stream == nil, self.playbackEpoch == submittedEpoch,
                   self.player.rate > 0, let source, kind != "cut-hold" {
                    let itemTime = self.output.itemTime(forHostTime: timestamp).seconds
                    if itemTime.isFinite { videoClockLag = (itemTime - source) * 1000 }
                }
#endif
                if self.frames.count < 65536 {
                    self.frames.append(Frame(number: number, source: source, redraw: redraw,
                                             pulled: pullTime, presented: timestamp, kind: kind, scheduled: scheduled, videoClockLag: videoClockLag))
                }
                self.finishIfReady()
            }
        }
#if WEX_GRAPHICS
        let pooledFrame: TextureLease? = pooledDisplay
        if let engine, let pooledDisplay {
            let tag = pooledDisplay.handle.raw
            if pooledSlots.count < 65536, !pooledSlots.contains(tag) { pooledSlots.append(tag) }
            pooledTotal += 1
            pooledReused = engine.textures.stats.reused
            motionOutputPool.append(pooledDisplay)
        }
#else
        let pooledFrame: Void = ()
#endif
        let lease = FrameLease(frame: frame, previous: earlierFrame, scaled: scaled, pooled: pooledFrame)
        let usesSpatialScaling = scaled != nil
        let submittedAt = CACurrentMediaTime()
#if WEX_MOTION
        if motion != nil, encodeMs.count < 65536 { encodeMs.append((submittedAt - encodeStart) * 1000) }
#endif
        command.addCompletedHandler { [weak self, lease] result in
            withExtendedLifetime(lease) {}
#if WEX_GRAPHICS
            if let ownEngine = self?.engine, let pooled = lease.pooled {
                // Pool retirement belongs to the exact GPU completion. Previous
                // drawables and their handlers may still observe this texture.
                DispatchQueue.main.async { [weak self] in
                    if result.status == .completed { try? ownEngine.textures.release(pooled) }
                    self?.motionOutputPool.removeAll { $0.handle == pooled.handle }
                }
            }
#endif
            let completedAt = CACurrentMediaTime()
            let ok = result.status == .completed
            let elapsed = (result.gpuEndTime - result.gpuStartTime) * 1000
            DispatchQueue.main.async {
                guard let self else { return }
                self.completed += 1
#if WEX_MOTION
                if self.motion != nil, self.submissionToCompleteMs.count < 65536 {
                    self.submissionToCompleteMs.append((completedAt - submittedAt) * 1000)
                }
                if isMidpoint, ok, elapsed > 0 { self.synthesisGPU = 0.7 * self.synthesisGPU + 0.3 * elapsed / 1000 }
#endif
                if !ok {
#if WEX_MOTION
                    if isMidpoint {
                        self.motionFailures += 1
                        // Keep the pending original. Future inputs use native presentation.
                        self.pacer.reset()
                        fputs("Frame Generation disabled after a GPU command failure.\n", stderr)
                        self.finishIfReady()
                        return
                    }
#endif
                    if usesSpatialScaling {
                        self.spatialFailures += 1
                        self.resized = true
                        fputs("MetalFX spatial command failed. Resuming native scaling.\n", stderr)
                    } else {
                        self.failed = true
                        self.stop()
                    }
                }
                if elapsed.isFinite && elapsed > 0 && self.gpuTimes.count < 65536 {
                    self.gpuTimes.append(elapsed)
                }
                self.finishIfReady()
            }
        }
        if let scheduled, scheduled > CACurrentMediaTime() {
            command.present(drawable, atTime: scheduled)
        } else {
            command.present(drawable)
        }
        command.commit()
        return isMidpoint ? .midpoint : .original
    }

    private func encodeVideo(
        _ encoder: MTLRenderCommandEncoder, luma: MTLTexture, chroma: MTLTexture, params: [SIMD4<Float>],
        pipeline: MTLRenderPipelineState? = nil
    ) {
        encoder.setRenderPipelineState(pipeline ?? state)
        encoder.setFragmentTexture(luma, index: 0)
        encoder.setFragmentTexture(chroma, index: 1)
        params.withUnsafeBytes { bytes in
            encoder.setFragmentBytes(bytes.baseAddress!, length: bytes.count, index: 0)
        }
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    }

    func stop() {
        guard !stopping else { return }
        stopping = true
        stopTime = CACurrentMediaTime()
        confirmedAtStop = confirmed
        loadTask?.cancel()
        stream?.cancel()
        screen.isPaused = true
        player.pause()
        NotificationCenter.default.removeObserver(self)
        last = nil
        resetMotion()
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
        let fresh = ordered.filter { !$0.redraw && $0.source != nil && $0.kind == "original" }
        let unique = Set(fresh.compactMap { $0.source })
        let latency = fresh.filter { $0.presented >= $0.pulled }.map { ($0.presented - $0.pulled) * 1000 }
        if options.trace {
#if WEX_MOTION
            print(options.motionURL == nil ? "frame,pts_s,redraw,pull_s,present_s"
                  : "frame,pts_s,redraw,pull_s,present_s,kind,target_s")
#else
            print("frame,pts_s,redraw,pull_s,present_s")
#endif
            for f in ordered {
                let pts = f.source.map { String($0) } ?? ""
                let base = "\(f.number),\(pts),\(f.redraw),\(f.pulled-start),\(f.presented-start)"
                let target = f.scheduled.map { String($0 - start) } ?? ""
#if WEX_MOTION
                print(options.motionURL == nil ? base : "\(base),\(f.kind),\(target)")
#else
                print(base)
#endif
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
        if options.spatial {
            summary["metalFXSpatialFrames"] = scaledFrames
            summary["nativeScaleFrames"] = submitted - scaledFrames
            summary["metalFXSpatialFailures"] = spatialFailures
        }
#if WEX_MOTION
        if options.motionURL != nil {
            let generated = ordered.filter { $0.kind == "generated" }
            let errors = ordered.compactMap { frame in
                frame.scheduled.map { abs(frame.presented - $0) * 1000 }
            }
            summary["frameGeneration"] = [
                "presentedOriginals": fresh.count, "presentedGenerated": generated.count,
                "presentedSceneHolds": ordered.filter { $0.kind == "cut-hold" }.count,
                "presentedUnchangedHolds": ordered.filter { $0.kind == "unchanged-hold" }.count,
                "presentedUnqualified": ordered.filter { $0.kind == "unqualified" }.count,
                "lateOriginalsPresented": lateOriginals, "droppedMidpoints": droppedMidpoints, "duplicateInputs": duplicateInputs,
                "videoOutputReadMs": quantiles(decodeReadMs), "drawableAcquireMs": quantiles(drawableMs),
                "encodeMs": quantiles(encodeMs), "submissionToCompletionMs": quantiles(submissionToCompleteMs),
                "fallbacks": motionFallbacks, "failures": motionFailures,
                "absolutePresentationTargetErrorMs": quantiles(errors),
                "generatedPullToPresentMs": quantiles(generated.map { ($0.presented - $0.pulled) * 1000 }),
                "generatedLagAgainstPlayerClockMs": quantiles(generated.compactMap { $0.videoClockLag }),
                "originalLagAgainstPlayerClockMs": quantiles(fresh.compactMap { $0.videoClockLag }),

            ] as [String: Any]
        }
#endif
        summary["seeks"] = seeks
        summary["fileChanges"] = replacements
        if let streamStats {
            summary["stream"] = streamStats
            summary["decoder"] = options.integrated ? "in-process-software" : "external-raw-pipe"
            summary["audio"] = false
        }
        if let data = try? JSONSerialization.data(withJSONObject: summary, options: [.sortedKeys]) {
            print(String(decoding: data, as: UTF8.self))
        }
        exit(failed || (options.smoke != nil && !smokePassed) ? 1 : 0)
    }
}

#if WEX_MOTION
private func videoNominalFPS(_ asset: AVAsset) async -> Double? {
    guard let tracks = try? await asset.loadTracks(withMediaType: .video), let track = tracks.first,
          let value = try? await track.load(.nominalFrameRate), value.isFinite, value > 0 else { return nil }
    return Double(value)
}
#endif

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
        if CommandLine.arguments.contains("--help") || CommandLine.arguments.contains("-h") {
            print("XePlayer [--gpu HEX] [--smoke SECONDS] [--ten] [--metalfx-spatial] [--trace] [--half-speed] [--library PATH] [--stream] [--integrated FILE] [FILE]"
                  + " Optional WEX_MOTION: --frame-gen Motion.metallib [--p010-fg]; WEX_GRAPHICS: --wex-graphics. No H.264 encoder is provided.")
            exit(0)
        }
        let options = try Options()
        if options.stream {
            Session.active = try Player(options, options.url ?? URL(fileURLWithPath: "/dev/null"))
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
        let asset = try await clearMovie(url)
#if WEX_MOTION
        let nominalFPS = options.motionURL != nil ? await videoNominalFPS(asset) : nil
        Session.active = try Player(options, url, nominalFPS: nominalFPS)
#else
        _ = asset
        Session.active = try Player(options, url)
#endif
    } catch {
        fputs("XePlayer: \(error). Usage: XePlayer [--gpu HEX] [--smoke SECONDS] [--ten] [--metalfx-spatial] [--frame-gen Motion.metallib] [--p010-fg] [--trace] [--half-speed] [--library path] [file | --stream | --integrated file]\n", stderr)
        exit(2)
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.regular)
Task { await openPlayer() }
app.run()
