// Read-only color profile and display mode evidence. No profile installation,
// gamma writes or WindowServer changes. Run from the logged-in macOS desktop.
import Foundation
import CoreGraphics
import CryptoKit

func digest(_ data: Data) -> String {
    SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
}

func run() throws -> [String: Any] {
    var count: UInt32 = 0
    guard CGGetActiveDisplayList(0, nil, &count) == .success, count <= 32 else {
        throw NSError(domain: "E6Display", code: 1)
    }
    // Use the full bounded capacity so a newly attached display is not truncated.
    let capacity: UInt32 = 32
    var ids = [CGDirectDisplayID](repeating: 0, count: Int(capacity))
    guard CGGetActiveDisplayList(capacity, &ids, &count) == .success,
          Int(count) <= ids.count else {
        throw NSError(domain: "E6Display", code: 2)
    }
    let displays: [[String: Any]] = ids.prefix(Int(count)).map { id in
        var row: [String: Any] = [
            "built_in": CGDisplayIsBuiltin(id) != 0,
            "vendor": CGDisplayVendorNumber(id),
            "product": CGDisplayModelNumber(id)
        ]
        if let mode = CGDisplayCopyDisplayMode(id) {
            row["width"] = mode.width
            row["height"] = mode.height
            row["pixel_width"] = mode.pixelWidth
            row["pixel_height"] = mode.pixelHeight
            row["refresh_hz"] = mode.refreshRate
        }
        // Explicit optional works with both nullable and nonnull SDK imports.
        let displayColor: CGColorSpace? = CGDisplayCopyColorSpace(id)
        if let color = displayColor {
            row["components"] = color.numberOfComponents
            if let profile = color.copyICCData() {
                let data = profile as Data
                row["icc_sha256"] = digest(data)
                row["icc_bytes"] = data.count
            }
        }
        return row
    }
    return ["schema": 1, "os": ProcessInfo.processInfo.operatingSystemVersionString,
            "displays": displays, "status": "user-space-observation",
            "limitation": "ICC and display mode do not prove scanout, panel bit depth or calibration accuracy."]
}

do {
    let args = Array(CommandLine.arguments.dropFirst())
    if args == ["--self-test"] {
        guard digest(Data("abc".utf8)) ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" else {
            exit(1)
        }
        print("PASS E6 ICC fingerprint host-only")
    } else if args.isEmpty {
        let data = try JSONSerialization.data(withJSONObject: run(), options: [.prettyPrinted, .sortedKeys])
        print(String(decoding: data, as: UTF8.self))
    } else {
        exit(2)
    }
} catch {
    FileHandle.standardError.write(Data("E6 profile observation unavailable\n".utf8))
    exit(1)
}
