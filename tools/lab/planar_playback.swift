// Experimental clear-video presentation using shared CoreVideo surfaces.
import AppKit
import AVFoundation
import CoreMedia
import CoreVideo
import IOSurface
import VideoToolbox

private enum Failure: Error {
    case input, reader, surface, timing, renderer, incomplete
    case compressedSample, session(OSStatus), decoder(OSStatus), hardwareSelection
}

private enum PlanarFormat: String {
    case nv12, p010

    var pixelFormat: OSType {
        switch self {
        case .nv12: return kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
        case .p010: return kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange
        }
    }

    func allocationSize(_ buffer: CVPixelBuffer) -> Int? {
        guard CVPixelBufferGetPixelFormatType(buffer) == pixelFormat,
              CVPixelBufferGetPlaneCount(buffer) == 2,
              let surface = CVPixelBufferGetIOSurface(buffer) else { return nil }

        let width = CVPixelBufferGetWidth(buffer)
        let height = CVPixelBufferGetHeight(buffer)
        guard (1...3840).contains(width), (1...2160).contains(height) else { return nil }

        let bytes = self == .nv12 ? 1 : 2
        var remaining = IOSurfaceGetAllocSize(surface.takeUnretainedValue())
        let bytesAllocated = remaining
        for plane in 0..<2 {
            let planeWidth = plane == 0 ? width : (width + 1) / 2
            let planeHeight = plane == 0 ? height : (height + 1) / 2
            let rowBytes = planeWidth * bytes * (plane + 1)
            let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane)
            // Check the minimum occupied span, without charging padding after
            // the last visible row. Division bounds the multiplication below.
            guard CVPixelBufferGetWidthOfPlane(buffer, plane) == planeWidth,
                  CVPixelBufferGetHeightOfPlane(buffer, plane) == planeHeight,
                  stride >= rowBytes, remaining >= rowBytes,
                  planeHeight - 1 <= (remaining - rowBytes) / stride else { return nil }
            remaining -= (planeHeight - 1) * stride + rowBytes
        }
        return bytesAllocated
    }
}

// Owned by one serial decode queue. Cache metadata only, never pixel storage.
private struct OutputFormat {
    private var cached: CMVideoFormatDescription?

    mutating func resolve(_ image: CVPixelBuffer) throws -> CMVideoFormatDescription {
        if let cached, CMVideoFormatDescriptionMatchesImageBuffer(cached, imageBuffer: image) {
            return cached
        }
        var created: CMVideoFormatDescription?
        guard CMVideoFormatDescriptionCreateForImageBuffer(allocator: kCFAllocatorDefault,
                  imageBuffer: image, formatDescriptionOut: &created) == noErr,
              let created else { throw Failure.surface }
        cached = created
        return created
    }
}

private struct PresentationQueue {
    static let frameLimit = 6
    static let byteLimit = 96 * 1024 * 1024

    private var outstandingBytes = 0
    private var deadlines: [(end: CMTime, bytes: Int)] = []

    var isFull: Bool { deadlines.count >= Self.frameLimit }

    var nextDeadline: CMTime? {
        deadlines.min { CMTimeCompare($0.end, $1.end) < 0 }?.end
    }

    func fits(_ bytes: Int) -> Bool {
        !isFull && bytes > 0 &&
            bytes <= Self.byteLimit - outstandingBytes
    }

    mutating func append(end: CMTime, bytes: Int) {
        outstandingBytes += bytes
        deadlines.append((end, bytes))
    }

    mutating func advance(to now: CMTime) {
        var expired = 0
        deadlines.removeAll {
            guard CMTimeCompare($0.end, now) <= 0 else { return false }
            expired += $0.bytes
            return true
        }
        outstandingBytes -= expired
    }
}

private struct Frame {
    let sample: CMSampleBuffer
    let pts: CMTime
    let end: CMTime
    let bytes: Int
}

// Empty VT decode flags guarantee completion before DecodeFrame returns.
// The source samples arrive in decode order. The track's sample cursor gives
// the next presentation PTS, so no codec-specific reorder depth is assumed.
private final class HardwareDecode {
    private static let reorderFrameLimit = 6
    private static let reorderByteLimit = 128 * 1024 * 1024
    private let format: PlanarFormat
    private let cursor: AVSampleCursor
    private var nextPTS: CMTime?
    private var waiting: [(sample: CMSampleBuffer, bytes: Int)] = []
    private var outputFormat = OutputFormat()
    private var session: VTDecompressionSession?
    private var description: CMVideoFormatDescription?
    private(set) var decoded = 0

