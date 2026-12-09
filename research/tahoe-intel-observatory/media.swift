import Foundation
import AVFoundation
import VideoToolbox
import CoreMedia
let fps = AVContentKeySession(keySystem: .fairPlayStreaming)
let codecs: [(String, CMVideoCodecType)] = [("h264", kCMVideoCodecType_H264), ("hevc", kCMVideoCodecType_HEVC), ("vp9", kCMVideoCodecType_VP9), ("av1", kCMVideoCodecType_AV1)]
let report: [String: Any] = ["fairplay_session_created": fps.keySystem == .fairPlayStreaming, "fairplay_license_and_playback": "not_tested_no_authorized_asset", "decode_hardware": Dictionary(uniqueKeysWithValues: codecs.map { ($0.0, VTIsHardwareDecodeSupported($0.1)) }), "avfoundation_mime_types": AVURLAsset.audiovisualMIMETypes().sorted(), "h264_encode_hardware": VTIsHardwareEncodeSupported(kCMVideoCodecType_H264), "hevc_encode_hardware": VTIsHardwareEncodeSupported(kCMVideoCodecType_HEVC)]
let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(json)
print()
