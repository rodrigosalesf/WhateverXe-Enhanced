// Bounded user-space decode qualification. No driver, EFI or codec capability changes.
import Foundation
#if os(macOS)
import AVFoundation
import CoreMedia
import CoreVideo
import VideoToolbox
import Dispatch
import Darwin
#endif

enum DecodeMode: String { case required, automatic }

func qualified(_ mode: DecodeMode, submitted: Int, decoded: Int, errors: Int,
               before: Bool?, after: Bool?) -> Bool {
    guard submitted > 0, submitted == decoded, errors == 0,
          let first = before, let last = after, first == last else { return false }
    return mode != .required || first
}

func selfTest() -> Bool {
    let tests: [(DecodeMode, Int, Int, Int, Bool?, Bool?, Bool)] = [
        (.required, 10, 10, 0, true, true, true),
        (.required, 10, 10, 0, false, false, false),
        (.automatic, 10, 10, 0, false, false, true),
        (.automatic, 10, 10, 0, true, false, false),
        (.automatic, 10, 10, 0, nil, true, false),
        (.required, 10, 9, 0, true, true, false),
        (.required, 10, 10, 1, true, true, false),
        (.required, 0, 0, 0, true, true, false)
    ]
    for (mode, submitted, decoded, errors, before, after, expected) in tests {
        guard qualified(mode, submitted: submitted, decoded: decoded, errors: errors,
                        before: before, after: after) == expected else { return false }
    }
    print("PASS 8 host-only video qualification cases")
    return true
}

struct Options {
    let path: String
    let mode: DecodeMode
    let frames: Int
    init?(_ args: [String]) {
        guard args.count == 6, args[0] == "--file", !args[1].isEmpty,
              args[2] == "--mode", let mode = DecodeMode(rawValue: args[3]),
              args[4] == "--frames", let frames = Int(args[5]),
              (1...600).contains(frames) else { return nil }
        self.path = args[1]
        self.mode = mode
        self.frames = frames
    }
}

#if os(macOS)
enum ProbeFailure: Error {
    case input, reader, format, session, decode, drain
}

final class Counts: @unchecked Sendable {
    private let lock = NSLock()
    private var decoded = 0
    private var errors = 0
    func record(valid: Bool) {
        lock.lock()
        defer { lock.unlock() }
        if valid { decoded += 1 } else { errors += 1 }
    }
    func snapshot() -> (decoded: Int, errors: Int) {
        lock.lock()
        defer { lock.unlock() }
        return (decoded, errors)
    }
}

func hardware(_ session: VTDecompressionSession) -> Bool? {
    var value: CFTypeRef?
    let status = VTSessionCopyProperty(session,
        key: kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,
        allocator: kCFAllocatorDefault, valueOut: &value)
    guard status == 0, let value = value,
          CFGetTypeID(value) == CFBooleanGetTypeID(),
          let number = value as? NSNumber else { return nil }
    return number.boolValue
}

