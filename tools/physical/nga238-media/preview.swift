import AppKit
import AVFoundation
import AVKit
import CoreVideo
import Darwin
import Metal
import UniformTypeIdentifiers
import WexVideoEffects

@MainActor
private final class Preview: NSObject, NSApplicationDelegate {
    let input: URL?
    let smoke: Bool
    private var window: NSWindow?
    private var player: AVPlayer?

    init(input: URL?, smoke: Bool) {
        self.input = input
        self.smoke = smoke
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        Task {
            do { try await open() }
            catch {
                fputs("WexVideoPreview: \(error.localizedDescription)\n", stderr)
                exit(1)
            }
        }
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }

    private func open() async throws {
        let video: URL
        if let input {
            video = input
        } else {
            let picker = NSOpenPanel()
            picker.allowedContentTypes = [.movie]
            picker.allowsMultipleSelection = false
            guard picker.runModal() == .OK, let selected = picker.url else {
                NSApplication.shared.terminate(nil)
                return
            }
            video = selected
        }
        guard let device = MTLCreateSystemDefaultDevice() else { throw PreviewError.device }
        let asset = AVURLAsset(url: video)
        let composer = VideoComposer(backend: .metal(device))
        let item = AVPlayerItem(asset: asset)
        item.videoComposition = try await composer.composition(for: asset, effect: VideoEffect(saturation: 0))
        let output = AVPlayerItemVideoOutput(pixelBufferAttributes: [
            kCVPixelBufferPixelFormatTypeKey as String: Int(kCVPixelFormatType_32BGRA)
        ])
        if smoke { item.add(output) }

        let player = AVPlayer(playerItem: item)
        player.isMuted = smoke
        self.player = player
        let view = AVPlayerView()
        view.player = player
        view.controlsStyle = .inline
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 800, height: 450),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered, defer: false)
        window.title = "\(video.lastPathComponent) — Monochrome"
        window.contentView = view
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApplication.shared.activate()
        self.window = window
        player.play()
        if smoke { try await verify(output, device: device) }
    }

    private func verify(_ output: AVPlayerItemVideoOutput, device: MTLDevice) async throws {
        let deadline = DispatchTime.now().uptimeNanoseconds + 20_000_000_000
        var frames = 0
        while DispatchTime.now().uptimeNanoseconds < deadline {
            try await Task.sleep(for: .milliseconds(100))
            let due = output.itemTime(forHostTime: CACurrentMediaTime())
            if output.hasNewPixelBuffer(forItemTime: due),
               let pixel = output.copyPixelBuffer(forItemTime: due, itemTimeForDisplay: nil) {
                try Self.verifyPixels(pixel)
                frames += 1
                if frames == 12 {
                    print("PASS AVPlayerView composition readback frames=\(frames) registry=0x\(String(device.registryID, radix: 16))")
                    exit(0)
                }
            }
            if player?.currentItem?.status == .failed { throw player?.currentItem?.error ?? PreviewError.frame }
        }
        throw PreviewError.frame
    }

    private static func verifyPixels(_ pixel: CVPixelBuffer) throws {
        guard CVPixelBufferGetPixelFormatType(pixel) == kCVPixelFormatType_32BGRA,
              CVPixelBufferLockBaseAddress(pixel, .readOnly) == kCVReturnSuccess else { throw PreviewError.frame }
        defer { CVPixelBufferUnlockBaseAddress(pixel, .readOnly) }
        guard let base = CVPixelBufferGetBaseAddress(pixel) else { throw PreviewError.frame }
        let bytes = base.assumingMemoryBound(to: UInt8.self)
        let row = CVPixelBufferGetBytesPerRow(pixel)
        let width = CVPixelBufferGetWidth(pixel), height = CVPixelBufferGetHeight(pixel)
        for y in stride(from: height / 8, to: height, by: max(1, height / 8)) {
            for x in stride(from: width / 8, to: width, by: max(1, width / 8)) {
                let offset = y * row + 4 * x
                let b = Int(bytes[offset]), g = Int(bytes[offset + 1]), r = Int(bytes[offset + 2])
                guard max(b, g, r) - min(b, g, r) <= 3 else { throw PreviewError.color }
            }
        }
    }
}

private enum PreviewError: Error, LocalizedError {
    case device, frame, color
    var errorDescription: String? {
        switch self {
        case .device: return "Metal device unavailable."
        case .frame: return "AVPlayer did not deliver the required composed frames."
        case .color: return "The composed output retained chroma."
        }
    }
}

@main
private struct App {
    @MainActor
    static func main() {
        let values = Array(CommandLine.arguments.dropFirst())
        guard values.isEmpty || (values.count == 1 && !values[0].hasPrefix("--"))
                || (values.count == 2 && values[0] == "--smoke") else {
            fputs("Usage: WexVideoPreview [--smoke] input\n", stderr)
            exit(2)
        }
        let app = NSApplication.shared
        app.setActivationPolicy(.regular)
        let input = values.last.map { URL(fileURLWithPath: $0) }
        let delegate = Preview(input: input, smoke: values.count == 2)
        app.delegate = delegate
        withExtendedLifetime(delegate) { app.run() }
    }
}
