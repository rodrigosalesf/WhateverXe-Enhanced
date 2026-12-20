import AVFoundation
import CoreVideo
import Foundation

/// Contract for the qualified 10-bit export path. AVFoundation is free to
/// choose an encoder, so validate the completed file before publishing it.
public enum Main10SDR {
    public struct UnsupportedFormat: Error, LocalizedError {
        let role: String

        public var errorDescription: String? {
            "The \(role) must have one 10-bit HEVC video track tagged as SDR BT.709 video range with left chroma siting."
        }
    }

    public static func validate(_ asset: AVAsset, role: String) async throws {
        let tracks = try await asset.loadTracks(withMediaType: .video)
        guard tracks.count == 1,
              !(try await tracks[0].load(.mediaCharacteristics)).contains(.containsHDRVideo) else {
            throw UnsupportedFormat(role: role)
        }
        let descriptions = try await tracks[0].load(.formatDescriptions)
        guard !descriptions.isEmpty, descriptions.allSatisfy(matchesContract) else {
            throw UnsupportedFormat(role: role)
        }
    }

    private static func matchesContract(_ description: CMFormatDescription) -> Bool {
        guard CMFormatDescriptionGetMediaSubType(description) == kCMVideoCodecType_HEVC,
              let metadata = CMFormatDescriptionGetExtensions(description) as? [String: Any] else {
            return false
        }
        return metadata[kCMFormatDescriptionExtension_BitsPerComponent as String] as? Int == 10
            && metadata[kCMFormatDescriptionExtension_FullRangeVideo as String] as? Bool == false
            && metadata[kCMFormatDescriptionExtension_ColorPrimaries as String] as? String
                == kCVImageBufferColorPrimaries_ITU_R_709_2 as String
            && metadata[kCMFormatDescriptionExtension_TransferFunction as String] as? String
                == kCVImageBufferTransferFunction_ITU_R_709_2 as String
            && metadata[kCMFormatDescriptionExtension_YCbCrMatrix as String] as? String
                == kCVImageBufferYCbCrMatrix_ITU_R_709_2 as String
            && metadata[kCVImageBufferChromaLocationTopFieldKey as String] as? String
                == kCVImageBufferChromaLocation_Left as String
            && metadata[kCVImageBufferChromaLocationBottomFieldKey as String] as? String
                == kCVImageBufferChromaLocation_Left as String
    }
}