    init(track: AVAssetTrack, format: PlanarFormat) throws {
        // The asset is opened with precise timing. This locates the first sample
        // in presentation order even when the first decoded picture has a later PTS.
        guard let cursor = track.makeSampleCursor(
            presentationTimeStamp: CMTime(value: Int64.min, timescale: 1)
        ) else { throw Failure.timing }
        self.cursor = cursor
        self.nextPTS = cursor.presentationTimeStamp
        self.format = format
    }

    deinit { invalidate() }

    func invalidate() {
        if let session { VTDecompressionSessionInvalidate(session) }
        session = nil
        outputFormat = OutputFormat()
        waiting.removeAll()
    }

    private func requireHardware(_ session: VTDecompressionSession) throws {
        var value: CFTypeRef?
        guard VTSessionCopyProperty(session,
                  key: kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder,
                  allocator: kCFAllocatorDefault, valueOut: &value) == noErr,
              let value, CFGetTypeID(value) == CFBooleanGetTypeID(),
              (value as? NSNumber)?.boolValue == true else { throw Failure.hardwareSelection }
    }

    private func open(_ input: CMVideoFormatDescription) throws -> VTDecompressionSession {
        let specification = [
            kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder as String: true,
            kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder as String: true,
        ] as CFDictionary
        let attributes = [
            kCVPixelBufferPixelFormatTypeKey as String: format.pixelFormat,
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
        ] as CFDictionary
        var opened: VTDecompressionSession?
        let status = VTDecompressionSessionCreate(allocator: kCFAllocatorDefault,
            formatDescription: input, decoderSpecification: specification,
            imageBufferAttributes: attributes, outputCallback: nil, decompressionSessionOut: &opened)
        guard status == noErr, let opened else { throw Failure.session(status) }
        description = input
        session = opened
        return opened
    }

    private func decode(_ sample: CMSampleBuffer) throws -> (sample: CMSampleBuffer, bytes: Int) {
        guard CMSampleBufferDataIsReady(sample), CMSampleBufferGetNumSamples(sample) == 1,
              let input = CMSampleBufferGetFormatDescription(sample),
              CMFormatDescriptionGetMediaType(input) == kCMMediaType_Video,
              let block = CMSampleBufferGetDataBuffer(sample),
              (1...(64 * 1024 * 1024)).contains(CMBlockBufferGetDataLength(block)) else {
            throw Failure.compressedSample
        }
        let pts = CMSampleBufferGetPresentationTimeStamp(sample)
        let duration = CMSampleBufferGetDuration(sample)
        let dimensions = CMVideoFormatDescriptionGetDimensions(input)
        guard pts.isNumeric, pts.epoch == 0, duration.isNumeric, duration.epoch == 0,
              CMTimeCompare(duration, .zero) > 0,
              (1...3840).contains(dimensions.width), (1...2160).contains(dimensions.height) else {
            throw Failure.compressedSample
        }
        let decoder = try session ?? open(input)
        let changed = description.map { !CFEqual(input, $0) } ?? false
        if changed {
            // Preserve the existing reference pictures. Never restart mid-GOP
            // or infer compatibility from the codec identifier alone.
            guard let previous = description,
                  CMFormatDescriptionGetMediaSubType(previous) == CMFormatDescriptionGetMediaSubType(input),
                  VTDecompressionSessionCanAcceptFormatDescription(decoder, formatDescription: input)
            else { throw Failure.compressedSample }
        }
        var picture: CVImageBuffer?
        var callbackStatus = noErr
        var callbacks = 0
        var info = VTDecodeInfoFlags()
        let status = VTDecompressionSessionDecodeFrame(decoder, sampleBuffer: sample, flags: [],
                                                         infoFlagsOut: &info) {
            result, flags, image, outputPTS, _ in
            callbacks += 1
            callbackStatus = result
            if result == noErr, !flags.contains(.frameDropped), outputPTS.isNumeric, CMTimeCompare(pts, outputPTS) == 0 {
                picture = image
            }
        }
        guard status == noErr, callbackStatus == noErr, callbacks == 1,
              !info.contains(.frameDropped), let picture else {
            throw Failure.decoder(status == noErr ? callbackStatus : status)
        }
        if decoded == 0 || changed {
            try requireHardware(decoder)
            let codec = String(format: "%08x", CMFormatDescriptionGetMediaSubType(input))
            print("VT start codec_fourcc_hex=\(codec) hardware_selected=true width=\(dimensions.width) height=\(dimensions.height) format=\(format.rawValue)")
        }
        guard CVPixelBufferGetWidth(picture) == Int(dimensions.width),
              CVPixelBufferGetHeight(picture) == Int(dimensions.height),
              let bytes = format.allocationSize(picture) else { throw Failure.surface }
        let pictureFormat = try outputFormat.resolve(picture)
        var timing = CMSampleTimingInfo(duration: duration, presentationTimeStamp: pts,
                                        decodeTimeStamp: .invalid)
        var frame: CMSampleBuffer?
        guard CMSampleBufferCreateReadyWithImageBuffer(allocator: kCFAllocatorDefault,
                    imageBuffer: picture, formatDescription: pictureFormat,
                    sampleTiming: &timing, sampleBufferOut: &frame) == noErr,
              let frame else { throw Failure.surface }
        if changed { description = input }
        decoded += 1
        return (frame, bytes)
    }

