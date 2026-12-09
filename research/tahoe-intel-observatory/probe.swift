import Foundation
import CoreGraphics
import Metal
import VideoToolbox
import IOSurface
import CoreImage
import QuartzCore

var report: [String: Any] = [:]
let display = CGMainDisplayID()
report["display"] = ["id": Int(display), "width": CGDisplayPixelsWide(display), "height": CGDisplayPixelsHigh(display), "builtin": CGDisplayIsBuiltin(display) != 0]
report["video_decode"] = ["h264": VTIsHardwareDecodeSupported(kCMVideoCodecType_H264), "hevc": VTIsHardwareDecodeSupported(kCMVideoCodecType_HEVC), "vp9": VTIsHardwareDecodeSupported(kCMVideoCodecType_VP9), "av1": VTIsHardwareDecodeSupported(kCMVideoCodecType_AV1)]
let surface = IOSurfaceCreate([kIOSurfaceWidth: 16, kIOSurfaceHeight: 16, kIOSurfaceBytesPerElement: 4, kIOSurfaceBytesPerRow: 64, kIOSurfaceAllocSize: 1024] as CFDictionary)
if let surface = surface {
    let lock = IOSurfaceLock(surface, [], nil)
    if lock == 0 {
        let ptr = IOSurfaceGetBaseAddress(surface).assumingMemoryBound(to: UInt8.self)
        ptr[0] = 0x5a
        let verified = ptr[0] == 0x5a
        let unlock = IOSurfaceUnlock(surface, [], nil)
        report["iosurface"] = ["created": true, "cpu_readback": verified, "unlock": Int(unlock), "bytes_per_row": IOSurfaceGetBytesPerRow(surface), "allocation": IOSurfaceGetAllocSize(surface)]
    } else {
        report["iosurface"] = ["created": true, "lock": Int(lock)]
    }
} else { report["iosurface"] = ["created": false] }
if let mode = CGDisplayCopyDisplayMode(display) {
    report["display_mode"] = ["width": mode.width, "height": mode.height, "pixel_width": mode.pixelWidth, "pixel_height": mode.pixelHeight, "refresh_hz": mode.refreshRate]
}
report["video_encode_capability_query"] = "not_tested"
report["core_animation"] = ["layer_created": CALayer().bounds == .zero]
let ci = CIContext(options: [.useSoftwareRenderer: true])
let sample = CIImage(color: CIColor(red: 1, green: 0, blue: 0)).cropped(to: CGRect(x: 0, y: 0, width: 16, height: 16))
report["core_image_cpu"] = ["rendered": ci.createCGImage(sample, from: sample.extent) != nil]
func blitProbe(_ device: MTLDevice) -> String {
    guard let queue = device.makeCommandQueue(),
          let buffer = device.makeBuffer(length: 4096, options: .storageModeShared),
          let command = queue.makeCommandBuffer(),
          let encoder = command.makeBlitCommandEncoder() else { return "unavailable" }
    memset(buffer.contents(), 0, 4096)
    encoder.fill(buffer: buffer, range: 0..<4096, value: 0x5a)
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
    ["name": device.name, "registry_id": String(device.registryID), "low_power": device.isLowPower, "unified_memory": device.hasUnifiedMemory, "mac2": device.supportsFamily(.mac2), "max_buffer_length": device.maxBufferLength, "max_threads_per_group": [device.maxThreadsPerThreadgroup.width, device.maxThreadsPerThreadgroup.height, device.maxThreadsPerThreadgroup.depth], "removable": device.isRemovable, "headless": device.isHeadless, "recommended_working_set_bytes": device.recommendedMaxWorkingSetSize, "blit_readback": blitProbe(device)]
}
let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(json)
print()
