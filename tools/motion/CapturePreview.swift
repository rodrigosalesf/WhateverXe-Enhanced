import AppKit
import CoreMedia
import CoreVideo
import MetalKit
import ScreenCaptureKit
#if WEX_CORE_MODULE
import WEXMotionCore
#endif

private final class CaptureFrames: NSObject, SCStreamOutput {
    private let lock = NSLock()
    struct Frame {
        let image: CVPixelBuffer
        let pts: Double
        let arrival: Double
    }
    private var latest: Frame?
    private var received = 0
    private var replaced = 0

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer, of type: SCStreamOutputType) {
        guard type == .screen, sample.isValid, let image = sample.imageBuffer,
              let attachments = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false)
                as? [[SCStreamFrameInfo: Any]],
              let raw = attachments.first?[.status] as? Int,
              SCFrameStatus(rawValue: raw) == .complete else { return }
        lock.lock()
        received += 1
        if latest != nil { replaced += 1 }
        latest = Frame(image: image, pts: sample.presentationTimeStamp.seconds, arrival: CACurrentMediaTime())
        lock.unlock()
    }

    func take() -> Frame? {
        lock.lock()
        defer {
            latest = nil
            lock.unlock()
        }
        return latest
    }

    var counts: (received: Int, replaced: Int) {
        lock.lock()
        defer { lock.unlock() }
        return (received, replaced)
    }
}

// The Metal completion queue only releases these retained Core Video owners.
private struct CaptureLease: @unchecked Sendable {
    let image: CVPixelBuffer
    let view: CVMetalTexture
    let previousImage: CVPixelBuffer?
    let previousView: CVMetalTexture?
}

private struct CutReadback: @unchecked Sendable { let buffer: MTLBuffer }

private let presentationShader = """
#include <metal_stdlib>
using namespace metal;
struct Raster { float4 position [[position]]; float2 uv; };
vertex Raster triangle(uint id [[vertex_id]]) {
    float2 uv = float2(id == 1 ? 2 : 0, id == 2 ? 2 : 0);
    return {float4(2 * uv.x - 1, 1 - 2 * uv.y, 0, 1), uv};
}
fragment float4 preview(Raster p [[stage_in]], texture2d<float> source [[texture(0)]]) {
    constexpr sampler s(coord::normalized, address::clamp_to_edge, filter::linear);
    return source.sample(s, p.uv);
}
"""

@MainActor
private final class Preview: NSObject, NSWindowDelegate, MTKViewDelegate, SCStreamDelegate {
    private let frames = CaptureFrames()
    private let queue: MTLCommandQueue
    private let cache: CVMetalTextureCache
    private let scaler: SpatialScaler
    private let presenter: MTLRenderPipelineState
    private let filter: SpatialFilter
    private let core: MotionCore?
    private var pacer = FramePacer()
    private var pending: (CaptureFrames.Frame, Double)?
    private var generation = false
    private var scaling = true
    private var fullFlow = false
    private let hud = NSTextField(labelWithString: "")
    private var nativeCount = 0
    private var generatedCount = 0
    private var holdCount = 0
    private var latency = 0.0
    private var firstPresented: Double?
    private var synthesisGPU = 0.004
    private let view: MTKView
    private let window: NSWindow
    private var stream: SCStream?
    private var scaled: MTLTexture?
    private var inFlight = false
    private var last: CaptureFrames.Frame?
    private var needsRedraw = true
    private var closing = false
    private let smoke: Int?
    private var scaledCount = 0

