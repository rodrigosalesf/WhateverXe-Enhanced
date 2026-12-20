import AVFoundation
import Darwin
import Foundation
import Metal
import WexVideoEffects

private enum CLIError: Error, LocalizedError {
    case usage, device, output, fileType

    var errorDescription: String? {
        switch self {
        case .usage: return "Usage: wex_video_effect [--cpu | --metal 0xREGISTRY] [--main10] saturation exposure input output.mp4"
        case .device: return "The requested physical Metal registry ID is unavailable."
        case .output: return "The output cannot be published to a new file in the specified directory."
        case .fileType: return "Use an .mp4 output file."
        }
    }
}

private final class Count: @unchecked Sendable {
    private let lock = NSLock()
    private var frames = 0

    func increment() {
        lock.lock()
        frames += 1
        lock.unlock()
    }

    var value: Int {
        lock.lock()
        defer { lock.unlock() }
        return frames
    }
}

@main
private struct ExportApp {
    private static func run() async throws {
        let arguments = Array(CommandLine.arguments.dropFirst())
        let backend: VideoComposer.Backend
        let deviceIdentity: String
        var offset: Int
        switch arguments.first {
        case "--cpu":
            backend = .software
            deviceIdentity = "Core Image software renderer"
            offset = 1
        case "--metal":
            guard arguments.count >= 2,
                  arguments[1].hasPrefix("0x"),
                  let registry = UInt64(arguments[1].dropFirst(2), radix: 16), registry != 0,
                  let device = MTLCopyAllDevices().first(where: { $0.registryID == registry }) else {
                throw CLIError.device
            }
            backend = .metal(device)
            deviceIdentity = "\(device.name) (0x\(String(device.registryID, radix: 16)))"
            offset = 2
        default:
            guard let device = MTLCreateSystemDefaultDevice() else { throw CLIError.device }
            backend = .metal(device)
            deviceIdentity = "\(device.name) (0x\(String(device.registryID, radix: 16)))"
            offset = 0
        }
        let main10 = arguments.dropFirst(offset).first == "--main10"
        if main10 { offset += 1 }
        guard arguments.count == offset + 4,
              let saturation = Double(arguments[offset]), let exposure = Double(arguments[offset + 1]) else {
            throw CLIError.usage
        }
        let input = URL(fileURLWithPath: arguments[offset + 2]).standardizedFileURL
        let output = URL(fileURLWithPath: arguments[offset + 3]).standardizedFileURL
        guard output.pathExtension.lowercased() == "mp4" else { throw CLIError.fileType }
        guard !FileManager.default.fileExists(atPath: output.path) else { throw CLIError.output }
        let effect = try VideoEffect(saturation: saturation, exposure: exposure)
        let asset = AVURLAsset(url: input)
        if main10 { try await Main10SDR.validate(asset, role: "input") }
        let composer = VideoComposer(backend: backend, highPrecision: main10)
        let count = Count()
        let started = DispatchTime.now().uptimeNanoseconds
        let composition = try await composer.composition(for: asset, effect: effect, didProcessFrame: { count.increment() })
        let preset = main10 ? AVAssetExportPresetHEVCHighestQuality : AVAssetExportPresetHighestQuality
        guard let session = AVAssetExportSession(asset: asset, presetName: preset),
              session.supportedFileTypes.contains(.mp4) else { throw VideoEffect.Failure.unavailableExporter }
        session.videoComposition = composition
        // Export to a sibling temporary directory and publish without replacing a completed file.
        let staging = output.deletingLastPathComponent().appendingPathComponent(".wex-export-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: staging, withIntermediateDirectories: false,
                                               attributes: [.posixPermissions: 0o700])
        defer { try? FileManager.default.removeItem(at: staging) }
        let stagedFile = staging.appendingPathComponent("rendered.mp4")
        try await session.export(to: stagedFile, as: .mp4)
        guard count.value > 0 else { throw VideoEffect.Failure.noFilteredFrames }
        if main10 { try await Main10SDR.validate(AVURLAsset(url: stagedFile), role: "output") }
        guard link(stagedFile.path, output.path) == 0 else { throw CLIError.output }
        let elapsed = Double(DispatchTime.now().uptimeNanoseconds - started) / 1_000_000
        var report: [String: Any] = [
            "renderer": deviceIdentity, "filteredCallbacks": count.value, "elapsedMs": elapsed,
            "width": composition.renderSize.width, "height": composition.renderSize.height,
        ]
        if main10 { report["format"] = "HEVC 10-bit SDR BT.709 video range" }
        let json = try JSONSerialization.data(withJSONObject: report, options: [.sortedKeys])
        print(String(decoding: json, as: UTF8.self))
    }

    static func main() async {
        do { try await run() }
        catch {
            fputs("wex_video_effect: \(error.localizedDescription)\n", stderr)
            exit(1)
        }
    }
}
