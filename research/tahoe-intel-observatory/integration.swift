import Foundation
import CoreGraphics
import CoreAudio
import Metal
import IOKit
import IOKit.ps
import IOSurface

func address(_ selector: AudioObjectPropertySelector, _ scope: AudioObjectPropertyScope = kAudioObjectPropertyScopeGlobal) -> AudioObjectPropertyAddress {
    AudioObjectPropertyAddress(mSelector: selector, mScope: scope, mElement: kAudioObjectPropertyElementMain)
}
func uintProperty(_ device: AudioObjectID, _ selector: AudioObjectPropertySelector) -> [String: Any] {
    var a = address(selector)
    var value: UInt32 = 0
    var size = UInt32(MemoryLayout<UInt32>.size)
    let status = AudioObjectGetPropertyData(device, &a, 0, nil, &size, &value)
    var result: [String: Any] = ["status": Int(status)]
    if status == 0 { result["value"] = Int(value) }
    return result
}
func streamCount(_ device: AudioObjectID, _ scope: AudioObjectPropertyScope) -> [String: Any] {
    var a = address(kAudioDevicePropertyStreams, scope)
    var size: UInt32 = 0
    let status = AudioObjectGetPropertyDataSize(device, &a, 0, nil, &size)
    var result: [String: Any] = ["status": Int(status)]
    if status == 0 { result["count"] = Int(size) / MemoryLayout<AudioStreamID>.size }
    return result
}
func audioInventory() -> [String: Any] {
    let system = AudioObjectID(kAudioObjectSystemObject)
    var a = address(kAudioHardwarePropertyDevices)
    var size: UInt32 = 0
    let status = AudioObjectGetPropertyDataSize(system, &a, 0, nil, &size)
    guard status == 0 else { return ["status": Int(status)] }
    var devices = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.size)
    if devices.isEmpty { return ["status": 0, "devices": []] }
    let readStatus = devices.withUnsafeMutableBytes { AudioObjectGetPropertyData(system, &a, 0, nil, &size, $0.baseAddress!) }
    guard readStatus == 0 else { return ["status": Int(readStatus)] }
    let actual = min(devices.count, Int(size) / MemoryLayout<AudioDeviceID>.size)
    let rows = devices.prefix(actual).map { device -> [String: Any] in
        let t = uintProperty(device, kAudioDevicePropertyTransportType)
        let v = t["value"] as? Int
        var rate: Float64 = 0
        var rateSize = UInt32(MemoryLayout<Float64>.size)
        var ra = address(kAudioDevicePropertyNominalSampleRate)
        let rs = AudioObjectGetPropertyData(device, &ra, 0, nil, &rateSize, &rate)
        var result: [String: Any] = ["id": Int(device), "transport": t, "hdmi": v == Int(kAudioDeviceTransportTypeHDMI), "displayport": v == Int(kAudioDeviceTransportTypeDisplayPort), "input_streams": streamCount(device, kAudioObjectPropertyScopeInput), "output_streams": streamCount(device, kAudioObjectPropertyScopeOutput), "rate_status": Int(rs)]
        if rs == 0 && rate.isFinite { result["nominal_sample_rate"] = rate }
        return result
    }
    return ["status": 0, "devices": rows, "physical_hdmi_playback": "not_tested"]
}

func colorProbe() -> [String: Any] {
    let id = CGMainDisplayID()
    let modeList = (CGDisplayCopyAllDisplayModes(id, nil) as? [CGDisplayMode] ?? []).map { m -> [String: Any] in
        ["width": m.width, "height": m.height, "pixel_width": m.pixelWidth, "pixel_height": m.pixelHeight, "refresh_hz": m.refreshRate, "usable_for_desktop": m.isUsableForDesktopGUI()]
    }
    var result: [String: Any] = ["display_id": Int(id), "builtin": CGDisplayIsBuiltin(id) != 0, "modes": modeList, "physical_connector": "not_inferred", "physical_panel_depth": "not_inferred"]
    let space = CGDisplayCopyColorSpace(id)
    result["display_color_space"] = ["name": space.name.map { $0 as String } ?? "unnamed", "components": space.numberOfComponents, "model": Int(space.model.rawValue)]
    if let srgb = CGColorSpace(name: CGColorSpace.sRGB), let p3 = CGColorSpace(name: CGColorSpace.displayP3) {
        let samples: [[CGFloat]] = [[1,0,0,1],[0,1,0,1],[0,0,1,1],[0.5,0.5,0.5,1]]
        result["srgb_to_p3"] = samples.map { sample -> [String: Any] in
            let output = CGColor(colorSpace: srgb, components: sample)?.converted(to: p3, intent: .relativeColorimetric, options: nil)
            return ["input": sample.map(Double.init), "output": output?.components?.map { Double($0) } ?? []]
        }
    }
    return result
}

func transferProbe(_ d: MTLDevice, _ count: Int) -> [String: Any] {
    guard let q = d.makeCommandQueue(), let buf = d.makeBuffer(length: count, options: .storageModeShared), let cmd = q.makeCommandBuffer(), let enc = cmd.makeBlitCommandEncoder() else { return ["bytes": count, "status": "unavailable"] }
    let start = ProcessInfo.processInfo.systemUptime
    memset(buf.contents(), 0, count)
    enc.fill(buffer: buf, range: 0..<count, value: 0x7c)
    enc.endEncoding()
    let done = DispatchSemaphore(value: 0)
    cmd.addCompletedHandler { _ in done.signal() }
    cmd.commit()
    guard done.wait(timeout: .now() + 10) == .success else { return ["bytes": count, "status": "timeout"] }
    let elapsed = ProcessInfo.processInfo.systemUptime - start
    guard cmd.status == .completed else { return ["bytes": count, "status": "command_failed"] }
    let bytes = buf.contents().assumingMemoryBound(to: UInt8.self)
    let correct = (0..<count).allSatisfy { bytes[$0] == 0x7c }
    var result: [String: Any] = ["bytes": count, "status": correct ? "pass" : "readback_mismatch", "cpu_wall_seconds": elapsed]
    if cmd.gpuStartTime > 0 && cmd.gpuEndTime >= cmd.gpuStartTime { result["gpu_seconds"] = cmd.gpuEndTime - cmd.gpuStartTime }
    return result
}

func sharingProbe(_ device: MTLDevice) -> [String: Any] {
    guard let surface = IOSurfaceCreate([kIOSurfaceWidth: 16, kIOSurfaceHeight: 16, kIOSurfaceBytesPerElement: 4, kIOSurfaceBytesPerRow: 64, kIOSurfaceAllocSize: 1024] as CFDictionary) else { return ["surface": false] }
    let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 16, height: 16, mipmapped: false)
    desc.storageMode = .shared
    desc.usage = [.shaderRead, .shaderWrite]
    let texture = device.makeTexture(descriptor: desc, iosurface: surface, plane: 0)
    return ["surface": true, "metal_texture_created": texture != nil, "gpu_texture_readback": "not_tested"]
}

let report: [String: Any] = ["audio": audioInventory(), "colors": colorProbe(), "gpu_cpu": MTLCopyAllDevices().map { d -> [String: Any] in
    ["device": d.name, "unified_memory": d.hasUnifiedMemory, "low_power": d.isLowPower, "shared_transfer": [4096, 65536, 1048576].map { transferProbe(d, $0) }, "surface_interop": sharingProbe(d)]
}]
let json = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
FileHandle.standardOutput.write(json)
print()
