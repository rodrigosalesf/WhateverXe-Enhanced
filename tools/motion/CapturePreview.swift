import AppKit
import CoreMedia
import CoreVideo
import MetalKit
import ScreenCaptureKit

private final class CaptureFrames: NSObject, SCStreamOutput {
    private let lock = NSLock()
    private var latest: CVPixelBuffer?

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer, of type: SCStreamOutputType) {
        guard type == .screen, sample.isValid, let image = sample.imageBuffer,
              let attachments = CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false)
                as? [[SCStreamFrameInfo: Any]],
              let raw = attachments.first?[.status] as? Int,
              SCFrameStatus(rawValue: raw) == .complete else { return }
        lock.lock()
        latest = image
        lock.unlock()
    }

    func take() -> CVPixelBuffer? {
        lock.lock()
        defer {
            latest = nil
            lock.unlock()
        }
        return latest
    }
}

// The Metal completion queue only releases these retained Core Video owners.
private struct CaptureLease: @unchecked Sendable {
    let image: CVPixelBuffer
    let view: CVMetalTexture
}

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
    private let view: MTKView
    private let window: NSWindow
    private var stream: SCStream?
    private var scaled: MTLTexture?
    private var inFlight = false
    private var last: CVPixelBuffer?
    private var needsRedraw = true
    private var closing = false
    private let smoke: Int?
    private var completed = 0
    private var scaledCount = 0

    init(device: MTLDevice, library: URL, filter: SpatialFilter, sourceSize: CGSize, smoke: Int?) throws {
        self.smoke = smoke
        guard let queue = device.makeCommandQueue() else {
            throw MotionFailure("Could not create preview command queue")
        }
        self.queue = queue
        self.filter = filter
        scaler = try SpatialScaler(device: device, library: device.makeLibrary(URL: library))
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
        window.title = "WEX Capture Preview"
        window.center()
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
        if let current = frames.take() {
            last = current
            needsRedraw = true
        }
        guard needsRedraw, let last, let drawable = view.currentDrawable,
              let pass = view.currentRenderPassDescriptor, let command = queue.makeCommandBuffer() else { return }
        do {
            try drawFrame(last, drawable: drawable, pass: pass, command: command)
            needsRedraw = false
        } catch {
            fputs("Capture preview rendering stopped: \(error)\n", stderr)
            view.isPaused = true
            window.title = "WEX Capture Preview — Rendering stopped"
        }
    }

    private func drawFrame(
        _ image: CVPixelBuffer, drawable: CAMetalDrawable,
        pass: MTLRenderPassDescriptor, command: MTLCommandBuffer
    ) throws {
        let width = CVPixelBufferGetWidth(image)
        let height = CVPixelBufferGetHeight(image)
        var reference: CVMetalTexture?
        let attributes = [kCVMetalTextureUsage as String: MTLTextureUsage.shaderRead.rawValue] as CFDictionary
        guard CVPixelBufferGetIOSurface(image) != nil,
              CVMetalTextureCacheCreateTextureFromImage(kCFAllocatorDefault, cache, image, attributes,
                                                        .bgra8Unorm, width, height, 0, &reference) == kCVReturnSuccess,
              let reference, let input = CVMetalTextureGetTexture(reference) else {
            throw MotionFailure("Window frame does not have a compatible IOSurface")
        }
        let dw = drawable.texture.width, dh = drawable.texture.height
        let fit = min(Double(dw) / Double(width), Double(dh) / Double(height))
        let w = max(1, Int((fit * Double(width)).rounded()))
        let h = max(1, Int((fit * Double(height)).rounded()))
        var presented = input
        if fit > 1, w <= 3840, h <= 2160 {
            if scaled?.width != w || scaled?.height != h {
                let options = MTLTextureDescriptor.texture2DDescriptor(
                    pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false
                )
                options.storageMode = .private
                options.usage = [.shaderRead, .shaderWrite]
                scaled = queue.device.makeTexture(descriptor: options)
            }
            if let scaled {
                try scaler.encode(filter, input: input, output: scaled, in: command)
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
        let lease = CaptureLease(image: image, view: reference)
        command.addCompletedHandler { [weak self] result in
            withExtendedLifetime(lease) {}
            let successful = result.status == .completed
            DispatchQueue.main.async {
                guard let self else { return }
                self.inFlight = false
                if !successful {
                    self.view.isPaused = true
                    self.window.title = "WEX Capture Preview — GPU error"
                    if self.smoke != nil { exit(1) }
                    return
                }
                self.completed += 1
                if let smoke = self.smoke, self.completed >= smoke {
                    print("PASS capture commands=\(self.completed) spatial-commands=\(self.scaledCount)")
                    self.window.close()
                }
            }
        }
        command.present(drawable)
        command.commit()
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
                guard (args.count == 2 && args[1] == "--list") || args.count == 4
                    || (args.count == 6 && args[4] == "--smoke") else {
                    throw MotionFailure("Usage: wex-capture --list | wex-capture window-id spatial.metallib filter [--smoke frames]")
                }
                guard CGPreflightScreenCaptureAccess() else {
                    throw MotionFailure("Screen Recording access is required for this app")
                }
                let content = try await SCShareableContent.excludingDesktopWindows(true, onScreenWindowsOnly: true)
                let windows = content.windows.filter {
                    guard let owner = $0.owningApplication else { return false }
                    return owner.processID != ProcessInfo.processInfo.processIdentifier
                        && $0.frame.width > 1 && $0.frame.height > 1 && $0.windowLayer == 0
                }
                if args.count == 2 {
                    for window in windows {
                        print("\(window.windowID)\t\(window.owningApplication?.applicationName ?? "")\t\(window.title ?? "")")
                    }
                    exit(0)
                }
                guard let id = UInt32(args[1]), let source = windows.first(where: { $0.windowID == id }),
                      let filter = SpatialFilter(rawValue: args[3]), let device = MTLCreateSystemDefaultDevice() else {
                    throw MotionFailure("Select a visible window listed by --list and a supported spatial filter")
                }
                var smoke: Int?
                if args.count == 6 {
                    guard let count = Int(args[5]), (1...600).contains(count) else {
                        throw MotionFailure("Smoke frames must be an integer from 1 to 600")
                    }
                    smoke = count
                }
                let session = try Preview(device: device, library: URL(fileURLWithPath: args[2]),
                                          filter: filter, sourceSize: source.frame.size, smoke: smoke)
                preview = session
                try await session.start(window: source)
            } catch {
                fputs("\(error)\n", stderr)
                exit(1)
            }
        }
        app.run()
    }
}