func decode(_ options: Options) throws -> Bool {
    let attributes = try FileManager.default.attributesOfItem(atPath: options.path)
    guard attributes[.type] as? FileAttributeType == .typeRegular,
          let size = attributes[.size] as? NSNumber,
          size.uint64Value > 0, size.uint64Value <= 512 * 1024 * 1024 else {
        throw ProbeFailure.input
    }
    let asset = AVURLAsset(url: URL(fileURLWithPath: options.path))
    let tracks = asset.tracks(withMediaType: .video)
    guard tracks.count == 1 else { throw ProbeFailure.input }
    let reader = try AVAssetReader(asset: asset)
    // nil requests original compressed samples, not AVFoundation-decoded frames.
    let output = AVAssetReaderTrackOutput(track: tracks[0], outputSettings: nil)
    output.alwaysCopiesSampleData = false
    guard reader.canAdd(output) else { throw ProbeFailure.reader }
    reader.add(output)
    guard reader.startReading() else { throw ProbeFailure.reader }
    defer { reader.cancelReading() }
    guard var sample = output.copyNextSampleBuffer(),
          let format = CMSampleBufferGetFormatDescription(sample) else {
        throw ProbeFailure.input
    }
    let codec = CMFormatDescriptionGetMediaSubType(format)
    let dimensions = CMVideoFormatDescriptionGetDimensions(format)
    guard (codec == kCMVideoCodecType_H264 || codec == kCMVideoCodecType_HEVC),
          dimensions.width > 0, dimensions.width <= 4096,
          dimensions.height > 0, dimensions.height <= 2160 else {
        throw ProbeFailure.format
    }
    let width = Int(dimensions.width), height = Int(dimensions.height)
    let specification = [kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String: true,
        kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder as String: options.mode == .required]
    var created: VTDecompressionSession?
    let createStatus = VTDecompressionSessionCreate(allocator: kCFAllocatorDefault,
        formatDescription: format, decoderSpecification: specification as CFDictionary,
        imageBufferAttributes: nil, outputCallback: nil, decompressionSessionOut: &created)
    guard createStatus == 0, let session = created else {
        print("SESSION status=\(createStatus)")
        throw ProbeFailure.session
    }
    defer { VTDecompressionSessionInvalidate(session) }
    let counts = Counts()
    var submitted = 0
    var firstHardware: Bool?
    let start = DispatchTime.now().uptimeNanoseconds
    while submitted < options.frames {
        guard CMSampleBufferDataIsReady(sample), CMSampleBufferGetNumSamples(sample) == 1,
              let current = CMSampleBufferGetFormatDescription(sample), CFEqual(format, current),
              let data = CMSampleBufferGetDataBuffer(sample),
              CMBlockBufferGetDataLength(data) > 0,
              CMBlockBufferGetDataLength(data) <= 64 * 1024 * 1024 else {
            throw ProbeFailure.format
        }
        // Synchronous decode: no unbounded queue of in-flight compressed frames.
        var info = VTDecodeInfoFlags()
        let status = VTDecompressionSessionDecodeFrame(session, sampleBuffer: sample,
            flags: [], infoFlagsOut: &info) { result, flags, image, _, _ in
                let valid = result == 0 && !flags.contains(.frameDropped) &&
                    image.map { CVPixelBufferGetWidth($0) == width &&
                                CVPixelBufferGetHeight($0) == height } == true
                counts.record(valid: valid)
            }
        submitted += 1
        guard status == 0, !info.contains(.frameDropped) else {
            print("DECODE status=\(status) submitted=\(submitted)")
            throw ProbeFailure.decode
        }
        if submitted == 1 { firstHardware = hardware(session) }
        if counts.snapshot().errors != 0 { throw ProbeFailure.decode }
        if submitted == options.frames { break }
        guard let next = output.copyNextSampleBuffer() else {
            guard reader.status == .completed else { throw ProbeFailure.reader }
            break
        }
        sample = next
    }
    guard VTDecompressionSessionFinishDelayedFrames(session) == 0,
          VTDecompressionSessionWaitForAsynchronousFrames(session) == 0 else {
        throw ProbeFailure.drain
    }
    let finalHardware = hardware(session)
    let result = counts.snapshot()
    let elapsed = Double(DispatchTime.now().uptimeNanoseconds - start) / 1_000_000_000
    let passed = qualified(options.mode, submitted: submitted, decoded: result.decoded,
                           errors: result.errors, before: firstHardware, after: finalHardware)
    func observation(_ flag: Bool?) -> String {
        flag.map { $0 ? "hardware" : "software" } ?? "unknown"
    }
    let codecName = codec == kCMVideoCodecType_H264 ? "h264" : "hevc"
    print("VIDEO codec=\(codecName) width=\(width) height=\(height) mode=\(options.mode.rawValue)")
    print("DECODE first=\(observation(firstHardware)) last=\(observation(finalHardware)) submitted=\(submitted) decoded=\(result.decoded) errors=\(result.errors)")
    print(String(format: "ELAPSED seconds=%.3f", elapsed))
    print(passed ? "PASS output-buffers-and-decoder-observed" : "FAIL incomplete-or-ambiguous-evidence")
    return passed
}
#endif

let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] { exit(selfTest() ? 0 : 1) }
guard let options = Options(args) else {
    print("Usage: video_decode_probe --file local-video --mode required|automatic --frames 1...600")
    exit(2)
}
#if os(macOS)
// Bound the user-space process even if a native API call does not return.
// This cannot recover a kernel hang or prove that the GPU stopped.
DispatchQueue.global().asyncAfter(deadline: .now() + .seconds(90)) {
    print("FAIL diagnostic-timeout")
    fflush(stdout)
    _exit(124)
}
do { exit(try decode(options) ? 0 : 1) }
catch {
    // Do not export filenames, metadata or framework error descriptions.
    print("FAIL input-or-decoder-error")
    exit(1)
}
#else
print("FAIL live-decode-requires-macOS")
exit(2)
#endif
