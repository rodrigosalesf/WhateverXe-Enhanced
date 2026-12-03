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
    private var outstanding = 0
    private var peakOutstanding = 0
    private var admissionSkips = 0
    private var committedAt: [Int: Double] = [:]
    private var drawableWait: [Int: Double] = [:]
    private var completedAt: [Int: Double] = [:]
    private var drawableAcquireMilliseconds: [Int: Double] = [:]
    private var commandSetupMilliseconds: [Int: Double] = [:]
    private var postSetupMilliseconds: [Int: Double] = [:]
    private var kernelScheduleMilliseconds: [Int: Double] = [:]
    private var completionLockMilliseconds: [Int: Double] = [:]
    private let maxInFlight: Int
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

    init(queue: MTLCommandQueue, device: MTLDevice, started: Double, maxInFlight: Int) {
        self.maxInFlight = maxInFlight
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
        // Never block the UI thread waiting on a GPU fence. Cap only this probe's
        // submitted command buffers; this is not the compositor's swap-chain depth.
        lock.lock()
        let saturated = maxInFlight > 0 && outstanding >= maxInFlight
        if saturated { admissionSkips += 1 }
        lock.unlock()
        guard !saturated else { return }
        let acquireStarted = CACurrentMediaTime()
        view.clearColor = MTLClearColorMake(attempts % 2 == 0 ? 0.24 : 0.25, 0.25, 0.26, 1)
        guard let pass = view.currentRenderPassDescriptor,
              let drawable = view.currentDrawable else { return }
        let drawableAcquired = CACurrentMediaTime()
        guard let command = queue.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { return }
        let acquired = CACurrentMediaTime()
        encoder.endEncoding()
        let index = submitted
        submitted += 1
        lock.lock()
        outstanding += 1
        peakOutstanding = max(peakOutstanding, outstanding)
        drawableWait[index] = (acquired - acquireStarted) * 1000
        drawableAcquireMilliseconds[index] = (drawableAcquired - acquireStarted) * 1000
        commandSetupMilliseconds[index] = (acquired - drawableAcquired) * 1000
        lock.unlock()
        drawable.addPresentedHandler { [weak self] presented in
            guard let self = self else { return }
            self.lock.lock()
            self.presentations[index] = presented.presentedTime
            self.lock.unlock()
        }
        command.addCompletedHandler { [weak self] buffer in
            guard let self = self else { return }
            let lockStarted = CACurrentMediaTime()
            self.lock.lock()
            let recorded = CACurrentMediaTime()
            self.outstanding -= 1
            self.completedAt[index] = recorded
            self.completionLockMilliseconds[index] = (recorded - lockStarted) * 1000
            if buffer.status != .completed {
                self.errors += 1
            } else {
                let gpuStart = buffer.gpuStartTime
                let gpuEnd = buffer.gpuEndTime
                if gpuStart.isFinite && gpuEnd.isFinite && gpuStart > 0 && gpuEnd >= gpuStart {
                    self.gpuMilliseconds[index] = (gpuEnd - gpuStart) * 1000
                }
                let kernelStart = buffer.kernelStartTime
                let kernelEnd = buffer.kernelEndTime
                if kernelStart.isFinite && kernelEnd.isFinite && kernelStart > 0 && kernelEnd >= kernelStart {
                    self.kernelScheduleMilliseconds[index] = (kernelEnd - kernelStart) * 1000
                }
            }
            self.lock.unlock()
        }
        command.present(drawable)
        lock.lock()
        let committing = CACurrentMediaTime()
        committedAt[index] = committing
        postSetupMilliseconds[index] = (committing - acquired) * 1000
        lock.unlock()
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
            if let commit = committedAt[index] { row["commit_s"] = commit }
            if let wait = drawableWait[index] { row["prepare_ms"] = wait }
            if let done = completedAt[index] { row["completed_s"] = done }
            if let value = drawableAcquireMilliseconds[index] { row["drawable_acquire_ms"] = value }
            if let value = commandSetupMilliseconds[index] { row["command_setup_ms"] = value }
            if let value = postSetupMilliseconds[index] { row["post_setup_to_commit_ms"] = value }
            if let value = kernelScheduleMilliseconds[index] { row["kernel_schedule_ms"] = value }
            if let value = completionLockMilliseconds[index] { row["completion_lock_wait_ms"] = value }
            return row
        }
        let errorCount = errors
        let peak = peakOutstanding
        let pending = outstanding
        lock.unlock()
        let sameDisplay = window?.screen.flatMap {
            ($0.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value
        } == display
        let mode = CGDisplayCopyDisplayMode(display)
        let output: [String: Any] = [
            "schema": 1, "workload": "windowed-clear-v1", "started_s": started,
            "queue_ready_s": configured, "attempts": attempts, "submitted": submitted,
            "command_errors": errorCount, "same_display": sameDisplay,
            "max_in_flight": maxInFlight, "peak_in_flight": peak,
            "pending_commands": pending, "admission_skips": admissionSkips,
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

let args = Array(CommandLine.arguments.dropFirst())
let cap: Int
if args == ["--run"] { cap = 0 }
else if args.count == 3 && args[0] == "--run" && args[1] == "--max-in-flight",
        let value = Int(args[2]), (1...3).contains(value) { cap = value }
else {
    FileHandle.standardError.write(Data("Opt-in: e6_ui_probe --run [--max-in-flight 1|2|3]\n".utf8))
    exit(2)
}
let started = CACurrentMediaTime()
let app = NSApplication.shared
app.setActivationPolicy(.regular)
guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue() else { exit(1) }
let probe = Probe(queue: queue, device: device, started: started, maxInFlight: cap)
guard probe.start(device: device) else { exit(1) }
app.run()
withExtendedLifetime(probe) {}
