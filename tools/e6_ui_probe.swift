// Bounded, opt-in, windowed Metal clear probe. No driver or display writes.
import AppKit
import MetalKit
import CoreVideo
import QuartzCore
import CoreGraphics

private let frameLimit = 90

private struct FrameReceipt {
    var presented: Double?
    var gpu: Double?
    var committed: Double?
    var prepared: Double?
    var completed: Double?
    var drawableAcquire: Double?
    var commandSetup: Double?
    var postSetup: Double?
    var kernelSchedule: Double?
    var completionLock: Double?

    func row(index: Int) -> [String: Any] {
        var result: [String: Any] = ["index": index]
        result["presented_s"] = presented
        result["gpu_ms"] = gpu
        result["commit_s"] = committed
        result["prepare_ms"] = prepared
        result["completed_s"] = completed
        result["drawable_acquire_ms"] = drawableAcquire
        result["command_setup_ms"] = commandSetup
        result["post_setup_to_commit_ms"] = postSetup
        result["kernel_schedule_ms"] = kernelSchedule
        result["completion_lock_wait_ms"] = completionLock
        return result
    }
}

func testReceipts() -> Bool {
    var receipts = Array(repeating: FrameReceipt(), count: frameLimit)
    receipts[0].presented = 0
    receipts[0].gpu = 1.25
    receipts[0].committed = 10
    receipts[0].prepared = 0.5
    receipts[0].completed = 11
    receipts[0].drawableAcquire = 0.2
    receipts[0].commandSetup = 0.3
    receipts[0].postSetup = 0.4
    receipts[0].kernelSchedule = 0.1
    receipts[0].completionLock = 0.05
    receipts[frameLimit-1].presented = 42
    let snapshot = receipts
    receipts[0].presented = 99
    let row = snapshot[0].row(index: 0)
    let sparse = snapshot[1].row(index: 1)
    let last = snapshot[frameLimit-1].row(index: frameLimit-1)
    let expected: [String: Double] = ["presented_s": 0, "gpu_ms": 1.25,
        "commit_s": 10, "prepare_ms": 0.5, "completed_s": 11,
        "drawable_acquire_ms": 0.2, "command_setup_ms": 0.3,
        "post_setup_to_commit_ms": 0.4, "kernel_schedule_ms": 0.1,
        "completion_lock_wait_ms": 0.05]
    return row.count == expected.count + 1 && row["index"] as? Int == 0 &&
        expected.allSatisfy { row[$0.key] as? Double == $0.value } &&
        sparse.count == 1 && sparse["index"] as? Int == 1 &&
        last.count == 2 && last["index"] as? Int == frameLimit-1 &&
        last["presented_s"] as? Double == 42 && receipts[0].presented == 99
}

private struct CaptureMode: Equatable {
    let id: Int32
    let width: Int
    let height: Int
    let refresh: Double
    init(_ mode: CGDisplayMode) {
        id = mode.ioDisplayModeID
        width = mode.pixelWidth
        height = mode.pixelHeight
        refresh = mode.refreshRate
    }
}

private let displayChanged: CGDisplayReconfigurationCallBack = { changed, _, context in
    guard let context = context else { return }
    Unmanaged<Probe>.fromOpaque(context).takeUnretainedValue().invalidateDisplay(changed)
}

final class Probe: NSObject, MTKViewDelegate {
    private let lock = NSLock()
    // Allocate all frame slots once. All receipt mutations use the existing lock.
    private var receipts = Array(repeating: FrameReceipt(), count: frameLimit)
    private var errors = 0
    private var outstanding = 0
    private var peakOutstanding = 0
    private var admissionSkips = 0
    private let maxInFlight: Int
    private let queue: MTLCommandQueue
    private let started: Double
    private let configured: Double
    private let registry: UInt64
    private var attempts = 0
    private var submitted = 0
    private var stopped = false
    private var window: NSWindow?
    private var display: CGDirectDisplayID = 0
    private var initialMode: CaptureMode?
    private var displayInvalidated = false
    private var screenObserver: NSObjectProtocol?
    private var registeredDisplayCallback = false

    fileprivate func invalidateDisplay(_ changed: CGDirectDisplayID) {
        lock.lock()
        if changed == display { displayInvalidated = true }
        lock.unlock()
    }

