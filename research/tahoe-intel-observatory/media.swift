import Foundation
import AVFoundation
import VideoToolbox
import CoreMedia
let fps = AVContentKeySession(keySystem: .fairPlayStreaming)
let codecs: [(String, CMVideoCodecType)] = [("h264", kCMVideoCodecType_H264), ("hevc", kCMVideoCodecType_HEVC), ("vp9", kCMVideoCodecType_VP9), ("av1", kCMVideoCodecType_AV1)]
// A required-hardware session is a capability probe, not an actual encode.
func hardwareEncoderProbe(_ codec: CMVideoCodecType) -> [String: Any] {
    var session: VTCompressionSession?
    let specification = [kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder: true] as CFDictionary
    let status = VTCompressionSessionCreate(allocator: nil, width: 1920, height: 1080, codecType: codec, encoderSpecification: specification, imageBufferAttributes: nil, compressedDataAllocator: nil, outputCallback: nil, refcon: nil, compressionSessionOut: &session)
    guard status == noErr, let session = session else {
        return ["create_status": Int(status), "session_created": false, "encode": "not_tested"]
    }
    defer { VTCompressionSessionInvalidate(session) }
    let prepare = VTCompressionSessionPrepareToEncodeFrames(session)
    return ["create_status": Int(status), "session_created": true, "prepare_status": Int(prepare), "encode": "not_tested"]
}
let report: [String: Any] = ["fairplay_session_created": fps.keySystem == .fairPlayStreaming, "fairplay_license_and_playback": "not_tested_no_authorized_asset", "decode_hardware": Dictionary(uniqueKeysWithValues: codecs.map { ($0.0, VTIsHardwareDecodeSupported($0.1)) }), "avfoundation_mime_types": AVURLAsset.audiovisualMIMETypes().sorted(), "h264_hardware_encoder_session": hardwareEncoderProbe(kCMVideoCodecType_H264), "hevc_hardware_encoder_session": hardwareEncoderProbe(kCMVideoCodecType_HEVC)]
let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(json)
print()
