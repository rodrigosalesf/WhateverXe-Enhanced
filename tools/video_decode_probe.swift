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

enum DecodeMode: String { case required, automatic, software }
enum CodecExperiment: String { case candidate, supplemental }

enum OutputFormat: String {
    case native, nv12, p010

    var bytesPerComponent: Int { self == .p010 ? 2 : 1 }

    #if os(macOS)
    var pixelFormat: OSType? {
        switch self {
        case .native: return nil
        case .nv12: return kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
        case .p010: return kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange
        }
    }
    #endif
}

func validPlane(width: Int, height: Int, stride: Int, expectedWidth: Int,
                expectedHeight: Int, bytesPerPixel: Int) -> Bool {
    width == expectedWidth && height == expectedHeight && stride >= expectedWidth * bytesPerPixel
}

func validMediaFile(_ url: URL) throws -> Bool {
    let values = try url.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey])
    guard values.isRegularFile == true, values.isSymbolicLink == false,
          let size = values.fileSize else { return false }
    return size > 0 && size <= 512 * 1024 * 1024
}

func qualified(_ mode: DecodeMode, requested: Int, submitted: Int, decoded: Int, errors: Int,
               before: Bool?, after: Bool?) -> Bool {
    guard requested > 0, submitted == requested, submitted == decoded, errors == 0,
          let first = before, let last = after, first == last else { return false }
    switch mode {
    case .required: return first
    case .automatic: return true
    case .software: return !first
    }
}

func selfTest() -> Bool {
    let tests: [(DecodeMode, Int, Int, Int, Int, Bool?, Bool?, Bool)] = [
        (.required, 10, 10, 10, 0, true, true, true),
        (.required, 10, 10, 10, 0, false, false, false),
        (.automatic, 10, 10, 10, 0, false, false, true),
        (.software, 10, 10, 10, 0, false, false, true),
        (.software, 10, 10, 10, 0, true, true, false),
        (.automatic, 10, 10, 10, 0, true, false, false),
        (.automatic, 10, 10, 10, 0, nil, true, false),
        (.required, 10, 10, 9, 0, true, true, false),
        (.required, 10, 10, 10, 1, true, true, false),
        (.required, 10, 0, 0, 0, true, true, false),
        (.required, 60, 30, 30, 0, true, true, false),
        (.automatic, 60, 30, 30, 0, false, false, false),
        (.software, 60, 30, 30, 0, false, false, false),
        (.software, 30, 60, 60, 0, false, false, false),
        (.software, 0, 0, 0, 0, false, false, false),
        (.software, 60, 60, 60, 0, nil, nil, false)
    ]
    for (mode, requested, submitted, decoded, errors, before, after, expected) in tests {
        guard qualified(mode, requested: requested, submitted: submitted, decoded: decoded,
                        errors: errors, before: before, after: after) == expected else { return false }
    }
    guard validPlane(width: 1920, height: 1080, stride: 8192,
                     expectedWidth: 1920, expectedHeight: 1080, bytesPerPixel: 4),
          validPlane(width: 961, height: 541, stride: 1922,
                     expectedWidth: 961, expectedHeight: 541, bytesPerPixel: 2),
          !validPlane(width: 1920, height: 1080, stride: 4096,
                      expectedWidth: 1920, expectedHeight: 1080, bytesPerPixel: 4),
          !validPlane(width: 960, height: 540, stride: 2048,
                      expectedWidth: 961, expectedHeight: 541, bytesPerPixel: 2) else {
        return false
    }
    do {
        let files = FileManager.default
        let directory = files.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
        try files.createDirectory(at: directory, withIntermediateDirectories: false)
        defer { try? files.removeItem(at: directory) }
        let empty = directory.appendingPathComponent("empty")
        let fixture = directory.appendingPathComponent("reference")
        let symlink = directory.appendingPathComponent("link")
        try Data().write(to: empty)
        guard try !validMediaFile(empty), try !validMediaFile(directory) else { return false }
        try Data([1]).write(to: fixture)
        try files.createSymbolicLink(at: symlink, withDestinationURL: fixture)
        guard try validMediaFile(fixture), try !validMediaFile(symlink) else { return false }
    } catch {
        return false
    }
    print("PASS host-only decoder selection, media file admission and plane geometry")
    return true
}

struct Options {
    let path: String
    let mode: DecodeMode
    let frames: Int
    let output: OutputFormat
    init?(_ args: [String]) {
        guard (args.count == 6 || args.count == 8), args[0] == "--file", !args[1].isEmpty,
              args[2] == "--mode", let mode = DecodeMode(rawValue: args[3]),
              args[4] == "--frames", let frames = Int(args[5]),
              (1...600).contains(frames) else { return nil }
        self.path = args[1]
        self.mode = mode
        self.frames = frames
        if args.count == 8 {
            guard args[6] == "--output-format", let output = OutputFormat(rawValue: args[7]) else { return nil }
            self.output = output
        } else {
            self.output = .native
        }
    }
}

