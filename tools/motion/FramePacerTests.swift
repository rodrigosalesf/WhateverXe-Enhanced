import Foundation

@main
struct FramePacerTests {
    private static func expectNative(_ decision: FramePacer.Decision) {
        guard case .native = decision else { fatalError("Expected native presentation") }
    }

    private static func cadence(fps: Double, refresh: Double, rate: Double) {
        var pacer = FramePacer()
        let step = rate / fps
        let start = 200.0
        expectNative(pacer.observe(pts: 0, host: start, rate: rate, refresh: refresh))
        expectNative(pacer.observe(pts: step, host: start + 1 / fps, rate: rate, refresh: refresh))
        guard case let .pair(pair) = pacer.observe(pts: 2 * step, host: start + 2 / fps,
                                                    rate: rate, refresh: refresh) else {
            fatalError("Missing midpoint for stable \(fps) fps on \(refresh) Hz")
        }
        precondition(abs(pair.midpointPTS - 1.5 * step) < 1e-9)
        precondition(abs(pair.originalAt - pair.midpointAt - 0.5 / fps) < 1e-9)
        precondition(pair.expiresAt > pair.originalAt)
        guard case .duplicate = pacer.observe(pts: 2 * step, host: start + 2 / fps + 0.001,
                                               rate: rate, refresh: refresh) else {
            fatalError("Duplicate PTS was accepted")
        }
        expectNative(pacer.observe(pts: 9, host: start + 3 / fps, rate: rate, refresh: refresh))
        expectNative(pacer.observe(pts: 9 + step, host: start + 4 / fps, rate: rate, refresh: refresh))
        pacer.reset()
        expectNative(pacer.observe(pts: 9 + 2 * step, host: start + 5 / fps, rate: rate, refresh: refresh))
        expectNative(pacer.observe(pts: nil, host: start + 6 / fps, rate: rate, refresh: refresh))
    }

    static func main() {
        cadence(fps: 24, refresh: 60, rate: 1)
        cadence(fps: 30, refresh: 60, rate: 1)
        cadence(fps: 30, refresh: 60, rate: 0.5)
        cadence(fps: 60, refresh: 120, rate: 1)
        var fast = FramePacer()
        for i in [0, 1, 3, 4, 5] {
            let pts = Double(i) / 60
            expectNative(fast.observe(pts: pts, host: 10 + pts, rate: 1, refresh: 60))
        }
        expectNative(fast.observe(pts: 0, host: 11, rate: 1, refresh: 60))
        for i in [0, 2, 4, 6] {
            let pts = Double(i) / 60
            expectNative(fast.observe(pts: pts, host: 12 + pts, rate: 1, refresh: 60, nominalFPS: 60))
        }
        expectNative(fast.observe(pts: 0.033, host: 11.033, rate: 0, refresh: 60))
        precondition(OriginalPriority.admitMidpoint(now: 10, pendingPresentations: 1,
                                                     queuedOriginalDue: false, originalAt: 10.016, estimatedGPU: 0.006))
        precondition(!OriginalPriority.admitMidpoint(now: 10, pendingPresentations: 2,
                                                      queuedOriginalDue: false, originalAt: 10.016, estimatedGPU: 0.006))
        precondition(!OriginalPriority.admitMidpoint(now: 10, pendingPresentations: 0,
                                                      queuedOriginalDue: true, originalAt: 10.016, estimatedGPU: 0.006))
        precondition(!OriginalPriority.admitMidpoint(now: 10, pendingPresentations: 0,
                                                      queuedOriginalDue: false, originalAt: 10.016, estimatedGPU: 0.018))
        precondition(OriginalPriority.originalTarget(now: 10.031, scheduled: 10.016, expiry: 10.03) == nil)
        var capture = FramePacer()
        expectNative(capture.observe(pts: 1, host: 11, rate: 1, refresh: 60, variableCadence: true))
        expectNative(capture.observe(pts: 1.016, host: 11.016, rate: 1, refresh: 60, variableCadence: true))
        guard case .pair = capture.observe(pts: 1.067, host: 11.067, rate: 1, refresh: 60, variableCadence: true)
        else { fatalError("Capture should fill a long gap after a short capture interval") }
        print("PASS pacing: 24/30/60 FPS, display budgets, duplicates, seeks, missing input and pause")
    }
}
