#if XE_HARDWARE
import AVFoundation
import CoreVideo
import Foundation
import IOSurface
import VideoToolbox

// One local, clear video track. Decoder output is retained by the player's
// queue and Metal completion handler. No CPU access to the decoded planes.
final class HardwareDecoder {
    private struct Problem: Error {
        let stage: String
        let status: OSStatus
        init(_ stage: String, _ status: OSStatus = 0) {
            self.stage = stage
            self.status = status
        }
    }

    private let lock = NSLock()
    private var cancelled = false
    private var values: [String: Any] = ["hardwareConfirmed": false]
    private func update(_ fields: [String: Any]) {
        lock.lock()
        values.merge(fields) { _, new in new }
        lock.unlock()
    }
    func report() -> [String: Any] {
        lock.lock()
        defer { lock.unlock() }
        return values
    }
    func cancel() {
        lock.lock()
        cancelled = true
        lock.unlock()
    }
    private func check() throws {
        lock.lock()
        defer { lock.unlock() }
        if cancelled { throw Problem("cancelled") }
    }

    func run(url: URL, limit: Int = 0, requireHardware: Bool = true,
             consume: (CVPixelBuffer, Double) -> Bool) throws {
        do {
            try check()
            guard url.isFileURL, limit >= 0 else { throw Problem("input") }
            let info = try url.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey])
            guard info.isRegularFile == true, info.isSymbolicLink != true else { throw Problem("input") }
            update(["required": requireHardware, "stage": "demux"])
            if url.pathExtension.lowercased() == "ivf" {
                let stream = try IVF(url)
                try decode(next: stream.next, limit: limit, required: requireHardware, consume: consume)
            } else {
                let asset = AVURLAsset(url: url)
                let tracks = asset.tracks(withMediaType: .video)
                guard !asset.hasProtectedContent, tracks.count == 1 else { throw Problem("track") }
                let reader = try AVAssetReader(asset: asset)
                let source = AVAssetReaderTrackOutput(track: tracks[0], outputSettings: nil)
                source.alwaysCopiesSampleData = false
                guard reader.canAdd(source) else { throw Problem("reader") }
                reader.add(source)
                guard reader.startReading() else { throw Problem("start") }
                defer { reader.cancelReading() }
                try decode(next: {
                    for _ in 0..<16 {
                        guard let sample = source.copyNextSampleBuffer() else {
                            guard reader.status == .completed else { throw Problem("read") }
                            return nil
                        }
                        if CMSampleBufferGetNumSamples(sample) != 0 ||
                            CMSampleBufferGetFormatDescription(sample) != nil ||
                            CMSampleBufferGetDataBuffer(sample) != nil { return sample }
                    }
                    throw Problem("markers")
                }, limit: limit, required: requireHardware, consume: consume)
            }
        } catch let issue as IVF.Failure {
            update(["stage": issue.stage, "status": issue.status, "hardwareConfirmed": false])
            throw issue
        } catch let issue as Problem {
            update(["stage": issue.stage, "status": issue.status, "hardwareConfirmed": false])
            throw issue
        } catch {
            update(["stage": "input-error", "hardwareConfirmed": false])
            throw Problem("input-error")
        }
    }

    private func property(_ session: VTDecompressionSession, _ key: CFString) -> NSNumber? {
        var value: CFTypeRef?
        guard VTSessionCopyProperty(session, key: key, allocator: kCFAllocatorDefault,
                                    valueOut: &value) == noErr else { return nil }
        return value as? NSNumber
    }
    private func observe(_ session: VTDecompressionSession, _ stage: String) -> Bool {
        let flag = property(session, kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder)
        let gpu = property(session, kVTDecompressionPropertyKey_UsingGPURegistryID)
        var name = "unknown"
        if let flag = flag, CFGetTypeID(flag) == CFBooleanGetTypeID() {
            name = flag.boolValue ? "hardware" : "software"
        }
        update([stage: name, stage + "GPU": gpu?.stringValue ?? "unknown"])
        return name == "hardware"
    }

    // Without asynchronous or temporal processing the output handler runs
    // before DecodeFrame returns. Never block the native callback on the UI.
    private final class Result: @unchecked Sendable {
        var image: CVPixelBuffer?
        var time = CMTime.invalid
        var calls = 0
        var status: OSStatus = 0
    }

    private func decode(next: () throws -> CMSampleBuffer?, limit: Int, required: Bool,
                        consume: (CVPixelBuffer, Double) -> Bool) throws {
        guard var sample = try next(), let format = CMSampleBufferGetFormatDescription(sample)
        else { throw Problem("first-sample") }
        let type = CMFormatDescriptionGetMediaSubType(format)
        let names: [OSType: String] = [kCMVideoCodecType_H264: "h264", kCMVideoCodecType_HEVC: "hevc",
                                      0x76703038: "vp8", 0x76703039: "vp9", 0x61763031: "av1"]
        let dims = CMVideoFormatDescriptionGetDimensions(format)
        let w = Int(dims.width), h = Int(dims.height)
        guard let name = names[type], (1...4096).contains(w), (1...2160).contains(h)
        else { throw Problem("format") }
        let register = ProcessInfo.processInfo.environment["WEX_VT_REGISTRATION"] == "request"
        if register { VTRegisterSupplementalVideoDecoderIfAvailable(type) }
        update(["stage": "create", "codec": name, "width": w, "height": h,
                "registeredRequest": register, "hardwareReported": VTIsHardwareDecodeSupported(type)])
        let spec: [String: Any] = [
            kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String: true,
            kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder as String: required
        ]
        // Let VT choose native depth. Reject output the Metal consumer cannot bind.
        let attributes: [String: Any] = [kCVPixelBufferMetalCompatibilityKey as String: true,
                                         kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any]()]
        var sessionRef: VTDecompressionSession?
        let creation = VTDecompressionSessionCreate(allocator: kCFAllocatorDefault, formatDescription: format,
            decoderSpecification: spec as CFDictionary, imageBufferAttributes: attributes as CFDictionary,
            outputCallback: nil, decompressionSessionOut: &sessionRef)
        guard creation == noErr, let session = sessionRef else { throw Problem("create", creation) }
        defer { VTDecompressionSessionInvalidate(session) }
        var count = 0, hardware = false
        var origin = CMTime.invalid, previous = CMTime.invalid
        var decodeMS = 0.0, peakMS = 0.0
        var ids = Set<UInt32>()
        while true {
            try check()
            try autoreleasepool {
                guard CMSampleBufferDataIsReady(sample), CMSampleBufferGetNumSamples(sample) == 1,
                      let current = CMSampleBufferGetFormatDescription(sample), CFEqual(format, current),
                      let block = CMSampleBufferGetDataBuffer(sample),
                      (1...67108864).contains(CMBlockBufferGetDataLength(block))
                else { throw Problem("compressed-sample") }
                let result = Result()
                var info = VTDecodeInfoFlags()
                let t = DispatchTime.now().uptimeNanoseconds
                let status = VTDecompressionSessionDecodeFrame(session, sampleBuffer: sample,
                    flags: [], infoFlagsOut: &info) { code, flags, image, pts, _ in
                        result.calls += 1
                        result.status = code
                        if !flags.contains(.frameDropped) {
                            result.image = image
                            result.time = pts
                        }
                    }
                let ms = Double(DispatchTime.now().uptimeNanoseconds - t) / 1e6
                decodeMS += ms
                peakMS = max(peakMS, ms)
                guard status == noErr, !info.contains(.frameDropped) else { throw Problem("decode", status) }
                guard result.calls == 1, result.status == noErr, let image = result.image
                else { throw Problem("callback", result.status) }
                let fmt = CVPixelBufferGetPixelFormatType(image)
                let ten = fmt == kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange ||
                          fmt == kCVPixelFormatType_420YpCbCr10BiPlanarFullRange
                guard ten || fmt == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange ||
                             fmt == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,
                      CVPixelBufferGetWidth(image) == w, CVPixelBufferGetHeight(image) == h,
                      CVPixelBufferGetPlaneCount(image) == 2,
                      let surface = CVPixelBufferGetIOSurface(image) else { throw Problem("surface") }
                let pitches = [0, 1].map { CVPixelBufferGetBytesPerRowOfPlane(image, $0) }
                for p in 0...1 {
                    let cols = p == 0 ? w : (w + 1) / 2
                    let rows = p == 0 ? h : (h + 1) / 2
                    guard CVPixelBufferGetWidthOfPlane(image, p) == cols,
                          CVPixelBufferGetHeightOfPlane(image, p) == rows,
                          pitches[p] >= cols * (p + 1) * (ten ? 2 : 1) else { throw Problem("pitch") }
                }
                if ids.count < 65536 { ids.insert(IOSurfaceGetID(surface.takeUnretainedValue())) }
                let pts = result.time
                guard pts.isNumeric, CMTimeCompare(pts, CMSampleBufferGetPresentationTimeStamp(sample)) == 0,
                      count == 0 || (pts.epoch == previous.epoch && CMTimeCompare(pts, previous) > 0)
                else { throw Problem("pts-order") }
                if count == 0 {
                    origin = pts
                    hardware = observe(session, "first")
                    update(["depth": ten ? 10 : 8, "firstPitch": pitches, "firstDecodeMS": ms])
                    if required && !hardware { throw Problem("hardware-unconfirmed") }
                }
                previous = pts
                try check()
                guard consume(image, CMTimeSubtract(pts, origin).seconds) else { throw Problem("cancelled") }
                count += 1
                update(["stage": "output", "frames": count, "surfaceCountCapped": ids.count,
                        "lastPitch": pitches, "decodeMS": decodeMS, "peakDecodeMS": peakMS])
            }
            if limit > 0 && count == limit { break }
            guard let following = try autoreleasepool(invoking: next) else { break }
            sample = following
        }
        try check()
        let finish = VTDecompressionSessionFinishDelayedFrames(session)
        let wait = VTDecompressionSessionWaitForAsynchronousFrames(session)
        guard finish == noErr, wait == noErr else { throw Problem("drain", finish != 0 ? finish : wait) }
        let final = observe(session, "last")
        guard limit == 0 || count == limit else { throw Problem("short-read") }
        if required && !final { throw Problem("hardware-unconfirmed") }
        update(["stage": "complete", "hardwareConfirmed": hardware && final])
    }

}
#endif

