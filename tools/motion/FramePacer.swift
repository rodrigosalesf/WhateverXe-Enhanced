import Foundation

public struct FramePacer {
    public struct Pair {
        public let midpointPTS: Double
        public let midpointAt: Double
        public let originalAt: Double
        public let expiresAt: Double
    }

    public enum Decision {
        case native
        case duplicate
        case pair(Pair)
    }

    private var previousPTS: Double?
    private var anchor: (pts: Double, host: Double)?
    private var previousRate: Double?
    private var observedPeriod: Double?

    public init() {}

    public mutating func reset() { self = FramePacer() }

    public mutating func observe(pts: Double?, host: Double, rate: Double, refresh: Double, nominalFPS: Double? = nil,
                                  variableCadence: Bool = false) -> Decision {
        guard let pts, pts.isFinite, host.isFinite, rate.isFinite, rate > 0,
              refresh.isFinite, (24...240).contains(refresh) else {
            reset()
            return .native
        }
        let tick = 1 / refresh
        if let nominalFPS, nominalFPS.isFinite, nominalFPS > 0, nominalFPS * rate > refresh / 1.8 {
            reset()
            return .native
        }
        guard let previousPTS, let anchor, previousRate == rate else {
            self.previousPTS = pts
            self.anchor = (pts, host)
            self.previousRate = rate
            observedPeriod = nil
            return .native
        }
        if pts == previousPTS { return .duplicate }

        let period = (pts - previousPTS) / rate
        self.previousPTS = pts
        let expectedHost = anchor.host + (pts - anchor.pts) / rate
        if abs(expectedHost - host) > tick * 1.25 || period <= 0 || period > 0.075 {
            self.anchor = (pts, host)
            if period <= 0 || period > 0.075 {
                observedPeriod = nil
                return .native
            }
        }
        // A skipped 60 Hz frame looks like 30 Hz once. Reject isolated long
        // gaps until two compatible source intervals establish a cadence.
        let previousPeriod = observedPeriod
        observedPeriod = period > 0 && period <= 0.075 ? period : nil
        if variableCadence {
            // External capture can be event-driven. Fill a measured long gap
            // without assuming that subsequent gaps have the same duration.
            guard period >= tick * 1.65 else { return .native }
        } else {
            guard period >= tick * 1.8, let previousPeriod,
                  abs(previousPeriod - period) < min(tick * 0.25, period * 0.15) else { return .native }
        }

        let target = self.anchor.map { $0.host + (pts - $0.pts) / rate } ?? host
        let midpoint = max(host, target)
        let original = midpoint + period / 2
        return .pair(Pair(midpointPTS: previousPTS + (pts - previousPTS) / 2,
                          midpointAt: midpoint, originalAt: original, expiresAt: midpoint + period))
    }

}

public enum OriginalPriority {
    public static func admitMidpoint(now: Double, pendingPresentations: Int, queuedOriginalDue: Bool,
                              originalAt: Double, estimatedGPU: Double) -> Bool {
        pendingPresentations < 2 && !queuedOriginalDue && now + estimatedGPU < originalAt
    }

    public static func originalTarget(now: Double, scheduled: Double, expiry: Double) -> Double? {
        now > expiry ? nil : scheduled
    }
}