    private func invalidateWindowScreen() {
        lock.lock()
        displayInvalidated = true
        lock.unlock()
    }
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
        let context = Unmanaged.passUnretained(self).toOpaque()
        guard CGDisplayRegisterReconfigurationCallback(displayChanged, context) == .success else {
            return false
        }
        registeredDisplayCallback = true
        guard let mode = CGDisplayCopyDisplayMode(display) else {
            CGDisplayRemoveReconfigurationCallback(displayChanged, context)
            registeredDisplayCallback = false
            return false
        }
        initialMode = CaptureMode(mode)
        var link: CVDisplayLink?
        if CVDisplayLinkCreateWithCGDisplay(display, &link) == kCVReturnSuccess, let link = link {
            let period = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(link)
            if period.timeValue > 0 && period.timeScale > 0 && period.flags == 0 {
                refreshNumerator = period.timeScale
                refreshDenominator = period.timeValue
            }
        }
        let frame = NSRect(x: screen.visibleFrame.midX - screen.frame.minX - 320,
                           y: screen.visibleFrame.midY - screen.frame.minY - 180, width: 640, height: 360)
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
        screenObserver = NotificationCenter.default.addObserver(forName: NSWindow.didChangeScreenNotification,
            object: w, queue: nil) { [weak self] _ in self?.invalidateWindowScreen() }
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
        guard !stopped, attempts < frameLimit else { return }
        attempts += 1
        defer { if attempts >= frameLimit { stop(view) } }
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
        receipts[index].prepared = (acquired - acquireStarted) * 1000
        receipts[index].drawableAcquire = (drawableAcquired - acquireStarted) * 1000
        receipts[index].commandSetup = (acquired - drawableAcquired) * 1000
        lock.unlock()
        drawable.addPresentedHandler { [weak self] presented in
            guard let self = self else { return }
            self.lock.lock()
            self.receipts[index].presented = presented.presentedTime
            self.lock.unlock()
        }
        command.addCompletedHandler { [weak self] buffer in
            guard let self = self else { return }
            let lockStarted = CACurrentMediaTime()
            self.lock.lock()
            let recorded = CACurrentMediaTime()
            self.outstanding -= 1
            self.receipts[index].completed = recorded
            self.receipts[index].completionLock = (recorded - lockStarted) * 1000
            if buffer.status != .completed {
                self.errors += 1
            } else {
                let gpuStart = buffer.gpuStartTime
                let gpuEnd = buffer.gpuEndTime
                if gpuStart.isFinite && gpuEnd.isFinite && gpuStart > 0 && gpuEnd >= gpuStart {
                    self.receipts[index].gpu = (gpuEnd - gpuStart) * 1000
                }
                let kernelStart = buffer.kernelStartTime
                let kernelEnd = buffer.kernelEndTime
                if kernelStart.isFinite && kernelEnd.isFinite && kernelStart > 0 && kernelEnd >= kernelStart {
                    self.receipts[index].kernelSchedule = (kernelEnd - kernelStart) * 1000
                }
            }
            self.lock.unlock()
        }
        command.present(drawable)
        lock.lock()
        let committing = CACurrentMediaTime()
        receipts[index].committed = committing
        receipts[index].postSetup = (committing - acquired) * 1000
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
        // Copy-on-write snapshot: capture counters and frame values together.
        // Late callbacks may mutate the live array but not the exported value.
        let snapshot = receipts
        let errorCount = errors
        let peak = peakOutstanding
        let pending = outstanding
        let count = submitted
        lock.unlock()
        // Dictionary creation and boxing happen after the receipt lock is released.
        let rows = (0..<count).map { snapshot[$0].row(index: $0) }
        let presentedCount = snapshot.prefix(count).filter {
            guard let stamp = $0.presented else { return false }
            return stamp.isFinite && stamp >= configured && stamp > 0
        }.count
        let sameScreen = window?.screen.flatMap {
            ($0.deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber)?.uint32Value
        } == display
        let finalMode = CGDisplayCopyDisplayMode(display).map(CaptureMode.init)
        // End callback observation at export, after taking the final mode.
        if let observer = screenObserver {
            NotificationCenter.default.removeObserver(observer)
            screenObserver = nil
        }
        if registeredDisplayCallback {
            CGDisplayRemoveReconfigurationCallback(displayChanged, Unmanaged.passUnretained(self).toOpaque())
            registeredDisplayCallback = false
        }
        lock.lock()
        let sameDisplay = sameScreen && !displayInvalidated && initialMode != nil && initialMode == finalMode
        lock.unlock()
        let mode = initialMode
        let output: [String: Any] = [
            "schema": 1, "workload": "windowed-clear-v1", "started_s": started,
            "queue_ready_s": configured, "attempts": attempts, "submitted": submitted,
            "command_errors": errorCount, "same_display": sameDisplay,
            "max_in_flight": maxInFlight, "peak_in_flight": peak,
            "pending_commands": pending, "admission_skips": admissionSkips,
            "registry_id": String(registry), "vendor": CGDisplayVendorNumber(display),
            "product": CGDisplayModelNumber(display), "width": mode?.width ?? 0,
            "height": mode?.height ?? 0, "refresh_hz": mode?.refresh ?? 0,
            "refresh": ["numerator": Int64(refreshNumerator), "denominator": refreshDenominator],
            "rows": rows
        ]
        do {
            let data = try JSONSerialization.data(withJSONObject: output, options: [.prettyPrinted, .sortedKeys])
            print(String(decoding: data, as: UTF8.self))
            exit(errorCount == 0 && submitted > 0 && sameDisplay && presentedCount >= 2 ? 0 : 1)
        } catch { exit(1) }
    }
}

let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] {
    exit(testReceipts() ? 0 : 1)
}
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
