import AVFoundation
import CoreImage
import Foundation
import Metal

public struct VideoEffect: Sendable {
    public let saturation: Double
    public let exposure: Double

    public enum Failure: Error, LocalizedError {
        case parameters, unsupportedVideo, unavailableExporter, noFilteredFrames

        public var errorDescription: String? {
            switch self {
            case .parameters: return "Saturation must be 0...2 and exposure −2...2 EV."
            case .unsupportedVideo: return "A single supported SDR video track is required."
            case .unavailableExporter: return "AVFoundation did not offer the requested export preset or container."
            case .noFilteredFrames: return "AVFoundation did not invoke the compositor."
            }
        }
    }

    public init(saturation: Double = 1, exposure: Double = 0) throws {
        guard saturation.isFinite, exposure.isFinite,
              (0...2).contains(saturation), (-2...2).contains(exposure) else {
            throw Failure.parameters
        }
        self.saturation = saturation
        self.exposure = exposure
    }

    public func apply(to image: CIImage) -> CIImage {
        // Point operations preserve the source extent and need no edge padding.
        let adjusted = exposure == 0 ? image :
            image.applyingFilter("CIExposureAdjust", parameters: [kCIInputEVKey: exposure])
        return saturation == 1 ? adjusted :
            adjusted.applyingFilter("CIColorControls", parameters: [kCIInputSaturationKey: saturation])
    }
}

// CIContext is thread-safe. The request handler never shares a mutable CIFilter.
public final class VideoComposer: Sendable {
    public enum Backend {
        case metal(MTLDevice), software
    }

    private let context: CIContext

    public convenience init(backend: Backend, reuseIntermediates: Bool = false) {
        self.init(backend: backend, reuseIntermediates: reuseIntermediates, highPrecision: false)
    }

    public init(backend: Backend, reuseIntermediates: Bool = false, highPrecision: Bool) {
        var options: [CIContextOption: Any] = [.cacheIntermediates: reuseIntermediates]
        if highPrecision { options[.workingFormat] = CIFormat.RGBAh.rawValue }
        switch backend {
        case .metal(let device):
            context = CIContext(mtlDevice: device, options: options)
        case .software:
            context = CIContext(options: options.merging([.useSoftwareRenderer: true]) { _, value in value })
        }
    }

    public func composition(for asset: AVAsset, effect: VideoEffect,
                            didProcessFrame: @escaping @Sendable () -> Void = {}) async throws -> AVVideoComposition {
        let tracks = try await asset.loadTracks(withMediaType: .video)
        guard tracks.count == 1,
              !(try await tracks[0].load(.mediaCharacteristics)).contains(.containsHDRVideo) else {
            throw VideoEffect.Failure.unsupportedVideo
        }
        return try await AVVideoComposition.videoComposition(with: asset, applyingCIFiltersWithHandler: { [context] request in
            request.finish(with: effect.apply(to: request.sourceImage), context: context)
            didProcessFrame()
        })
    }
}