    private func readCompressed(from output: AVAssetReaderTrackOutput) throws -> CMSampleBuffer? {
        // Match the qualification probe's treatment of CoreMedia empty markers.
        // Any buffer carrying samples, metadata or storage still reaches validation.
        for _ in 0...16 {
            guard let sample = output.copyNextSampleBuffer() else { return nil }
            if CMSampleBufferGetNumSamples(sample) != 0 ||
                CMSampleBufferGetFormatDescription(sample) != nil ||
                CMSampleBufferGetDataBuffer(sample) != nil ||
                CMSampleBufferGetImageBuffer(sample) != nil {
                return sample
            }
        }
        throw Failure.compressedSample
    }

    func next(from output: AVAssetReaderTrackOutput, reader: AVAssetReader) throws -> CMSampleBuffer? {
        guard let pts = nextPTS else {
            guard waiting.isEmpty, try readCompressed(from: output) == nil, reader.status == .completed,
                  let session, VTDecompressionSessionWaitForAsynchronousFrames(session) == noErr else {
                throw Failure.incomplete
            }
            try requireHardware(session)
            return nil
        }
        guard pts.isNumeric, pts.epoch == 0 else { throw Failure.timing }
        while true {
            if let index = waiting.firstIndex(where: {
                CMTimeCompare(CMSampleBufferGetPresentationTimeStamp($0.sample), pts) == 0
            }) {
                let frame = waiting.remove(at: index).sample
                if cursor.stepInPresentationOrder(byCount: 1) == 1 {
                    let next = cursor.presentationTimeStamp
                    guard next.isNumeric, next.epoch == 0, CMTimeCompare(next, pts) > 0 else {
                        throw Failure.timing
                    }
                    nextPTS = next
                } else {
                    nextPTS = nil
                }
                return frame
            }
            guard waiting.count < Self.reorderFrameLimit else { throw Failure.timing }
            guard let compressed = try readCompressed(from: output) else { throw Failure.incomplete }
            let frame = try decode(compressed)
            guard CMTimeCompare(CMSampleBufferGetPresentationTimeStamp(frame.sample), pts) >= 0,
                  frame.bytes <= Self.reorderByteLimit - waiting.reduce(0, { $0 + $1.bytes }) else {
                throw Failure.timing
            }
            waiting.append(frame)
        }
    }
}

// Only this queue owns the reader or calls enqueue/flush on the renderer.
// The renderer retains queued samples. This code never recycles or modifies
// their pixels, even after a presentation deadline has passed.
private final class Playback {
    private let queue = DispatchQueue(label: "WhateverXe.planar-playback")
    private let layer = AVSampleBufferDisplayLayer()
    private let synchronizer = AVSampleBufferRenderSynchronizer()
    private let reader: AVAssetReader
    private let output: AVAssetReaderTrackOutput
    private let decoder: HardwareDecode?
    private let format: PlanarFormat
    private let preRoll = CMTime(value: 1, timescale: 10)
    private var submitted = PresentationQueue()
    private var started = false
    private var sourceOrigin: CMTime?
    private var lastSourcePTS: CMTime?
    private var lastEnd: CMTime?
    private var pending: Frame?
    private var timer: DispatchSourceTimer?
    private var endOfInput = false
    private var didFinish = false
    private var enqueued = 0
    private var lateBeforeEnqueue = 0

