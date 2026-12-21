import AppKit
import CoreMedia
import CoreVideo
import MetalKit
import ScreenCaptureKit
#if WEX_GRAPHICS
import WEXGraphics
#endif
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
    private var statuses: [Int: Int] = [:]
    private var intervals: [Double] = []
    private var previousPTS: Double?

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer, of type: SCStreamOutputType) {
        guard type == .screen, sample.isValid,
              let attachments = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false)
                as? [[SCStreamFrameInfo: Any]],
              let raw = attachments.first?[.status] as? Int else { return }
        lock.lock()
        defer { lock.unlock() }
        statuses[raw, default: 0] += 1
        guard SCFrameStatus(rawValue: raw) == .complete, let image = sample.imageBuffer else { return }
        let pts = sample.presentationTimeStamp.seconds
        if let previousPTS, pts > previousPTS, intervals.count < 8192 { intervals.append((pts - previousPTS) * 1000) }
        self.previousPTS = pts
        received += 1
        if latest != nil { replaced += 1 }
        latest = Frame(image: image, pts: sample.presentationTimeStamp.seconds, arrival: CACurrentMediaTime())
    }

    var hasFrame: Bool {
        lock.lock()
        defer { lock.unlock() }
        return latest != nil
    }

    func take() -> Frame? {
        lock.lock()
        defer {
            latest = nil
            lock.unlock()
        }
        return latest
    }

    func evidence() -> [String: Any] {
        lock.lock()
        defer { lock.unlock() }
        return ["complete": received, "replaced": replaced, "status": Dictionary(uniqueKeysWithValues: statuses.map { (String($0.key), $0.value) }),
                "ptsIntervalsMs": intervals]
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

private enum CaptureSource {
    case window(SCWindow)
    case application(SCRunningApplication, SCDisplay)
    case display(SCDisplay)

    var owner: pid_t? {
        switch self {
        case .window(let window): return window.owningApplication?.processID
        case .application(let application, _): return application.processID
        case .display: return nil
        }
    }

    var profileKey: String? {
        let application: SCRunningApplication?
        switch self {
        case .window(let window): application = window.owningApplication
        case .application(let owner, _): application = owner
        case .display: return nil
        }
        guard let identifier = application?.bundleIdentifier, !identifier.isEmpty else { return nil }
        return "CaptureProfile." + identifier
    }

    var size: CGSize {
        switch self {
        case .window(let window): return window.frame.size
        case .application(_, let display), .display(let display): return display.frame.size
        }
    }

    var selector: String {
        switch self {
        case .window(let window): return String(window.windowID)
        case .application(let owner, let display): return "app:\(owner.processID):\(display.displayID)"
        case .display(let display): return "display:\(display.displayID)"
        }
    }

    var title: String {
        switch self {
        case .window(let window):
            return "Janela · \(window.owningApplication?.applicationName ?? "") · \(window.title ?? "") [\(window.windowID)]"
        case .application(let application, let display):
            return "App · \(application.applicationName) · tela \(display.displayID)"
        case .display(let display):
            return "Monitor · \(display.width) × \(display.height) [\(display.displayID)]"
        }
    }

    func filter(previewWindowNumber: Int) async throws -> SCContentFilter {
        switch self {
        case .window(let window):
            return SCContentFilter(desktopIndependentWindow: window)
        case .application(let application, let display):
            return SCContentFilter(display: display, including: [application], exceptingWindows: [])
        case .display(let display):
            let current = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: false)
            let pid = ProcessInfo.processInfo.processIdentifier
            guard let ownApp = current.applications.first(where: { $0.processID == pid }) else {
                throw MotionFailure("O monitor só pode ser capturado após excluir a janela de saída.")
            }
            let ownWindows = current.windows.filter {
                $0.owningApplication?.processID == pid || Int($0.windowID) == previewWindowNumber
            }
            // exceptingWindows reverses application membership, so leave it
            // empty: every window of the preview process stays excluded.
            guard !ownWindows.isEmpty else { throw MotionFailure("A janela de prévia ainda não está disponível para exclusão.") }
            return SCContentFilter(display: display, excludingApplications: [ownApp], exceptingWindows: [])
        }
    }
}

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
    private var bypassed = false
    private let source: CaptureSource
    private let profileKey: String?
    private var destinationScreens: [NSScreen] = []
    private var sourceStopped = false
    private var cappedSource: Bool
    private var config: SCStreamConfiguration?
    private var configuring = false
    private var unchangedCount = 0
    private var onClose: (() -> Void)?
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
    private var eligiblePairs = 0
    private var attemptedPairs = 0
    private var observedNative = 0
    private var gaps: [Double] = []
    private var timings: [[Double]] = []

    init(device: MTLDevice, library: URL, filter: SpatialFilter, source: CaptureSource, smoke: Int?, generate: Bool = false, source30: Bool = false, onClose: (() -> Void)? = nil) throws {
        self.smoke = smoke
        self.source = source
        self.onClose = onClose
        profileKey = smoke == nil ? source.profileKey : nil
        let profile = profileKey.flatMap { UserDefaults.standard.dictionary(forKey: $0) }
        cappedSource = profile?["source30"] as? Bool ?? source30
        generation = profile?["generation"] as? Bool ?? generate
        scaling = profile?["scaling"] as? Bool ?? true
        fullFlow = profile?["fullFlow"] as? Bool ?? false
        let sourceSize = source.size
        guard let queue = device.makeCommandQueue() else {
            throw MotionFailure("Could not create preview command queue")
        }
#if WEX_GRAPHICS
        let engine = ProcessInfo.processInfo.environment["WEX_MOTION_POOL"] == "1"
            ? try? GraphicsEngine(device: device) : nil
        self.queue = engine?.queue ?? queue
#else
        self.queue = queue
#endif
        self.filter = filter
        let shaders = try device.makeLibrary(URL: library)
        scaler = try SpatialScaler(device: device, library: shaders)
#if WEX_GRAPHICS
        if let engine {
            core = try MotionCore(device: device, library: shaders, graphics: engine)
        } else {
            core = try? MotionCore(device: device, library: shaders)
        }
#else
        core = try? MotionCore(device: device, library: shaders)
#endif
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
        view.isPaused = true
        window.contentView = view
        window.delegate = self
        window.title = "WEX Motion"
        window.collectionBehavior.insert(.fullScreenPrimary)
        let bar = NSTitlebarAccessoryViewController()
        let fg = NSButton(checkboxWithTitle: "2× Frame Generation", target: self, action: #selector(toggleGeneration(_:)))
        fg.state = generation ? .on : .off
        fg.isEnabled = core != nil
        let sr = NSButton(checkboxWithTitle: "Super Resolution", target: self, action: #selector(toggleScaling(_:)))
        sr.state = scaling ? .on : .off
        let quality = NSPopUpButton()
        quality.addItems(withTitles: ["Baixa latência", "Qualidade"])
        quality.selectItem(at: fullFlow ? 1 : 0)
        quality.target = self
        quality.action = #selector(selectQuality(_:))
        let sourceRate = NSButton(checkboxWithTitle: "Fonte 30 fps", target: self, action: #selector(toggleSourceRate(_:)))
        sourceRate.toolTip = "Ative apenas se a fonte reproduzir cerca de 30 fps."
        sourceRate.state = cappedSource ? .on : .off
        let bypass = NSButton(checkboxWithTitle: "Bypass", target: self, action: #selector(toggleBypass(_:)))
        bypass.keyEquivalent = "b"
        bypass.keyEquivalentModifierMask = [.command, .shift]
        let origin = NSButton(title: "Origem", target: self, action: #selector(activateSource))
        origin.isEnabled = source.owner != nil
        let screens = NSScreen.screens
        destinationScreens = screens
        let output = NSPopUpButton()
        output.addItems(withTitles: screens.enumerated().map { "\($0.offset + 1). \($0.element.localizedName)" })
        output.target = self
        output.action = #selector(moveOutput(_:))
        output.isHidden = screens.count < 2
        let stack = NSStackView(views: [fg, sr, quality, sourceRate, bypass, output, origin, hud])
        stack.edgeInsets = NSEdgeInsets(top: 5, left: 8, bottom: 5, right: 8)
        stack.frame.size = NSSize(width: 690, height: 34)
        hud.font = .monospacedDigitSystemFont(ofSize: 11, weight: .regular)
        bar.layoutAttribute = .bottom
        bar.view = stack
        window.addTitlebarAccessoryViewController(bar)
        window.center()
    }

    private func saveProfile() {
        guard let profileKey else { return }
        UserDefaults.standard.set(["source30": cappedSource, "generation": generation,
                                   "scaling": scaling, "fullFlow": fullFlow], forKey: profileKey)
    }

    @objc private func toggleGeneration(_ sender: NSButton) {
        generation = sender.state == .on
        pacer.reset()
        saveProfile()
    }

    @objc private func toggleScaling(_ sender: NSButton) {
        scaling = sender.state == .on
        needsRedraw = true
        saveProfile()
    }

    @objc private func selectQuality(_ sender: NSPopUpButton) {
        fullFlow = sender.indexOfSelectedItem == 1
        saveProfile()
    }

    @objc private func toggleSourceRate(_ sender: NSButton) {
        guard let stream, let config, !sourceStopped, !configuring else {
            sender.state = cappedSource ? .on : .off
            return
        }
        let requested = sender.state == .on
        configuring = true
        sender.isEnabled = false
        config.minimumFrameInterval = CMTime(value: 1, timescale: requested ? 30 : 60)
        Task {
            defer {
                configuring = false
                sender.isEnabled = !sourceStopped
                sender.state = cappedSource ? .on : .off
            }
            do {
                try await stream.updateConfiguration(config)
                cappedSource = requested
                pacer.reset()
                saveProfile()
            } catch {
                config.minimumFrameInterval = CMTime(value: 1, timescale: cappedSource ? 30 : 60)
                hud.stringValue = "Não foi possível alterar a cadência da captura."
            }
        }
    }

    @objc private func toggleBypass(_ sender: NSButton) {
        bypassed = sender.state == .on
        pacer.reset()
        needsRedraw = true
    }

    @objc private func activateSource() {
        if let owner = source.owner { NSRunningApplication(processIdentifier: owner)?.activate() }
    }

    @objc private func moveOutput(_ sender: NSPopUpButton) {
        guard destinationScreens.indices.contains(sender.indexOfSelectedItem),
              !window.styleMask.contains(.fullScreen) else { return }
        let screen = destinationScreens[sender.indexOfSelectedItem]
        let bounds = screen.visibleFrame
        let size = NSSize(width: min(window.frame.width, bounds.width), height: min(window.frame.height, bounds.height))
        window.setFrame(NSRect(x: bounds.midX - size.width / 2, y: bounds.midY - size.height / 2,
                               width: size.width, height: size.height), display: true)
    }

    func windowDidChangeScreen(_ notification: Notification) {
        view.preferredFramesPerSecond = window.screen?.maximumFramesPerSecond ?? 60
        pacer.reset()
        needsRedraw = true
    }

    func start() async throws {
        let config = SCStreamConfiguration()
        // Make the preview discoverable before resolving own-app exclusion.
        if case .display = source { window.orderFront(nil) }
        let selection = try await source.filter(previewWindowNumber: window.windowNumber)
        let pixels = selection.contentRect.size
        let ratio = min(Double(selection.pointPixelScale), 3840 / pixels.width, 2160 / pixels.height)
        config.width = max(1, Int(pixels.width * ratio))
        config.height = max(1, Int(pixels.height * ratio))
        config.pixelFormat = kCVPixelFormatType_32BGRA
        config.minimumFrameInterval = CMTime(value: 1, timescale: cappedSource ? 30 : 60)
        // One mailbox frame, two retained pair inputs and a surface for
        // ScreenCaptureKit can overlap. Keep one extra capture surface.
        config.queueDepth = 5
        config.showsCursor = false
        let capture = SCStream(filter: selection, configuration: config, delegate: self)
        try capture.addStreamOutput(frames, type: .screen,
                                    sampleHandlerQueue: DispatchQueue(label: "wex.capture.latest"))
        stream = capture
        self.config = config
        try await capture.startCapture()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        view.isPaused = false
    }

    nonisolated func stream(_ stream: SCStream, didStopWithError error: Error) {
        DispatchQueue.main.async { [weak self] in
            guard let self, !self.closing else { return }
            fputs("Screen capture stopped: \(error)\n", stderr)
            self.sourceStopped = true
            self.view.isPaused = true
            self.window.title = "WEX Motion — Fonte encerrada"
        }
    }

    func windowWillClose(_ notification: Notification) {
        closing = true
        view.isPaused = true
        let capture = stream
        Task {
            if !sourceStopped { try? await capture?.stopCapture() }
            if let onClose { onClose() }
            else { NSApp.terminate(nil) }
        }
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {
        needsRedraw = true
    }

    func draw(in view: MTKView) {
        guard !closing, !inFlight, !sourceStopped,
              pending != nil || frames.hasFrame || (needsRedraw && last != nil),
              let drawable = view.currentDrawable, let pass = view.currentRenderPassDescriptor,
              let command = queue.makeCommandBuffer() else { return }
        let arrived = pending == nil ? frames.take() : nil
        let isNewPresentation = pending != nil || arrived != nil
        let now = CACurrentMediaTime()
        let previous = last
        var plan: FramePacer.Pair?
        if let pending {
            last = pending.0
            needsRedraw = true
        } else if let current = arrived {
            last = current
            needsRedraw = true
            if generation, !bypassed, previous != nil {
                let refresh = Double(window.screen?.maximumFramesPerSecond ?? 60)
                if let previous, current.pts.isFinite, previous.pts.isFinite, gaps.count < 8192 { gaps.append((current.pts - previous.pts) * 1000) }
                if case let .pair(pair) = pacer.observe(pts: current.pts, host: now, rate: 1, refresh: refresh, variableCadence: true) {
                    eligiblePairs += 1
                    if OriginalPriority.admitMidpoint(now: now, pendingPresentations: 0, queuedOriginalDue: false,
                                                       originalAt: pair.originalAt, estimatedGPU: synthesisGPU) {
                        plan = pair
                    }
                } else { observedNative += 1 }
            }
        }
        guard let last else { return }
        do {
            if plan != nil { attemptedPairs += 1 }
            let generated = try drawFrame(last, previous: plan == nil ? nil : previous,
                                          at: plan?.midpointAt ?? pending?.1,
                                          drawable: drawable, pass: pass, command: command,
                                          measure: isNewPresentation)
            pending = generated ? plan.map { (last, $0.originalAt) } : nil
            needsRedraw = false
        } catch {
            if generation {
                generation = false
                if isNewPresentation { pending = (last, CACurrentMediaTime()) }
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
        drawable: CAMetalDrawable, pass: MTLRenderPassDescriptor, command: MTLCommandBuffer, measure: Bool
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
        if scaling, !bypassed, fit > 1, w <= 3840, h <= 2160 {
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
            guard measure, when > 0, when.isFinite else { return }
            let kind = cut?.buffer.contents().load(as: UInt32.self)
            DispatchQueue.main.async {
                guard let self, !self.closing else { return }
                if kind == 0 { self.generatedCount += 1 }
                else if kind == 1 { self.holdCount += 1 }
                else if kind == 2 { self.unchangedCount += 1 }
                else if kind == nil { self.nativeCount += 1 }
                if self.firstPresented == nil { self.firstPresented = when }
                let duration = max(1, when - (self.firstPresented ?? when))
                let counts = self.frames.counts
                self.latency = (when - arrival) * 1000
                self.hud.stringValue = String(format: "%.0f orig/s · %.0f exib/s · FG %d · perdas %d · %.1f ms",
                                              Double(self.nativeCount) / duration,
                                              Double(self.nativeCount + self.generatedCount + self.holdCount + self.unchangedCount) / duration,
                                              self.generatedCount, counts.replaced, self.latency)
                if self.smoke != nil, self.timings.count < 8192 {
                    self.timings.append([Double(kind ?? 3), when, arrival])
                }
                if let smoke = self.smoke, self.nativeCount + self.generatedCount + self.holdCount + self.unchangedCount >= smoke {
                    print("PASS capture originals=\(self.nativeCount) generated=\(self.generatedCount) holds=\(self.holdCount) spatial-commands=\(self.scaledCount) unchanged=\(self.unchangedCount)")
                    let evidence: [String: Any] = ["capture": self.frames.evidence(), "native": self.nativeCount,
                                                   "generated": self.generatedCount, "sceneHolds": self.holdCount, "unchangedSamples": self.unchangedCount,
                                                   "eligiblePairs": self.eligiblePairs, "attemptedPairs": self.attemptedPairs,
                                                   "rejectedCadence": self.observedNative, "consumedIntervalsMs": self.gaps,
                                                   "presentationsKindHostArrival": self.timings]
                    if let json = try? JSONSerialization.data(withJSONObject: evidence, options: [.sortedKeys]) {
                        print(String(decoding: json, as: UTF8.self))
                    }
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
                    self.window.title = "WEX Motion — Erro na GPU"
                    if self.smoke != nil { exit(1) }
                    return
                }
                if wasGenerated, elapsed > 0 {
                    self.synthesisGPU = 0.7 * self.synthesisGPU + 0.3 * elapsed
                }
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
        launch(args)
        app.run()
    }

    @MainActor private static func launch(_ args: [String]) {
        Task { @MainActor in
            do {
                let listing = args.count == 2 ? args[1] : nil
                guard args.count == 1 || listing == "--list" || listing == "--list-sources" || args.count == 4
                    || ((6...8).contains(args.count) && args[4] == "--smoke"
                        && args.dropFirst(6).allSatisfy { ["--fg", "--source-30"].contains($0) }) else {
                    throw MotionFailure("Usage: wex-capture --list-sources | wex-capture source-id spatial.metallib filter [--smoke frames [--fg] [--source-30]]")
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
                if listing == "--list" {
                    for window in windows {
                        print("\(window.windowID)\t\(window.owningApplication?.applicationName ?? "")\t\(window.title ?? "")")
                    }
                    exit(0)
                }
                var sources = windows.map(CaptureSource.window)
                // Associate an app with each monitor on which it owns a
                // visible window. ScreenCaptureKit collects the app only there.
                for display in content.displays {
                    var included: Set<pid_t> = []
                    for window in windows where display.frame.intersects(window.frame) {
                        guard let owner = window.owningApplication, included.insert(owner.processID).inserted else { continue }
                        sources.append(.application(owner, display))
                    }
                }
                sources += content.displays.map(CaptureSource.display)
                if listing == "--list-sources" {
                    for source in sources { print("\(source.selector)\t\(source.title)") }
                    exit(0)
                }
                let source: CaptureSource
                let library: URL
                let filter: SpatialFilter
                if args.count == 1 {
                    guard let resource = Bundle.main.url(forResource: "Motion", withExtension: "metallib"),
                          !windows.isEmpty || !content.displays.isEmpty else {
                        throw MotionFailure("Nenhuma janela disponível. Verifique a permissão de gravação de tela.")
                    }
                    let picker = NSPopUpButton(frame: NSRect(x: 0, y: 0, width: 420, height: 30))
                    picker.addItems(withTitles: sources.map(\.title))
                    let alert = NSAlert()
                    alert.messageText = "Selecionar fonte"
                    alert.accessoryView = picker
                    alert.addButton(withTitle: "Abrir")
                    alert.addButton(withTitle: "Cancelar")
                    guard alert.runModal() == .alertFirstButtonReturn, picker.indexOfSelectedItem >= 0 else { exit(0) }
                    source = sources[picker.indexOfSelectedItem]
                    library = resource
                    filter = .easu
                } else {
                    guard let selected = sources.first(where: { $0.selector == args[1] }),
                          let requested = SpatialFilter(rawValue: args[3]) else {
                        throw MotionFailure("Select a source from --list-sources and a spatial filter")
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
                let reopen: (() -> Void)? = args.count == 1 ? { launch(args) } : nil
                let session = try Preview(device: device, library: library,
                                          filter: filter, source: source, smoke: smoke,
                                          generate: args.dropFirst(6).contains("--fg"),
                                          source30: args.dropFirst(6).contains("--source-30"), onClose: reopen)
                preview = session
                try await session.start()
            } catch {
                if args.count == 1 {
                    let alert = NSAlert(error: error)
                    alert.runModal()
                }
                fputs("\(error)\n", stderr)
                exit(1)
            }
        }
    }
}