#if XE_HARDWARE || XE_MEDIA_LAB
import CoreMedia
import Foundation

// Bounded experimental demux for short, single-layer IVF fixtures. This
// bypasses asset-reader container admission while retaining VT selection.
final class IVF {
    struct Failure: Error {
        let stage: String
        let status: OSStatus
        init(_ stage: String, _ status: OSStatus = 0) {
            self.stage = stage
            self.status = status
        }
    }
    private let file: FileHandle
    private let format: CMVideoFormatDescription
    private let scale: Int32
    private let tick: Int64
    private var remaining: Int
    private let syncPackets: [UInt8]?
    private static func little(_ bytes: Data, _ offset: Int, _ length: Int) -> UInt64 {
        var value: UInt64 = 0
        for i in 0..<length { value |= UInt64(bytes[offset + i]) << (8 * i) }
        return value
    }
    init(_ url: URL, syncPackets: [UInt8]? = nil) throws {
        let source = try FileHandle(forReadingFrom: url)
        let header = try source.read(upToCount: 32) ?? Data()
        guard header.count == 32, header.prefix(4) == Data("DKIF".utf8),
              Self.little(header, 4, 4) == 0x00200000 else { throw Failure("ivf-header") }
        let types: [String: OSType] = ["VP80": 0x76703038, "VP90": 0x76703039, "AV01": 0x61763031]
        let tag = String(decoding: header[8..<12], as: UTF8.self)
        let width = Self.little(header, 12, 2), height = Self.little(header, 14, 2)
        let rate = Self.little(header, 16, 4), step = Self.little(header, 20, 4)
        let count = Self.little(header, 24, 4)
        guard let type = types[tag], (1...4096).contains(width), (1...2160).contains(height),
              (1...1000000000).contains(rate), step > 0, (1...3600).contains(count)
        else { throw Failure("ivf-parameters") }
        if let syncPackets {
            guard syncPackets.count == Int(count), syncPackets.first == 1,
                  syncPackets.allSatisfy({ $0 == 0 || $0 == 1 }) else { throw Failure("ivf-sync-index") }
        }
        self.syncPackets = syncPackets
        file = source
        scale = Int32(rate)
        tick = Int64(step)
        remaining = Int(count)
        var extensions: [String: Any] = [:]
        let sidecar = url.appendingPathExtension("config")
        if tag != "VP80", FileManager.default.fileExists(atPath: sidecar.path) {
            let info = try sidecar.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey])
            guard info.isRegularFile == true, info.isSymbolicLink != true else { throw Failure("ivf-config") }
            let reader = try FileHandle(forReadingFrom: sidecar)
            defer { try? reader.close() }
            guard let payload = try reader.read(upToCount: 65537), (4...65536).contains(payload.count)
            else { throw Failure("ivf-config") }
            let atom = tag == "AV01" ? "av1C" : "vpcC"
            extensions[kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms as String] = [atom: payload]
        }
        var desc: CMVideoFormatDescription?
        let status = CMVideoFormatDescriptionCreate(allocator: kCFAllocatorDefault, codecType: type,
            width: Int32(width), height: Int32(height), extensions: extensions as CFDictionary,
            formatDescriptionOut: &desc)
        guard status == noErr, let ready = desc else { throw Failure("ivf-description", status) }
        format = ready
    }
    deinit { try? file.close() }
    func next() throws -> CMSampleBuffer? {
        let head = try file.read(upToCount: 12) ?? Data()
        if remaining == 0 && head.isEmpty { return nil }
        guard remaining > 0, head.count == 12 else { throw Failure("ivf-count") }
        var size = Int(Self.little(head, 0, 4))
        let pts = Self.little(head, 4, 8)
        guard (1...16777216).contains(size), pts <= UInt64(Int64.max / tick),
              let data = try file.read(upToCount: size), data.count == size
        else { throw Failure("ivf-payload") }
        var ref: CMBlockBuffer?
        let create = CMBlockBufferCreateWithMemoryBlock(allocator: kCFAllocatorDefault, memoryBlock: nil,
            blockLength: size, blockAllocator: kCFAllocatorDefault, customBlockSource: nil,
            offsetToData: 0, dataLength: size, flags: 0, blockBufferOut: &ref)
        guard create == noErr, let block = ref else { throw Failure("ivf-block", create) }
        let copy = data.withUnsafeBytes { (bytes: UnsafeRawBufferPointer) in
            CMBlockBufferReplaceDataBytes(with: bytes.baseAddress!, blockBuffer: block,
                                          offsetIntoDestination: 0, dataLength: size)
        }
        guard copy == noErr else { throw Failure("ivf-copy", copy) }
        var timing = CMSampleTimingInfo(duration: CMTime(value: tick, timescale: scale),
            presentationTimeStamp: CMTime(value: Int64(pts) * tick, timescale: scale),
            decodeTimeStamp: .invalid)
        var sample: CMSampleBuffer?
        let status = CMSampleBufferCreateReady(allocator: kCFAllocatorDefault, dataBuffer: block,
            formatDescription: format, sampleCount: 1, sampleTimingEntryCount: 1,
            sampleTimingArray: &timing, sampleSizeEntryCount: 1, sampleSizeArray: &size,
            sampleBufferOut: &sample)
        guard status == noErr, let ready = sample else { throw Failure("ivf-sample", status) }
        if let syncPackets, syncPackets[syncPackets.count - remaining] == 0 {
            guard let attachments = CMSampleBufferGetSampleAttachmentsArray(ready,
                                                                            createIfNecessary: true),
                  CFArrayGetCount(attachments) == 1,
                  let pointer = CFArrayGetValueAtIndex(attachments, 0) else { throw Failure("ivf-attachments") }
            let dictionary = Unmanaged<CFMutableDictionary>.fromOpaque(pointer).takeUnretainedValue()
            CFDictionarySetValue(dictionary, Unmanaged.passUnretained(kCMSampleAttachmentKey_NotSync).toOpaque(),
                                Unmanaged.passUnretained(kCFBooleanTrue).toOpaque())
        }
        remaining -= 1
        return ready
    }
}
#endif