    init(asset: AVURLAsset, track: AVAssetTrack, format: PlanarFormat, view: NSView,
         requireHardware: Bool) throws {
        self.format = format
        reader = try AVAssetReader(asset: asset)
        decoder = requireHardware ? try HardwareDecode(track: track, format: format) : nil
        let settings: [String: Any] = [
            kCVPixelBufferPixelFormatTypeKey as String: format.pixelFormat,
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
        ]
        output = AVAssetReaderTrackOutput(track: track, outputSettings: requireHardware ? nil : settings)
        output.alwaysCopiesSampleData = false
        guard reader.canAdd(output) else { throw Failure.reader }
        reader.add(output)
        layer.videoGravity = .resizeAspect
        view.wantsLayer = true
        view.layer = layer
        synchronizer.addRenderer(layer.sampleBufferRenderer)
        synchronizer.delaysRateChangeUntilHasSufficientMediaData = false
    }

    func start() {
        queue.async {
            guard self.reader.startReading() else { return self.finish(.reader) }
            let timer = DispatchSource.makeTimerSource(queue: self.queue)
            timer.schedule(deadline: .now())
            timer.setEventHandler { [weak self] in self?.advance() }
            self.timer = timer
            timer.activate()
        }
    }

    func close() {
        queue.async {
            self.finish(nil)
            DispatchQueue.main.async { NSApp.terminate(nil) }
        }
    }

    private func schedule(after seconds: Double) {
        // Wake near the next frame deadline instead of polling at a fixed rate.
        let milliseconds = Int(min(100, max(1, seconds * 1000)).rounded(.up))
        timer?.schedule(deadline: .now() + .milliseconds(milliseconds), leeway: .milliseconds(1))
    }

    private func finish(_ failure: Failure?) {
        guard !didFinish else { return }
        didFinish = true
        timer?.cancel()
        timer = nil
        pending = nil
        reader.cancelReading()
        decoder?.invalidate()
        synchronizer.setRate(0, time: synchronizer.currentTime())
        layer.sampleBufferRenderer.flush()
        if let failure {
            fputs("Playback stopped at \(failure)\n", stderr)
            DispatchQueue.main.async { exit(1) }
        }
    }

    private func nextFrame() throws -> Frame? {
        let next: CMSampleBuffer?
        if let decoder {
            next = try decoder.next(from: output, reader: reader)
        } else {
            next = output.copyNextSampleBuffer()
        }
        guard let sample = next else {
            guard reader.status == .completed, started else { throw Failure.reader }
            return nil
        }
        let pts = CMSampleBufferGetPresentationTimeStamp(sample)
        let duration = CMSampleBufferGetDuration(sample)
        guard pts.isNumeric, pts.epoch == 0, duration.isNumeric, duration.epoch == 0,
              CMTimeCompare(duration, .zero) > 0,
              lastSourcePTS.map({ CMTimeCompare(pts, $0) > 0 }) ?? true else {
            throw Failure.timing
        }
        guard CMSampleBufferDataIsReady(sample), CMSampleBufferGetNumSamples(sample) == 1,
              let image = CMSampleBufferGetImageBuffer(sample),
              let bytes = format.allocationSize(image), bytes <= PresentationQueue.byteLimit else {
            throw Failure.surface
        }
        let timelinePTS = CMTimeAdd(CMTimeSubtract(pts, sourceOrigin ?? pts), preRoll)
        let end = CMTimeAdd(timelinePTS, duration)
        guard timelinePTS.isNumeric, end.isNumeric else { throw Failure.timing }
        var timing = CMSampleTimingInfo(duration: duration, presentationTimeStamp: timelinePTS,
                                        decodeTimeStamp: .invalid)
        var timedSample: CMSampleBuffer?
        guard CMSampleBufferCreateCopyWithNewTiming(allocator: kCFAllocatorDefault, sampleBuffer: sample,
                                                    sampleTimingEntryCount: 1, sampleTimingArray: &timing,
                                                    sampleBufferOut: &timedSample) == noErr,
              let timedSample, CMSampleBufferGetImageBuffer(timedSample) === image else {
            throw Failure.surface
        }
        sourceOrigin = sourceOrigin ?? pts
        lastSourcePTS = pts
        return Frame(sample: timedSample, pts: timelinePTS, end: end, bytes: bytes)
    }

