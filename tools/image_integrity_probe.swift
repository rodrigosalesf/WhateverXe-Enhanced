// Bounded, offscreen Core Image and Image I/O check of generated opaque pixels.
import CoreGraphics
import CoreImage
import Darwin
import Foundation
import ImageIO
import Metal
import UniformTypeIdentifiers

let srgb = CGColorSpace(name: CGColorSpace.sRGB)!
let inputLevels: [UInt8] = [16, 64, 128, 224]

func rgba(_ image: CGImage) -> Data? {
    let stride = image.width * 4
    var data = Data(count: stride * image.height)
    let drawn = data.withUnsafeMutableBytes { bytes -> Bool in
        let format = CGBitmapInfo.byteOrder32Big.rawValue | CGImageAlphaInfo.premultipliedLast.rawValue
        guard let context = CGContext(data: bytes.baseAddress, width: image.width, height: image.height,
                                      bitsPerComponent: 8, bytesPerRow: stride, space: srgb,
                                      bitmapInfo: format) else { return false }
        context.setBlendMode(.copy)
        context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
        return true
    }
    return drawn ? data : nil
}

func stripeError(_ data: Data, width: Int, height: Int, expected: [UInt8]) -> Int {
    var error = 0
    for (index, level) in expected.enumerated() {
        let x = (2 * index + 1) * width / (2 * expected.count)
        for y in [height / 4, height / 2, height * 3 / 4] {
            let offset = (y * width + x) * 4
            for channel in 0..<3 {
                error = max(error, abs(Int(data[offset + channel]) - Int(level)))
            }
            error = max(error, 255 - Int(data[offset + 3]))
        }
    }
    return error
}

func decodedImage(_ data: Data) -> CGImage? {
    guard let source = CGImageSourceCreateWithData(data as CFData, nil),
          CGImageSourceGetCount(source) == 1,
          CGImageSourceGetStatus(source) == .statusComplete,
          let image = CGImageSourceCreateImageAtIndex(source, 0, nil),
          CGImageSourceGetStatusAtIndex(source, 0) == .statusComplete else { return nil }
    return image
}

func roundtrip(_ image: CGImage, reference: Data, type: UTType, expected: [UInt8]) -> [String: Any] {
    let encoded = NSMutableData()
    guard let destination = CGImageDestinationCreateWithData(encoded, type.identifier as CFString, 1, nil) else {
        return ["status": "encoder-unavailable"]
    }
    let options = [kCGImageDestinationLossyCompressionQuality: 0.8] as CFDictionary
    CGImageDestinationAddImage(destination, image, type == .heic ? options : nil)
    guard CGImageDestinationFinalize(destination) else { return ["status": "encode-failed"] }
    guard let decoded = decodedImage(encoded as Data) else { return ["status": "decode-failed"] }
    guard image.width == decoded.width && image.height == decoded.height else {
        return ["status": "dimension-mismatch", "width": decoded.width, "height": decoded.height]
    }
    guard let pixels = rgba(decoded) else { return ["status": "pixel-buffer-unavailable"] }
    let error = stripeError(pixels, width: image.width, height: image.height, expected: expected)
    let limit = type == .heic ? 20 : 2
    let matches = type == .heic ? error <= limit : pixels == reference
    return ["status": matches ? "pass" : "pixel-mismatch", "encoded_bytes": encoded.length,
            "max_sample_channel_error": error, "width": decoded.width, "height": decoded.height,
            "comparison": type == .heic ? "stripe-interiors-8bit-srgb" : "exact-rgba-all-pixels"]
}

func render(_ context: CIContext, width: Int, height: Int) -> [String: Any] {
    let extent = CGRect(x: 0, y: 0, width: width, height: height)
    var input = CIImage(color: CIColor(red: 0, green: 0, blue: 0)).cropped(to: extent)
    for (index, level) in inputLevels.enumerated() {
        let channel = CGFloat(level) / 255
        let stripe = CGRect(x: index * width / 4, y: 0, width: width / 4, height: height)
        let rgb = CGColor(colorSpace: srgb, components: [channel, channel, channel, 1])!
        let color = CIColor(cgColor: rgb)
        input = CIImage(color: color).cropped(to: stripe).composited(over: input)
    }
    let filtered = input.applyingFilter("CIColorInvert")
    let start = DispatchTime.now().uptimeNanoseconds
    guard let image = context.createCGImage(filtered, from: extent, format: .RGBA8, colorSpace: srgb),
          image.width == width, image.height == height else { return ["status": "render-failed"] }
    let renderMS = Double(DispatchTime.now().uptimeNanoseconds - start) / 1_000_000
    guard let pixels = rgba(image) else { return ["status": "pixel-buffer-unavailable"] }
    let expected = inputLevels.map { 255 - $0 }
    let error = stripeError(pixels, width: width, height: height, expected: expected)
    return ["status": error <= 2 ? "pass" : "pixel-mismatch",
            "max_sample_channel_error": error, "render_call_ms": renderMS, "width": width, "height": height,
            "png": roundtrip(image, reference: pixels, type: .png, expected: expected),
            "heic": roundtrip(image, reference: pixels, type: .heic, expected: expected)]
}

let options: [CIContextOption: Any] = [.workingColorSpace: srgb, .outputColorSpace: srgb]
let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] {
    let width = 8, height = 4
    let levels: [UInt8] = [239, 191, 127, 31]
    let row = levels.flatMap { level in Array(repeating: [level, level, level, UInt8(255)], count: 2).flatMap { $0 } }
    var pixels = Data(Array(repeating: row, count: height).flatMap { $0 })
    guard stripeError(pixels, width: width, height: height, expected: levels) == 0,
          decodedImage(Data([137, 80, 78, 71, 13, 10, 26, 10])) == nil else { exit(1) }
    pixels[(width + 1) * 4] = 0
    guard stripeError(pixels, width: width, height: height, expected: levels) == 239 else { exit(1) }
    let cpu = CIContext(options: options.merging([.useSoftwareRenderer: true]) { _, new in new })
    let result = render(cpu, width: 32, height: 24)
    guard result["status"] as? String == "pass",
          (result["png"] as? [String: Any])?["status"] as? String == "pass" else { exit(1) }
    print("PASS generated stripe oracle, corrupt input rejection and software Core Image/PNG")
    exit(0)
}
guard args.isEmpty else {
    fputs("Usage: image_integrity_probe [--self-test]\n", stderr)
    exit(2)
}

func samples(_ context: CIContext) -> [[String: Any]] {
    [(1920, 1080), (3840, 2160)].map { width, height in
        autoreleasepool { render(context, width: width, height: height) }
    }
}

let cpu = CIContext(options: options.merging([.useSoftwareRenderer: true]) { _, new in new })
var report: [String: Any] = ["schema": 1, "cpu": samples(cpu),
                            "scope": "synthetic offscreen images; single render calls"]
if let device = MTLCreateSystemDefaultDevice() {
    report["metal_device"] = device.name
    report["metal_context"] = samples(CIContext(mtlDevice: device, options: options))
} else {
    report["metal_context"] = ["status": "device-unavailable"]
}
let data = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(data)
print()
