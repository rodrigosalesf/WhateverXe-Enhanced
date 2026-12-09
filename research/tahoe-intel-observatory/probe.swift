import Foundation
import CoreGraphics
import Metal
import VideoToolbox
import IOSurface

var report: [String: Any] = [:]
let display = CGMainDisplayID()
report["display"] = ["id": Int(display), "width": CGDisplayPixelsWide(display), "height": CGDisplayPixelsHigh(display), "builtin": CGDisplayIsBuiltin(display) != 0]
report["video_decode"] = ["h264": VTIsHardwareDecodeSupported(kCMVideoCodecType_H264), "hevc": VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC), "vp9": VTIsHardwareDecodeSupported(kCMVideoCodecType_VP9), "av1": VTIsHardwareDecodeSupported(kCMVideoCodecType_AV1)]
let surface = IOSurfaceCreate([kIOSurfaceWidth: 16, kIOSurfaceHeight: 16, kIOSurfaceBytesPerElement: 4, kIOSurfaceBytesPerRow: 64, kIOSurfaceAllocSize: 1024] as CFDictionary)
report["iosurface"] = surface == nil ? "unavailable" : "created"
func blitProbe(_ device: MTLDevice) -> String {
    guard let queue = device.makeCommandQueue(),
          let buffer = device.makeBuffer(length: 4096, options: .storageModeShared),
          let command = queue.makeCommandBuffer(),
          let encoder = command.makeBlitCommandEncoder() else { return "unavailable" }
    memset(buffer.contents(), 0, 4096)
    encoder.fill(buffer: buffer, range: NSRange(location: 0, length: 4096), value: 0x5a)
    encoder.endEncoding()
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    command.commit()
    guard done.wait(timeout: .now() + 10) == .success else { return "timeout" }
    guard command.status == .completed else { return "command_failed" }
    let bytes = buffer.contents().assumingMemoryBound(to: UInt8.self)
    return (0..<4096).allSatisfy { bytes[$0] == 0x5a } ? "pass" : "readback_mismatch"
}
report["metal_devices"] = MTLCopyAllDevices().map { device -> [String: Any] in
    ["name": device.name, "registry_id": String(device.registryID), "low_power": device.isLowPower, "unified_memory": device.hasUnifiedMemory, "mac2": device.supportsFamily(.mac2), "blit_readback": blitProbe(device)]
}
let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(json)
print()