    private func advance() {
        do { try feedRenderer() }
        catch let failure as Failure { finish(failure) }
        catch { finish(.reader) }
    }

    private func feedRenderer() throws {
        let renderer = layer.sampleBufferRenderer
        guard renderer.status != .failed, !renderer.requiresFlushToResumeDecoding else {
            throw Failure.renderer
        }

        var now = synchronizer.currentTime()
        submitted.advance(to: now)
        for _ in 0..<PresentationQueue.frameLimit {
            guard !endOfInput, !submitted.isFull, renderer.isReadyForMoreMediaData else {
                break
            }
            if pending == nil { pending = try nextFrame() }
            guard let frame = pending else {
                endOfInput = true
                break
            }
            if started {
                now = synchronizer.currentTime()
                // A synchronous 4K decode may have crossed a presentation
                // deadline since entry. Release expired budget before fitting.
                if let deadline = submitted.nextDeadline, CMTimeCompare(deadline, now) <= 0 {
                    submitted.advance(to: now)
                }
                let delay = CMTimeSubtract(CMTimeSubtract(frame.pts, preRoll), now).seconds
                if delay > 0 { return schedule(after: delay) }
            }
            if !submitted.fits(frame.bytes), let deadline = submitted.nextDeadline {
                return schedule(after: CMTimeSubtract(deadline, now).seconds)
            }

            pending = nil
            if lastEnd.map({ CMTimeCompare(frame.end, $0) > 0 }) ?? true {
                lastEnd = frame.end
            }
            if started && CMTimeCompare(frame.end, now) <= 0 {
                lateBeforeEnqueue += 1
                continue
            }
            // The retimed sample retains the decoder's image and color attachments.
            // No pixel-buffer locking, transfer session or intermediate RGB buffer.
            renderer.enqueue(frame.sample)
            enqueued += 1
            submitted.append(end: frame.end, bytes: frame.bytes)
            if !started {
                started = true
                synchronizer.setRate(1, time: .zero)
            }
        }

        now = synchronizer.currentTime()
        if endOfInput, let lastEnd {
            let remaining = CMTimeSubtract(lastEnd, now).seconds
            if remaining > 0 { return schedule(after: remaining) }
            timer?.cancel()
            timer = nil
            synchronizer.setRate(0, time: now)
            if let decoder {
                print("VT end hardware_selected=true decoded=\(decoder.decoded) enqueued=\(enqueued) late_before_enqueue=\(lateBeforeEnqueue)")
                decoder.invalidate()
                if #available(macOS 14.4, *) {
                    renderer.loadVideoPerformanceMetrics { metrics in
                        if let metrics {
                            print("RENDER total=\(metrics.totalNumberOfFrames) dropped=\(metrics.numberOfDroppedFrames) corrupted=\(metrics.numberOfCorruptedFrames)")
                        } else {
                            print("RENDER metrics=unavailable")
                        }
                        fflush(stdout)
                    }
                }
                fflush(stdout)
            }
        } else if submitted.isFull, let deadline = submitted.nextDeadline {
            schedule(after: CMTimeSubtract(deadline, now).seconds)
        } else {
            schedule(after: 0.008)
        }
    }
}

private final class WindowDelegate: NSObject, NSWindowDelegate {
    let playback: Playback
    init(_ playback: Playback) { self.playback = playback }

    func windowWillClose(_ notification: Notification) {
        playback.close()
    }
}

