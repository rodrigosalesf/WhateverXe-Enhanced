// Bounded user-space decode qualification. No driver, EFI or codec capability changes.
import Foundation
#if os(macOS)
import AVFoundation
import CoreMedia
import CoreVideo
import VideoToolbox
import Metal
import Dispatch
import Darwin
#if XE_MEDIA_LAB
import CryptoKit
import IOKit
#endif
#endif

enum DecodeMode: String { case required, automatic, software }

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
               before: Bool?, after: Bool?, expectedOutput: Int? = nil) -> Bool {
    guard requested > 0, submitted == requested, decoded == (expectedOutput ?? requested), errors == 0,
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

func hardware(_ session: VTDecompressionSession, stage: String) -> Bool? {
    var value: CFTypeRef?
    let status = VTSessionCopyProperty(session,
        key: kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,
        allocator: kCFAllocatorDefault, valueOut: &value)
    let kind = value.map { CFGetTypeID($0) == CFBooleanGetTypeID() ? "boolean" : "unexpected" } ?? "missing"
    print("VTHARDWARE stage=\(stage) status=\(status) property=\(kind)")
    guard status == 0, let value = value,
          CFGetTypeID(value) == CFBooleanGetTypeID(),
          let number = value as? NSNumber else { return nil }
    return number.boolValue
}

// On macOS a built-in hardware decoder may return NULL, just like software.
// Do not use the Metal default device ID as a substitute for session evidence.
func recordGPU(_ session: VTDecompressionSession, stage: String) {
    var value: CFTypeRef?
    let status = VTSessionCopyProperty(session, key: kVTDecompressionPropertyKey_UsingGPURegistryID,
                                       allocator: kCFAllocatorDefault, valueOut: &value)
    let observed = (value as? NSNumber).map { String($0.uint64Value, radix: 16) } ?? "unknown"
    print("VTGPU stage=\(stage) status=\(status) registryHex=\(observed)")
}

// Diagnostic mode only. Compare visible component codes, never stride padding.
// Read normalized P010 as the ten most significant bits of a little-endian word.
func samples(_ buffer: CVPixelBuffer, format: OutputFormat, pts: CMTime) -> Bool {
    guard format != .native, pts.isNumeric,
          CVPixelBufferLockBaseAddress(buffer, .readOnly) == kCVReturnSuccess else { return false }
    defer { CVPixelBufferUnlockBaseAddress(buffer, .readOnly) }
    var row = ["PIX", "\(pts.epoch):\(pts.value)/\(pts.timescale)"]
    for plane in 0..<2 {
        guard let base = CVPixelBufferGetBaseAddressOfPlane(buffer, plane) else { return false }
        let width = CVPixelBufferGetWidthOfPlane(buffer, plane)
        let height = CVPixelBufferGetHeightOfPlane(buffer, plane)
        let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane)
        let channels = plane + 1
        for y in 0..<8 {
            let line = base.advanced(by: (y * (height - 1) / 7) * stride)
            for x in 0..<8 {
                for channel in 0..<channels {
                    let index = (x * (width - 1) / 7 * channels + channel) * format.bytesPerComponent
                    let byte = Int(line.load(fromByteOffset: index, as: UInt8.self))
                    if format == .p010 {
                        let high = Int(line.load(fromByteOffset: index + 1, as: UInt8.self))
                        row.append(String((high << 2) | (byte >> 6)))
                    } else {
                        row.append(String(byte))
                    }
                }
            }
        }
    }
    print(row.joined(separator: " "))
    return true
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

func compressedInput(_ url: URL) throws -> (next: () throws -> CMSampleBuffer?, cleanup: () -> Void) {
    let asset = AVURLAsset(url: url)
    let tracks = asset.tracks(withMediaType: .video)
    guard !asset.hasProtectedContent, tracks.count == 1 else { throw ProbeFailure.tracks }
    let reader = try AVAssetReader(asset: asset)
    let output = AVAssetReaderTrackOutput(track: tracks[0], outputSettings: nil)
    output.alwaysCopiesSampleData = false
    guard reader.canAdd(output) else { throw ProbeFailure.reader }
    reader.add(output)
    guard reader.startReading() else { throw ProbeFailure.reader }
    return ({
        let sample = try nextCompressedSample(output)
        if sample == nil && reader.status != .completed { throw ProbeFailure.reader }
        return sample
    }, { reader.cancelReading() })
}

func decode(_ options: Options) throws -> Bool {
    let url = URL(fileURLWithPath: options.path)
    guard (try? validMediaFile(url)) == true else { throw ProbeFailure.file }
    #if XE_MEDIA_LAB
    let registration = ProcessInfo.processInfo.environment["WEX_VT_REGISTRATION"] ?? "off"
    let expectedCodec = ProcessInfo.processInfo.environment["WEX_VT_CODEC"].flatMap { labCodecs[$0] }
    guard let expectedCodec, ["off", "request"].contains(registration) else { throw ProbeFailure.format }
    if registration == "request" { VTRegisterSupplementalVideoDecoderIfAvailable(expectedCodec) }
    print("LAB registration=\(registration) reported=\(VTIsHardwareDecodeSupported(expectedCodec))")
    let next: () throws -> CMSampleBuffer?
    var displayIndex = [UInt8]()
    var cleanup: (() -> Void)?
    if url.pathExtension == "ivf" {
        let index = try FileHandle(forReadingFrom: url.appendingPathExtension("keys"))
        let bytes = try index.read(upToCount: 3601) ?? Data()
        try index.close()
        let displayFile = url.appendingPathExtension("shown")
        if FileManager.default.fileExists(atPath: displayFile.path) {
            let index = try FileHandle(forReadingFrom: displayFile)
            defer { try? index.close() }
            displayIndex = Array(try index.read(upToCount: 601) ?? Data())
            guard displayIndex.count == options.frames, displayIndex.first == 1,
                  displayIndex.allSatisfy({ $0 == 0 || $0 == 1 }) else { throw ProbeFailure.format }
        }
        let ivf = try IVF(url, syncPackets: Array(bytes))
        next = ivf.next
    } else {
        let input = try compressedInput(url)
        next = input.next
        cleanup = input.cleanup
    }
    #else
    let input = try compressedInput(url)
    let next = input.next
    let cleanup: (() -> Void)? = input.cleanup
    #endif
    defer { cleanup?() }
    guard var sample = try next(),
          let format = CMSampleBufferGetFormatDescription(sample) else {
        throw ProbeFailure.firstSample
    }
    let codec = CMFormatDescriptionGetMediaSubType(format)
    #if XE_MEDIA_LAB
    let accepted = codec == expectedCodec
    let atoms = CMFormatDescriptionGetExtension(format,
        extensionKey: kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms) as? [String: Any] ?? [:]
    print("LAB atoms=\(atoms.keys.sorted().joined(separator: ","))")
    #else
    let accepted = codec == kCMVideoCodecType_H264 || codec == kCMVideoCodecType_HEVC
    #endif
    let dimensions = CMVideoFormatDescriptionGetDimensions(format)
    guard accepted,
          dimensions.width > 0, dimensions.width <= 4096,
          dimensions.height > 0, dimensions.height <= 2160 else {
        throw ProbeFailure.format
    }
    let width = Int(dimensions.width), height = Int(dimensions.height)
    var specification: [String: Any] = [kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String: options.mode != .software,
        kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder as String: options.mode == .required]
    let selector = ProcessInfo.processInfo.environment["WEX_VT_SELECTOR"] ?? "default"
    let samplePixels = ProcessInfo.processInfo.environment["WEX_VT_PIXELS"] == "1"
    switch selector {
    case "default": break
    case "builtin" where options.mode == .required:
        // Zero excludes removable GPUs. A nonzero ID is only defined for eGPUs.
        specification[kVTVideoDecoderSpecification_RequiredDecoderGPURegistryID as String] = NSNumber(value: 0)
    case "prefer-removable", "require-removable":
        guard options.mode != .software,
              let device = MTLCopyAllDevices().first(where: { $0.isRemovable }) else {
            throw ProbeFailure.format
        }
        let key = selector == "prefer-removable" ? kVTVideoDecoderSpecification_PreferredDecoderGPURegistryID :
            kVTVideoDecoderSpecification_RequiredDecoderGPURegistryID
        specification[key as String] = NSNumber(value: device.registryID)
        print("VTGPU requestedHex=\(String(device.registryID, radix: 16))")
    default: throw ProbeFailure.format
    }
    print("VT selector=\(selector) reported=\(VTIsHardwareDecodeSupported(codec)) sampled=\(samplePixels)")
    let outputAttributes: CFDictionary? = options.output.pixelFormat.map {
        [kCVPixelBufferPixelFormatTypeKey as String: $0] as CFDictionary
    }
    var created: VTDecompressionSession?
    #if XE_MEDIA_LAB
    print("LAB begin=create")
    #endif
    let createStatus = VTDecompressionSessionCreate(allocator: kCFAllocatorDefault,
        formatDescription: format, decoderSpecification: specification as CFDictionary,
        imageBufferAttributes: outputAttributes, outputCallback: nil, decompressionSessionOut: &created)
    guard createStatus == 0, let session = created else {
        print("SESSION status=\(createStatus)")
        throw ProbeFailure.session
    }
    defer { VTDecompressionSessionInvalidate(session) }
    #if XE_MEDIA_LAB
    print("LAB end=create status=0")
    let formatAccepted = VTDecompressionSessionCanAcceptFormatDescription(session, formatDescription: format)
    print("LAB canAcceptSameFormat=\(formatAccepted)")
    var supported: CFDictionary?
    let propsStatus = VTSessionCopySupportedPropertyDictionary(session, supportedPropertyDictionaryOut: &supported)
    let keys = (supported as? [String: Any] ?? [:]).keys.sorted()
    print("LAB properties status=\(propsStatus) keys=\(keys.joined(separator: ","))")
    for key in keys where key.lowercased().contains("decoderid") || key.lowercased().contains("decodername") {
        var value: CFTypeRef?
        let result = VTSessionCopyProperty(session, key: key as CFString,
                                           allocator: kCFAllocatorDefault, valueOut: &value)
        if let value = value as? String {
            print("LAB identity key=\(key) status=\(result) value=\(String(reflecting: value))")
        }
    }
    #endif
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
        #if XE_MEDIA_LAB
        let packet = submitted + 1
        let hidden = !displayIndex.isEmpty && displayIndex[submitted] == 0
        let asynchronous = ProcessInfo.processInfo.environment["WEX_VT_ASYNC"] == "1"
        // kVTDecodeFrame_EnableAsynchronousDecompression, from VTDecompressionSession.h.
        let flags = VTDecodeFrameFlags(rawValue: asynchronous ? 1 : 0)
        print("LAB begin=submit packet=\(packet) hidden=\(hidden)")
        #else
        let flags: VTDecodeFrameFlags = []
        let hidden = false
        #endif
        let status = VTDecompressionSessionDecodeFrame(session, sampleBuffer: sample,
            flags: flags, infoFlagsOut: &info) { result, flags, image, pts, _ in
                #if XE_MEDIA_LAB
                let surface = image.map { CVPixelBufferGetIOSurface($0) != nil } == true
                print("LAB callback packet=\(packet) status=\(result) flags=\(flags.rawValue) surface=\(surface)")
                if hidden {
                    print("LAB hiddenCallback packet=\(packet) image=\(image != nil)")
                    if result != noErr || image != nil { counts.record(valid: false) }
                    return
                }
                #endif
                var valid = result == 0 && !flags.contains(.frameDropped) &&
                    image.map {
                        validOutput($0, width: width, height: height, format: options.output) &&
                            (!samplePixels || samples($0, format: options.output, pts: pts))
                    } == true
                #if XE_MEDIA_LAB
                if valid, let image {
                    valid = frameHashes(image, format: options.output, pts: pts, packet: packet)
                }
                #endif
                counts.record(valid: valid)
            }
        #if XE_MEDIA_LAB
        print("LAB end=submit packet=\(packet) status=\(status) flags=\(info.rawValue)")
        #endif
        submitted += 1
        guard status == 0, hidden || !info.contains(.frameDropped) else {
            print("DECODE status=\(status) submitted=\(submitted)")
            throw ProbeFailure.decode
        }
        if submitted == 1 {
            firstHardware = hardware(session, stage: "first")
            recordGPU(session, stage: "first")
        }
        if counts.snapshot().errors != 0 { throw ProbeFailure.decode }
        if submitted == options.frames { break }
        guard let following = try next() else { break }
        sample = following
    }
    #if XE_MEDIA_LAB
    print("LAB begin=finish")
    #endif
    let finish = VTDecompressionSessionFinishDelayedFrames(session)
    #if XE_MEDIA_LAB
    print("LAB end=finish status=\(finish)")
    #endif
    guard finish == noErr else { throw ProbeFailure.drain }
    #if XE_MEDIA_LAB
    print("LAB begin=wait")
    #endif
    let wait = VTDecompressionSessionWaitForAsynchronousFrames(session)
    #if XE_MEDIA_LAB
    print("LAB end=wait status=\(wait)")
    #endif
    guard wait == noErr else { throw ProbeFailure.drain }
    let finalHardware = hardware(session, stage: "drained")
    recordGPU(session, stage: "drained")
    let result = counts.snapshot()
    let elapsed = Double(DispatchTime.now().uptimeNanoseconds - start) / 1_000_000_000
    #if XE_MEDIA_LAB
    let expectedOutput = displayIndex.isEmpty ? options.frames : displayIndex.filter { $0 == 1 }.count
    #else
    let expectedOutput = options.frames
    #endif
    let passed = qualified(options.mode, requested: options.frames, submitted: submitted, decoded: result.decoded,
                           errors: result.errors, before: firstHardware, after: finalHardware,
                           expectedOutput: expectedOutput)
    func observation(_ flag: Bool?) -> String {
        flag.map { $0 ? "hardware" : "software" } ?? "unknown"
    }
    #if XE_MEDIA_LAB
    let codecName = labCodecs.first(where: { $0.value == codec })?.key ?? "unknown"
    #else
    let codecName = codec == kCMVideoCodecType_H264 ? "h264" : "hevc"
    #endif
    print("VIDEO codec=\(codecName) width=\(width) height=\(height) mode=\(options.mode.rawValue) output=\(options.output.rawValue)")
    print("DECODE first=\(observation(firstHardware)) last=\(observation(finalHardware)) submitted=\(submitted) decoded=\(result.decoded) errors=\(result.errors)")
    print(String(format: "ELAPSED seconds=%.3f", elapsed))
    print(passed ? "PASS output-buffers-and-decoder-observed" : "FAIL incomplete-or-ambiguous-evidence")
    return passed
}
#endif

let args = Array(CommandLine.arguments.dropFirst())
#if os(macOS) && XE_MEDIA_LAB
// Preserve the last entered API stage even when the watchdog terminates us.
setbuf(stdout, nil)
if args == ["--inventory"] { exit(labInventory()) }
if args == ["--engine-receipt"] { exit(labEngineReceipt()) }
#endif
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
do { exit(try decode(options) ? 0 : 1) }
catch let failure as ProbeFailure {
    print("FAIL stage=\(failure)")
    exit(1)
}
catch {
    #if XE_MEDIA_LAB
    if let failure = error as? IVF.Failure {
        print("FAIL stage=\(failure.stage) status=\(failure.status)")
        exit(1)
    }
    #endif
    // Do not export filenames, metadata or framework error descriptions.
    print("FAIL input-or-decoder-error")
    exit(1)
}
#else
print("FAIL live-decode-requires-macOS")
exit(2)
#endif