    init(device: MTLDevice, library: URL, filter: SpatialFilter, sourceSize: CGSize, smoke: Int?, generate: Bool = false) throws {
        self.smoke = smoke
        generation = generate
        guard let queue = device.makeCommandQueue() else {
            throw MotionFailure("Could not create preview command queue")
        }
        self.queue = queue
        self.filter = filter
        let shaders = try device.makeLibrary(URL: library)
        scaler = try SpatialScaler(device: device, library: shaders)
        core = try? MotionCore(device: device, library: shaders)
        var created: CVMetalTextureCache?
        guard CVMetalTextureCacheCreate(kCFAllocatorDefault, nil, device, nil, &created) == kCVReturnSuccess,
              let created else {
            throw MotionFailure("Could not create preview texture cache")
        }
        cache = created
        let options = MTLCompileOptions()
        options.languageVersion = .version2_3
        let shader = try device.makeLibrary(source: presentationShader, options: options)
        let pipeline = MTLRenderPipelineDescriptor()
        pipeline.vertexFunction = shader.makeFunction(name: "triangle")
        pipeline.fragmentFunction = shader.makeFunction(name: "preview")
        pipeline.colorAttachments[0].pixelFormat = .bgra8Unorm
        presenter = try device.makeRenderPipelineState(descriptor: pipeline)
        let ratio = smoke == nil
            ? min(1.0, 960 / sourceSize.width, 540 / sourceSize.height)
            : min(1.5, 1500 / sourceSize.width, 850 / sourceSize.height)
        let rect = NSRect(x: 0, y: 0, width: sourceSize.width * ratio, height: sourceSize.height * ratio)
        view = MTKView(frame: rect, device: device)
        window = NSWindow(contentRect: rect, styleMask: [.titled, .closable, .resizable],
                          backing: .buffered, defer: false)
        super.init()
        view.delegate = self
        view.clearColor = MTLClearColorMake(0, 0, 0, 1)
        view.preferredFramesPerSecond = 60
        window.contentView = view
        window.delegate = self
        window.title = "WEX Motion"
        window.collectionBehavior.insert(.fullScreenPrimary)
        let bar = NSTitlebarAccessoryViewController()
        let fg = NSButton(checkboxWithTitle: "2× Frame Generation", target: self, action: #selector(toggleGeneration(_:)))
        fg.state = generation ? .on : .off
        fg.isEnabled = core != nil
        let sr = NSButton(checkboxWithTitle: "Super Resolution", target: self, action: #selector(toggleScaling(_:)))
        sr.state = .on
        let quality = NSPopUpButton()
        quality.addItems(withTitles: ["Baixa latência", "Qualidade"])
        quality.target = self
        quality.action = #selector(selectQuality(_:))
        let stack = NSStackView(views: [fg, sr, quality, hud])
        stack.edgeInsets = NSEdgeInsets(top: 5, left: 8, bottom: 5, right: 8)
        stack.frame.size = NSSize(width: 620, height: 34)
        hud.font = .monospacedDigitSystemFont(ofSize: 11, weight: .regular)
        bar.layoutAttribute = .bottom
        bar.view = stack
        window.addTitlebarAccessoryViewController(bar)
        window.center()
    }

    @objc private func toggleGeneration(_ sender: NSButton) {
        generation = sender.state == .on
        pacer.reset()
    }

    @objc private func toggleScaling(_ sender: NSButton) {
        scaling = sender.state == .on
        needsRedraw = true
    }

    @objc private func selectQuality(_ sender: NSPopUpButton) {
        fullFlow = sender.indexOfSelectedItem == 1
    }

    func start(window source: SCWindow) async throws {
        let config = SCStreamConfiguration()
        let selection = SCContentFilter(desktopIndependentWindow: source)
        let pixels = selection.contentRect.size
        let ratio = min(Double(selection.pointPixelScale), 3840 / pixels.width, 2160 / pixels.height)
        config.width = max(1, Int(pixels.width * ratio))
        config.height = max(1, Int(pixels.height * ratio))
        config.pixelFormat = kCVPixelFormatType_32BGRA
        config.minimumFrameInterval = CMTime(value: 1, timescale: 60)
        config.queueDepth = 3
        config.showsCursor = false
        let capture = SCStream(filter: selection, configuration: config, delegate: self)
        try capture.addStreamOutput(frames, type: .screen,
                                    sampleHandlerQueue: DispatchQueue(label: "wex.capture.latest"))
        stream = capture
        try await capture.startCapture()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }

    nonisolated func stream(_ stream: SCStream, didStopWithError error: Error) {
        DispatchQueue.main.async { [weak self] in
            guard let self, !self.closing else { return }
            fputs("Screen capture stopped: \(error)\n", stderr)
            self.view.isPaused = true
            self.window.title = "WEX Capture Preview — Capture stopped"
        }
    }

    func windowWillClose(_ notification: Notification) {
        closing = true
        view.isPaused = true
        let capture = stream
        Task {
            try? await capture?.stopCapture()
            NSApp.terminate(nil)
        }
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
        needsRedraw = true
    }

    func draw(in view: MTKView) {
        guard !closing, !inFlight else { return }
        let now = CACurrentMediaTime()
        let previous = last
        var plan: FramePacer.Pair?
        if let pending {
            last = pending.0
            needsRedraw = true
        } else if let current = frames.take() {
            last = current
            needsRedraw = true
            if generation, previous != nil {
                let refresh = Double(window.screen?.maximumFramesPerSecond ?? 60)
                if case let .pair(pair) = pacer.observe(pts: current.pts, host: now, rate: 1, refresh: refresh, variableCadence: true),
                   OriginalPriority.admitMidpoint(now: now, pendingPresentations: 0, queuedOriginalDue: false,
                                                  originalAt: pair.originalAt, estimatedGPU: synthesisGPU) {
                    plan = pair
                }
            }
        }
        guard needsRedraw, let last, let drawable = view.currentDrawable,
              let pass = view.currentRenderPassDescriptor, let command = queue.makeCommandBuffer() else { return }
        do {
            let generated = try drawFrame(last, previous: plan == nil ? nil : previous,
                                          at: plan?.midpointAt ?? pending?.1,
                                          drawable: drawable, pass: pass, command: command)
            pending = generated ? plan.map { (last, $0.originalAt) } : nil
            needsRedraw = false
        } catch {
            if generation {
                generation = false
                pacer.reset()
                needsRedraw = true
            } else {
                fputs("Capture preview rendering stopped: \(error)\n", stderr)
                view.isPaused = true
                window.title = "WEX Motion — Erro ao apresentar"
            }
        }
    }

    private func texture(_ image: CVPixelBuffer) throws -> (CVMetalTexture, MTLTexture) {
        let width = CVPixelBufferGetWidth(image), height = CVPixelBufferGetHeight(image)
        var reference: CVMetalTexture?
        let attributes = [kCVMetalTextureUsage as String: MTLTextureUsage.shaderRead.rawValue] as CFDictionary
        guard CVPixelBufferGetIOSurface(image) != nil,
              CVMetalTextureCacheCreateTextureFromImage(kCFAllocatorDefault, cache, image, attributes,
                                                        .bgra8Unorm, width, height, 0, &reference) == kCVReturnSuccess,
              let reference, let input = CVMetalTextureGetTexture(reference) else {
            throw MotionFailure("Window frame does not have a compatible IOSurface")
        }
        return (reference, input)
    }

    private func drawFrame(
        _ sample: CaptureFrames.Frame, previous: CaptureFrames.Frame?, at: Double?,
        drawable: CAMetalDrawable, pass: MTLRenderPassDescriptor, command: MTLCommandBuffer
    ) throws -> Bool {
        let (reference, input) = try texture(sample.image)
        let width = input.width, height = input.height
        var earlier: CVMetalTexture?
        var generated: MotionCore.Result?
        if let previous, let core, width <= 1920, height <= 1080,
           CVPixelBufferGetWidth(previous.image) == width, CVPixelBufferGetHeight(previous.image) == height {
            let (ref, first) = try texture(previous.image)
            earlier = ref
            generated = try core.encode(first: first, second: input, in: command, scale: fullFlow ? 1 : 2) { _, _ in }
        }
        let dw = drawable.texture.width, dh = drawable.texture.height
        let fit = min(Double(dw) / Double(width), Double(dh) / Double(height))
        let w = max(1, Int((fit * Double(width)).rounded()))
        let h = max(1, Int((fit * Double(height)).rounded()))
        var presented = generated?.texture ?? input
        if scaling, fit > 1, w <= 3840, h <= 2160 {
            if scaled?.width != w || scaled?.height != h {
                let options = MTLTextureDescriptor.texture2DDescriptor(
                    pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false
                )
                options.storageMode = .private
                options.usage = [.shaderRead, .shaderWrite]
                scaled = queue.device.makeTexture(descriptor: options)
            }
            if let scaled {
                try scaler.encode(filter, input: presented, output: scaled, in: command)
                presented = scaled
                scaledCount += 1
            }
        }
        guard let encoder = command.makeRenderCommandEncoder(descriptor: pass) else {
            throw MotionFailure("Could not encode capture presentation")
        }
        encoder.setViewport(MTLViewport(originX: Double(dw - w) / 2, originY: Double(dh - h) / 2,
                                        width: Double(w), height: Double(h), znear: 0, zfar: 1))
        encoder.setRenderPipelineState(presenter)
        encoder.setFragmentTexture(presented, index: 0)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
        inFlight = true
        let lease = CaptureLease(image: sample.image, view: reference, previousImage: previous?.image, previousView: earlier)
        let wasGenerated = generated != nil
        let cut = generated.map { CutReadback(buffer: $0.cut) }
        let arrival = sample.arrival
        drawable.addPresentedHandler { [weak self, cut] drawable in
            let when = drawable.presentedTime
            guard when > 0, when.isFinite else { return }
            let kind = cut?.buffer.contents().load(as: UInt32.self)
            DispatchQueue.main.async {
                guard let self, !self.closing else { return }
                if kind == 0 { self.generatedCount += 1 }
                else if kind == 1 { self.holdCount += 1 }
                else if kind == nil { self.nativeCount += 1 }
                if self.firstPresented == nil { self.firstPresented = when }
                let duration = max(1, when - (self.firstPresented ?? when))
                let counts = self.frames.counts
                self.latency = (when - arrival) * 1000
                self.hud.stringValue = String(format: "%.0f orig/s · %.0f exib/s · FG %d · perdas %d · %.1f ms",
                                              Double(self.nativeCount) / duration,
                                              Double(self.nativeCount + self.generatedCount + self.holdCount) / duration,
                                              self.generatedCount, counts.replaced, self.latency)
                if let smoke = self.smoke, self.nativeCount + self.generatedCount + self.holdCount >= smoke {
                    print("PASS capture originals=\(self.nativeCount) generated=\(self.generatedCount) holds=\(self.holdCount) spatial-commands=\(self.scaledCount)")
                    self.window.close()
                }
            }
        }
        command.addCompletedHandler { [weak self] result in
            withExtendedLifetime(lease) {}
            let successful = result.status == .completed
            let elapsed = result.gpuEndTime - result.gpuStartTime
            DispatchQueue.main.async {
                guard let self else { return }
                self.inFlight = false
                if !successful {
                    if wasGenerated {
                        self.generation = false
                        self.pacer.reset()
                        self.needsRedraw = true
                        return
                    }
                    self.view.isPaused = true
                    self.window.title = "WEX Capture Preview — GPU error"
                    if self.smoke != nil { exit(1) }
                    return
                }
                if wasGenerated, elapsed > 0 { self.synthesisGPU = 0.7 * self.synthesisGPU + 0.3 * elapsed }
            }
        }
        if let at, at > CACurrentMediaTime() { command.present(drawable, atTime: at) }
        else { command.present(drawable) }
        command.commit()
        return wasGenerated
    }
}

@main
struct CapturePreview {
    @MainActor private static var preview: Preview?

    @MainActor static func main() {
        let args = CommandLine.arguments
        let app = NSApplication.shared
        app.setActivationPolicy(.regular)
        Task { @MainActor in
            do {
                guard args.count == 1 || (args.count == 2 && args[1] == "--list") || args.count == 4
                    || ((6...7).contains(args.count) && args[4] == "--smoke") else {
                    throw MotionFailure("Usage: wex-capture --list | wex-capture window-id spatial.metallib filter [--smoke frames]")
                }
                if args.count == 1 {
                    NSApp.activate(ignoringOtherApps: true)
                } else if !CGPreflightScreenCaptureAccess() {
                    throw MotionFailure("Screen Recording access is required for this app")
                }
                let content = try await SCShareableContent.excludingDesktopWindows(true, onScreenWindowsOnly: true)
                let windows = content.windows.filter {
                    guard let owner = $0.owningApplication else { return false }
                    let ownBundle = Bundle.main.bundleIdentifier
                    return owner.processID != ProcessInfo.processInfo.processIdentifier
                        && (ownBundle == nil || owner.bundleIdentifier != ownBundle)
                        && $0.frame.width > 1 && $0.frame.height > 1 && $0.windowLayer == 0
                }
                if args.count == 2 {
                    for window in windows {
                        print("\(window.windowID)\t\(window.owningApplication?.applicationName ?? "")\t\(window.title ?? "")")
                    }
                    exit(0)
                }
                let source: SCWindow
                let library: URL
                let filter: SpatialFilter
                if args.count == 1 {
                    guard let resource = Bundle.main.url(forResource: "Motion", withExtension: "metallib"),
                          !windows.isEmpty else {
                        throw MotionFailure("Nenhuma janela disponível. Verifique a permissão de gravação de tela.")
                    }
                    let picker = NSPopUpButton(frame: NSRect(x: 0, y: 0, width: 420, height: 30))
                    picker.addItems(withTitles: windows.map { "\($0.owningApplication?.applicationName ?? "") — \($0.title ?? "") [\($0.windowID)]" })
                    let alert = NSAlert()
                    alert.messageText = "Selecionar janela"
                    alert.accessoryView = picker
                    alert.addButton(withTitle: "Abrir")
                    alert.addButton(withTitle: "Cancelar")
                    guard alert.runModal() == .alertFirstButtonReturn, picker.indexOfSelectedItem >= 0 else { exit(0) }
                    source = windows[picker.indexOfSelectedItem]
                    library = resource
                    filter = .easu
                } else {
                    guard let id = UInt32(args[1]), let selected = windows.first(where: { $0.windowID == id }),
                          let requested = SpatialFilter(rawValue: args[3]) else {
                        throw MotionFailure("Select a window from --list and a spatial filter")
                    }
                    source = selected
                    library = URL(fileURLWithPath: args[2])
                    filter = requested
                }
                guard let device = MTLCreateSystemDefaultDevice() else { throw MotionFailure("Metal indisponível") }
                var smoke: Int?
                if args.count >= 6 {
                    guard let count = Int(args[5]), (1...600).contains(count) else {
                        throw MotionFailure("Smoke frames must be an integer from 1 to 600")
                    }
                    smoke = count
                }
                let session = try Preview(device: device, library: library,
                                          filter: filter, sourceSize: source.frame.size, smoke: smoke,
                                          generate: args.last == "--fg")
                preview = session
                try await session.start(window: source)
            } catch {
                if args.count == 1 {
                    let alert = NSAlert(error: error)
                    alert.runModal()
                }
                fputs("\(error)\n", stderr)
                exit(1)
            }
        }
        app.run()
    }
}
