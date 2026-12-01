// Read-only color profile and display mode evidence. No profile installation,
// gamma writes or WindowServer changes. Run from the logged-in macOS desktop.
import Foundation
import CoreGraphics
import CryptoKit

func digest(_ data: Data) -> String {
    SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
}

// Read the public CoreGraphics transfer table, not indexed hardware LUTs.
// Keep the sample budget bounded; an unavailable session is not a match.
func transferDigest(_ red: [CGGammaValue], _ green: [CGGammaValue],
                    _ blue: [CGGammaValue], count: Int) -> String? {
    guard count > 0, count <= 4096,
          red.count >= count, green.count >= count, blue.count >= count else { return nil }
    var data = Data()
    for channel in [red, green, blue] {
        for value in channel.prefix(count) {
            guard value.isFinite else { return nil }
            var bits = value.bitPattern.littleEndian
            withUnsafeBytes(of: &bits) { data.append(contentsOf: $0) }
        }
    }
    return digest(data)
}

func transferEvidence(_ id: CGDirectDisplayID) -> [String: Any] {
    let capacity = CGDisplayGammaTableCapacity(id)
    guard capacity > 0, capacity <= 4096 else { return ["status": "unavailable"] }
    var red = [CGGammaValue](repeating: 0, count: Int(capacity))
    var green = red
    var blue = red
    var count: UInt32 = 0
    guard CGGetDisplayTransferByTable(id, capacity, &red, &green, &blue, &count) == .success,
          count <= capacity,
          let hash = transferDigest(red, green, blue, count: Int(count)) else {
        return ["status": "unavailable"]
    }
    return ["status": "user-space-observation", "samples": count, "sha256": hash]
}

func run() throws -> [String: Any] {
    var count: UInt32 = 0
    guard CGGetActiveDisplayList(0, nil, &count) == .success, count <= 32 else {
        throw NSError(domain: "E6Display", code: 1)
    }
    var ids = [CGDirectDisplayID](repeating: 0, count: Int(count))
    guard CGGetActiveDisplayList(count, &ids, &count) == .success,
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
        row["gamma_transfer"] = transferEvidence(id)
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
        let a: [CGGammaValue] = [0, 0.5, 1]
        let b: [CGGammaValue] = [0, 0.25, 1]
        guard let original = transferDigest(a, a, a, count: 3),
              original == transferDigest(a, a, a, count: 3),
              original != transferDigest(a, b, a, count: 3),
              transferDigest(a, a, a, count: 4) == nil,
              transferDigest(a, [0, .nan, 1], a, count: 3) == nil else { exit(1) }
        print("PASS E6 ICC and gamma fingerprint host-only")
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
