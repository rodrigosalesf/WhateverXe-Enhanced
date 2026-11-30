// Bounded, opt-in, windowed Metal clear probe. No driver or display writes.
import AppKit
import MetalKit
import CoreVideo
import QuartzCore
import CoreGraphics

final class Probe: NSObject, MTKViewDelegate {
    private let lock = NSLock()
    private var presentations: [Int: Double] = [:]
    private var gpuMilliseconds: [Int: Double] = [:]
    private var errors = 0
    private let queue: MTLCommandQueue
    private let started: Double
    private let configured: Double
    private let registry: UInt64
    private var attempts = 0
    private var submitted = 0
    private var stopped = false
    private let limit = 90
    private var window: NSWindow?
    private var display: CGDirectDisplayID = 0
    private var refreshNumerator: Int32 = 0
    private var refreshDenominator: Int64 = 0

    init(queue: MTLCommandQueue, device: MTLDevice, started: Double) {
        self.queue = queue
        self.started = started
        self.configured = CACurrentMediaTime()
        self.registry = device.registryID
    }

    func start(device: MTLDevice) -> Bool {
        guard let screen = NSScreen.screens.first(where: { screen in
            guard let number = screen.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber else {
                return false
            }
            return CGDisplayIsBuiltin(number.uint32Value) != 0
        }), let number = screen.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber else {
            return false
        }
        display = number.uint32Value
        var link: CVDisplayLink?
        if CVDisplayLinkCreateWithCGDisplay(display, &link) == kCVReturnSuccess, let link = link {
            let period = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(link)
            if period.timeValue > 0 && period.timeScale > 0 && period.flags == 0 {
                refreshNumerator = period.timeScale
                refreshDenominator = period.timeValue
            }
        }
        let frame = NSRect(x: screen.visibleFrame.midX - 320,
                           y: screen.visibleFrame.midY - 180, width: 640, height: 360)
        let w = NSWindow(contentRect: frame, styleMask: [.titled],
                         backing: .buffered, defer: false, screen: screen)
        w.title = "WhateverXe — bounded presentation probe"
        let view = MTKView(frame: NSRect(x: 0, y: 0, width: 640, height: 360), device: device)
        view.colorPixelFormat = .bgra8Unorm
        view.preferredFramesPerSecond = 60 // scheduling hint, not a display mode change
        view.isPaused = true
        view.delegate = self
        w.contentView = view
        window = w
        w.makeKeyAndOrderFront(nil)
        NSApplication.shared.activate(ignoringOtherApps: true)
        view.isPaused = false
        DispatchQueue.main.asyncAfter(deadline: .now() + 6) { [weak self, weak view] in
            if let self = self, let view = view { self.stop(view) }
        }
        return true
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}

    func draw(in view: MTKView) {
        guard !stopped else { return }
        attempts += 1
        defer { if attempts >= limit { stop(view) } }
        view.clearColor = MTLClearColorMake(attempts % 2 == 0 ? 0.24 : 0.25, 0.25, 0.26, 1)
        guard let pass = view.currentRenderPassDescriptor, let drawable = view.currentDrawable,
              let command = queue.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { return }
        encoder.endEncoding()
        let index = submitted
        submitted += 1
        drawable.addPresentedHandler { [weak self] presented in
            guard let self = self else { return }
            self.lock.lock()
            self.presentations[index] = presented.presentedTime
            self.lock.unlock()
        }
        command.addCompletedHandler { [weak self] buffer in
            guard let self = self else { return }
            self.lock.lock()
            if buffer.status != .completed { self.errors += 1 }
            else if buffer.gpuStartTime > 0 && buffer.gpuEndTime >= buffer.gpuStartTime {
                self.gpuMilliseconds[index] = (buffer.gpuEndTime - buffer.gpuStartTime) * 1000
            }
            self.lock.unlock()
        }
        command.present(drawable)
        command.commit()
    }

    private func stop(_ view: MTKView) {
        guard !stopped else { return }
        stopped = true
        view.isPaused = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [weak self] in self?.finish() }
    }

    private func finish() {
        lock.lock()
        let rows = (0..<submitted).map { index -> [String: Any] in
            var row: [String: Any] = ["index": index]
            if let stamp = presentations[index] { row["presented_s"] = stamp }
            if let gpu = gpuMilliseconds[index] { row["gpu_ms"] = gpu }
            return row
        }
        let errorCount = errors
        lock.unlock()
        let sameDisplay = window?.screen.flatMap {
            ($0.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value
        } == display
        let mode = CGDisplayCopyDisplayMode(display)
        let output: [String: Any] = [
            "schema": 1, "workload": "windowed-clear-v1", "started_s": started,
            "queue_ready_s": configured, "attempts": attempts, "submitted": submitted,
            "command_errors": errorCount, "same_display": sameDisplay,
            "registry_id": String(registry), "vendor": CGDisplayVendorNumber(display),
            "product": CGDisplayModelNumber(display), "width": mode?.pixelWidth ?? 0,
            "height": mode?.pixelHeight ?? 0, "refresh_hz": mode?.refreshRate ?? 0,
            "refresh": ["numerator": Int64(refreshNumerator), "denominator": refreshDenominator],
            "rows": rows
        ]
        do {
            let data = try JSONSerialization.data(withJSONObject: output, options: [.prettyPrinted, .sortedKeys])
            print(String(decoding: data, as: UTF8.self))
            exit(errorCount == 0 && submitted > 0 && sameDisplay ? 0 : 1)
        } catch { exit(1) }
    }
}

guard CommandLine.arguments.dropFirst() == ["--run"] else {
    FileHandle.standardError.write(Data("Opt-in only: e6_ui_probe --run\n".utf8))
    exit(2)
}
let started = CACurrentMediaTime()
let app = NSApplication.shared
app.setActivationPolicy(.regular)
guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue() else { exit(1) }
let probe = Probe(queue: queue, device: device, started: started)
guard probe.start(device: device) else { exit(1) }
app.run()
withExtendedLifetime(probe) {}