#if os(macOS)
enum ProbeFailure: Error {
    case file, tracks, reader, firstSample, format, session, decode, drain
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

func validOutput(_ buffer: CVImageBuffer, width: Int, height: Int, format: OutputFormat) -> Bool {
    guard CVPixelBufferGetWidth(buffer) == width, CVPixelBufferGetHeight(buffer) == height else {
        return false
    }
    guard let pixelFormat = format.pixelFormat else { return true }
    guard CVPixelBufferGetPixelFormatType(buffer) == pixelFormat,
          CVPixelBufferGetPlaneCount(buffer) == 2 else { return false }
    for plane in 0..<2 {
        let chroma = plane == 1
        guard validPlane(width: CVPixelBufferGetWidthOfPlane(buffer, plane),
                         height: CVPixelBufferGetHeightOfPlane(buffer, plane),
                         stride: CVPixelBufferGetBytesPerRowOfPlane(buffer, plane),
                         expectedWidth: chroma ? (width + 1) / 2 : width,
                         expectedHeight: chroma ? (height + 1) / 2 : height,
                         bytesPerPixel: format.bytesPerComponent * (chroma ? 2 : 1)) else { return false }
    }
    return true
}

func nextCompressedSample(_ output: AVAssetReaderTrackOutput) throws -> CMSampleBuffer? {
    // Core Media can deliver an empty marker ahead of the first compressed
    // sample. Keep that metadata out of the decoder and bound the search.
    for _ in 0...16 {
        guard let sample = output.copyNextSampleBuffer() else { return nil }
        if CMSampleBufferGetNumSamples(sample) != 0 ||
            CMSampleBufferGetFormatDescription(sample) != nil ||
            CMSampleBufferGetDataBuffer(sample) != nil ||
            CMSampleBufferGetImageBuffer(sample) != nil {
            return sample
        }
    }
    throw ProbeFailure.reader
}

func decode(_ options: Options, experiment: CodecExperiment?) throws -> Bool {
    let url = URL(fileURLWithPath: options.path)
    guard (try? validMediaFile(url)) == true else { throw ProbeFailure.file }
    let asset = AVURLAsset(url: url)
    let tracks = asset.tracks(withMediaType: .video)
    guard tracks.count == 1 else { throw ProbeFailure.tracks }
    let reader = try AVAssetReader(asset: asset)
    // nil requests original compressed samples, not AVFoundation-decoded frames.
    let output = AVAssetReaderTrackOutput(track: tracks[0], outputSettings: nil)
    output.alwaysCopiesSampleData = false
    guard reader.canAdd(output) else { throw ProbeFailure.reader }
    reader.add(output)
    guard reader.startReading() else { throw ProbeFailure.reader }
    defer { reader.cancelReading() }
    guard var sample = try nextCompressedSample(output),
          let format = CMSampleBufferGetFormatDescription(sample) else {
        throw ProbeFailure.firstSample
    }
    let codec = CMFormatDescriptionGetMediaSubType(format)
    let dimensions = CMVideoFormatDescriptionGetDimensions(format)
    let installedCodecs: [CMVideoCodecType: String] = [
        kCMVideoCodecType_H264: "h264", kCMVideoCodecType_HEVC: "hevc",
    ]
    let experimentalCodecs: [CMVideoCodecType: String] = [
        0x76703038: "vp8", kCMVideoCodecType_VP9: "vp9", kCMVideoCodecType_AV1: "av1",
    ]
    let codecs = experiment == nil ? installedCodecs : experimentalCodecs
    guard let codecName = codecs[codec], dimensions.width > 0, dimensions.width <= 4096,
          dimensions.height > 0, dimensions.height <= 2160 else {
        throw ProbeFailure.format
    }
    let width = Int(dimensions.width), height = Int(dimensions.height)
    if let experiment {
        if experiment == .supplemental { VTRegisterSupplementalVideoDecoderIfAvailable(codec) }
        print("CAPABILITY codec=\(codecName) process=\(experiment.rawValue) hardware_api=\(VTIsHardwareDecodeSupported(codec))")
    }
    let specification = [kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String: options.mode != .software,
        kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder as String: options.mode == .required]
    let outputAttributes: CFDictionary? = options.output.pixelFormat.map {
        [kCVPixelBufferPixelFormatTypeKey as String: $0] as CFDictionary
    }
    var created: VTDecompressionSession?
    let createStatus = VTDecompressionSessionCreate(allocator: kCFAllocatorDefault,
        formatDescription: format, decoderSpecification: specification as CFDictionary,
        imageBufferAttributes: outputAttributes, outputCallback: nil, decompressionSessionOut: &created)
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
                    image.map { validOutput($0, width: width, height: height, format: options.output) } == true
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
        guard let next = try nextCompressedSample(output) else {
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
    let passed = qualified(options.mode, requested: options.frames, submitted: submitted, decoded: result.decoded,
                           errors: result.errors, before: firstHardware, after: finalHardware)
    func observation(_ flag: Bool?) -> String {
        flag.map { $0 ? "hardware" : "software" } ?? "unknown"
    }
    print("VIDEO codec=\(codecName) width=\(width) height=\(height) mode=\(options.mode.rawValue) output=\(options.output.rawValue)")
    print("DECODE first=\(observation(firstHardware)) last=\(observation(finalHardware)) submitted=\(submitted) decoded=\(result.decoded) errors=\(result.errors)")
    print(String(format: "ELAPSED seconds=%.3f", elapsed))
    print(passed ? "PASS output-buffers-and-decoder-observed" : "FAIL incomplete-or-ambiguous-evidence")
    return passed
}
#endif

var args = Array(CommandLine.arguments.dropFirst())
var experiment: CodecExperiment?
if args.count >= 2 && args[0] == "--codec-experiment" {
    guard let requested = CodecExperiment(rawValue: args[1]) else { exit(2) }
    experiment = requested
    args.removeFirst(2)
}
if args == ["--self-test"] { exit(selfTest() ? 0 : 1) }
guard let options = Options(args) else {
    print("Usage: video_decode_probe --file local-video --mode required|automatic|software --frames 1...600 [--output-format native|nv12|p010]")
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
do { exit(try decode(options, experiment: experiment) ? 0 : 1) }
catch let failure as ProbeFailure {
    print("FAIL stage=\(failure)")
    exit(1)
}
catch {
    // Do not export filenames, metadata or framework error descriptions.
    print("FAIL input-or-decoder-error")
    exit(1)
}
#else
print("FAIL live-decode-requires-macOS")
exit(2)
#endif
