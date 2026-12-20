import AppKit
import MetalKit
import QuartzCore

@MainActor
final class NativePacingProbe: NSObject, MTKViewDelegate, @preconcurrency CAMetalDisplayLinkDelegate {
    let mode: String
    let limit: Int
    let queue: MTLCommandQueue
    let view: MTKView
    let window: NSWindow
    var link: CAMetalDisplayLink?
    var attempts = 0
    var submitted = 0
    var unavailable = 0
    var busy = 0
    var inFlight = 0
    var failed = 0
    var retired = 0
    var late = 0
    var timestamps: [Double] = []
    var elapsed: [Double] = []
    var started = CACurrentMediaTime()
    var ended = false
    var refresh = 60

    init(device: MTLDevice, mode: String, limit: Int) throws {
        guard let queue = device.makeCommandQueue() else {
            throw CocoaError(.featureUnsupported)
        }
        self.queue = queue
        self.mode = mode
        self.limit = limit
        let frame = NSRect(x: 0, y: 0, width: 640, height: 360)
        view = MTKView(frame: frame, device: device)
        view.isPaused = true
        window = NSWindow(contentRect: frame, styleMask: [.titled, .closable], backing: .buffered, defer: false)
        super.init()
        window.contentView = view
        window.title = "WEX · Medição nativa da apresentação"
        window.center()
    }

    func start() throws {
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        refresh = max(24, window.screen?.maximumFramesPerSecond ?? 60)
        started = CACurrentMediaTime()
        if mode == "link" {
            guard let layer = view.layer as? CAMetalLayer else { throw CocoaError(.featureUnsupported) }
            let link = CAMetalDisplayLink(metalLayer: layer)
            link.delegate = self
            link.preferredFrameLatency = 1
            link.preferredFrameRateRange = CAFrameRateRange(minimum: Float(refresh), maximum: Float(refresh),
                                                             preferred: Float(refresh))
            link.add(to: .main, forMode: .common)
            self.link = link
        } else {
            view.delegate = self
            view.preferredFramesPerSecond = refresh
            view.isPaused = false
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + Double(limit) / 24 + 4) { [weak self] in
            self?.stop()
        }
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}

    func draw(in view: MTKView) { tick(target: nil) { view.currentDrawable } }

    func metalDisplayLink(_ link: CAMetalDisplayLink, needsUpdate update: CAMetalDisplayLink.Update) {
        tick(target: update.targetPresentationTimestamp) { update.drawable }
    }

    private func tick(target: Double?, acquire: () -> CAMetalDrawable?) {
        guard !ended, attempts < limit else { return }
        attempts += 1
        defer { if attempts == limit { stop() } }
        let now = CACurrentMediaTime()
        guard inFlight < 2 else { busy += 1; return }
        guard let drawable = acquire(), let command = queue.makeCommandBuffer() else { unavailable += 1; return }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = drawable.texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColorMake(attempts % 2 == 0 ? 0.2 : 0.21, 0.25, 0.3, 1)
        guard let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { unavailable += 1; return }
        encoder.endEncoding()
        inFlight += 1
        submitted += 1
        drawable.addPresentedHandler { [weak self] drawable in
            let presented = drawable.presentedTime
            DispatchQueue.main.async {
                guard let self, presented.isFinite, presented > 0 else { return }
                self.timestamps.append(presented)
                self.elapsed.append((presented - now) * 1000)
                if let target, presented - target > 0.5 / Double(self.refresh) { self.late += 1 }
            }
        }
        command.addCompletedHandler { [weak self] result in
            let success = result.status == .completed
            DispatchQueue.main.async {
                guard let self else { return }
                self.inFlight -= 1
                self.retired += 1
                if !success { self.failed += 1 }
            }
        }
        // The display link owns the presentation phase. Its drawable
        // rejects explicit present(atTime:) requests.
        command.present(drawable)
        command.commit()
    }

    func stop() {
        guard !ended else { return }
        ended = true
        link?.invalidate()
        view.isPaused = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [self] in
            let ordered = timestamps.sorted()
            let gaps = zip(ordered.dropFirst(), ordered).map { ($0 - $1) * 1000 }.sorted()
            func p95(_ values: [Double]) -> Double {
                guard !values.isEmpty else { return 0 }
                return values[Int(ceil(Double(values.count) * 0.95)) - 1]
            }
            let report: [String: Any] = [
                "mode": mode, "source": "presentedTime", "refreshHz": refresh, "attempts": attempts,
                "submitted": submitted, "presented": ordered.count, "retired": retired, "failed": failed,
                "drawableUnavailable": unavailable, "busy": busy, "targetMisses": late,
                "presentationP95Ms": p95(gaps), "callbackToPresentationP95Ms": p95(elapsed.sorted()),
                "intervalsOverOneAndHalfRefresh": gaps.filter { $0 > 1500.0 / Double(refresh) }.count,
                "timestamps_s": ordered
            ]
            if let json = try? JSONSerialization.data(withJSONObject: report, options: [.sortedKeys]) {
                print(String(decoding: json, as: UTF8.self))
            }
            exit(failed == 0 && ordered.count >= max(4, limit / 2) ? 0 : 1)
        }
    }

    static var active: NativePacingProbe?
}

@main
struct WEXNativePacing {
    @MainActor static func main() throws {
        let args = CommandLine.arguments
        guard args.count == 3, ["link", "mtk"].contains(args[1]), let limit = Int(args[2]),
              (30...600).contains(limit), let device = MTLCreateSystemDefaultDevice() else {
            fputs("Usage: wex-native-pacing link|mtk frames\n", stderr)
            exit(2)
        }
        NSApplication.shared.setActivationPolicy(.regular)
        let probe = try NativePacingProbe(device: device, mode: args[1], limit: limit)
        NativePacingProbe.active = probe
        DispatchQueue.main.async {
            do { try probe.start() }
            catch { fputs("\(error)\n", stderr); exit(1) }
        }
        NSApp.run()
    }
}