@main
private enum PlanarPlayback {
    private static func checkSurfaces() -> Bool {
        let attributes = [
            kCVPixelBufferIOSurfacePropertiesKey as String: [String: Any](),
        ] as CFDictionary
        var metadata = OutputFormat()
        for (width, height) in [(1920, 1080), (2560, 1440), (3840, 2160)] {
            for format in [PlanarFormat.nv12, .p010] {
                var buffer: CVPixelBuffer?
                guard CVPixelBufferCreate(kCFAllocatorDefault, width, height, format.pixelFormat,
                                          attributes, &buffer) == kCVReturnSuccess,
                      let buffer, let bytes = format.allocationSize(buffer) else { return false }
                guard let first = try? metadata.resolve(buffer),
                      let second = try? metadata.resolve(buffer), first === second,
                      CMVideoFormatDescriptionMatchesImageBuffer(first, imageBuffer: buffer) else { return false }
                let wrong: PlanarFormat = format == .nv12 ? .p010 : .nv12
                let end = CMTime(value: 1, timescale: 60)
                var queue = PresentationQueue()
                let expected = min(PresentationQueue.frameLimit, PresentationQueue.byteLimit / bytes)
                guard wrong.allocationSize(buffer) == nil, expected > 0 else { return false }
                for _ in 0..<expected {
                    guard queue.fits(bytes) else { return false }
                    queue.append(end: end, bytes: bytes)
                }
                guard !queue.fits(bytes), !queue.fits(PresentationQueue.byteLimit + 1),
                      queue.nextDeadline == end else { return false }
                queue.advance(to: end)
                guard queue.fits(bytes), queue.nextDeadline == nil else { return false }
                print("\(format.rawValue) \(width)x\(height) allocation=\(bytes) queue_limit=\(expected)")
            }
        }
        var staggered = PresentationQueue()
        let limit = PresentationQueue.byteLimit
        let early = CMTime(value: 1, timescale: 60)
        let late = CMTime(value: 2, timescale: 60)
        staggered.append(end: late, bytes: limit - 1024)
        staggered.append(end: early, bytes: 1024)
        guard !staggered.fits(1), staggered.nextDeadline == early else { return false }
        staggered.advance(to: early)
        staggered.advance(to: early)
        guard staggered.fits(1024), !staggered.fits(1025), staggered.nextDeadline == late else { return false }
        staggered.advance(to: late)
        guard staggered.fits(limit), !staggered.fits(0) else { return false }
        print("PASS: shared NV12/P010 plane admission and staggered queue budgets")
        return true
    }

    @MainActor static func main() {
        if CommandLine.arguments.dropFirst().elementsEqual(["--self-test"]) {
            exit(checkSurfaces() ? 0 : 1)
        }
        let app = NSApplication.shared
        Task { await open(app) }
        app.run()
    }

    @MainActor private static var retainedWindow: (NSWindow, WindowDelegate)?

    @MainActor private static func open(_ app: NSApplication) async {
        var args = Array(CommandLine.arguments.dropFirst())
        let requireHardware = args.first == "--require-hardware"
        if requireHardware { args.removeFirst() }
        guard args.count == 2, let format = PlanarFormat(rawValue: args[0]) else {
            fputs("Usage: planar_playback [--require-hardware] nv12|p010 local-clear-video\n", stderr)
            exit(2)
        }

        do {
            let url = URL(fileURLWithPath: args[1])
            let values = try url.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
            guard values.isRegularFile == true, let size = values.fileSize,
                  size > 0 else { throw Failure.input }
            app.setActivationPolicy(.regular)
            let asset = AVURLAsset(url: url, options: requireHardware ?
                [AVURLAssetPreferPreciseDurationAndTimingKey: true] : nil)
            guard try await asset.load(.hasProtectedContent) == false else { throw Failure.input }
            let tracks = try await asset.loadTracks(withMediaType: .video)
            guard tracks.count == 1 else { throw Failure.input }
            let bounds = NSRect(x: 0, y: 0, width: 960, height: 540)
            let window = NSWindow(contentRect: bounds,
                                  styleMask: [.titled, .closable, .resizable, .miniaturizable],
                                  backing: .buffered, defer: false)
            let view = NSView(frame: bounds)
            window.contentView = view
            window.title = "WhateverXe · \(format.rawValue.uppercased())"
            window.collectionBehavior = .fullScreenPrimary
            let playback = try Playback(asset: asset, track: tracks[0], format: format, view: view,
                                        requireHardware: requireHardware)
            let delegate = WindowDelegate(playback)
            window.delegate = delegate
            window.center()
            window.makeKeyAndOrderFront(nil)
            app.activate(ignoringOtherApps: true)
            playback.start()
            retainedWindow = (window, delegate)
        } catch {
            fputs("Could not open the local clear-video track (\(error)).\n", stderr)
            exit(1)
        }
    }
}
