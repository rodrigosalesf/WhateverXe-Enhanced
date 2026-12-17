import CoreMedia
import CoreVideo
import CryptoKit
import Foundation
import IOKit

let labCodecs: [String: CMVideoCodecType] = [
    "h264": kCMVideoCodecType_H264, "hevc": kCMVideoCodecType_HEVC,
    "vp9": 0x76703039, "av1": 0x61763031, "vp8": 0x76703038
]

// Hash visible Y, U and V separately. 10-bit codes are normalized to low
// bits in little-endian words, as in the independent FFmpeg reference.
func frameHashes(_ buffer: CVPixelBuffer, format: OutputFormat, pts: CMTime, packet: Int) -> Bool {
    guard format != .native, pts.isNumeric,
          CVPixelBufferLockBaseAddress(buffer, .readOnly) == kCVReturnSuccess else { return false }
    defer { CVPixelBufferUnlockBaseAddress(buffer, .readOnly) }
    var hashes = [SHA256(), SHA256(), SHA256()]
    let bytes = format.bytesPerComponent
    for plane in 0..<2 {
        guard let base = CVPixelBufferGetBaseAddressOfPlane(buffer, plane) else { return false }
        let width = CVPixelBufferGetWidthOfPlane(buffer, plane)
        let height = CVPixelBufferGetHeightOfPlane(buffer, plane)
        let stride = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane)
        let channels = plane + 1
        for y in 0..<height {
            let row = UnsafeRawBufferPointer(start: base.advanced(by: y * stride),
                                             count: width * channels * bytes)
            if plane == 0 && bytes == 1 {
                hashes[0].update(bufferPointer: row)
                continue
            }
            for channel in 0..<channels {
                var active = Data(capacity: width * bytes)
                for x in 0..<width {
                    let index = (x * channels + channel) * bytes
                    if bytes == 1 {
                        active.append(row[index])
                    } else {
                        let word = (UInt16(row[index + 1]) << 8 | UInt16(row[index])) >> 6
                        active.append(UInt8(truncatingIfNeeded: word))
                        active.append(UInt8(word >> 8))
                    }
                }
                hashes[plane + channel].update(data: active)
            }
        }
    }
    let values = hashes.map { hash in hash.finalize().map { String(format: "%02x", $0) }.joined() }
    print("PLANES \(packet) \(pts.epoch):\(pts.value)/\(pts.timescale) \(values.joined(separator: " "))")
    return true
}

private func registryProperty(_ entry: io_registry_entry_t, _ key: String) -> CFTypeRef? {
    IORegistryEntryCreateCFProperty(entry, key as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue()
}

private func registryPath(_ entry: io_registry_entry_t) -> String {
    var path = [CChar](repeating: 0, count: 512)
    return IORegistryEntryGetPath(entry, kIOServicePlane, &path) == KERN_SUCCESS
        ? String(cString: path) : "unknown"
}

private func pciWord(_ entry: io_registry_entry_t, _ key: String) -> UInt32? {
    guard let data = registryProperty(entry, key) as? Data, data.count == 4 else { return nil }
    return data.enumerated().reduce(0) { $0 | UInt32($1.element) << (8 * $1.offset) }
}

private func displayIdentity(_ entry: io_registry_entry_t) -> [String: Any] {
    guard let vendor = pciWord(entry, "vendor-id"), let device = pciWord(entry, "device-id") else { return [:] }
    var output: [String: Any] = ["pci": String(format: "%04x:%04x", vendor, device)]
    let reported = registryProperty(entry, "N97PhysicalIdentity")
    if let reported {
        if CFGetTypeID(reported) == CFNumberGetTypeID(), let number = reported as? NSNumber {
            output["reportedPhysicalIdentity"] = number.stringValue
            if vendor == 0x8086, device == 0x46a3 || device == 0x9a49, number.uint64Value == 0x46a38086 {
                output["targetIdentitySource"] = "WhateverXe PCI configuration snapshot"
            }
        }
    } else if vendor == 0x8086 && device == 0x46a3 {
        output["targetIdentitySource"] = "display PCI registry identity"
    }
    var id: UInt64 = 0
    if IORegistryEntryGetRegistryEntryID(entry, &id) == KERN_SUCCESS, id != 0 {
        output["pciRegistryID"] = String(id, radix: 16)
    }
    return output
}

private func displayAncestor(_ entry: io_registry_entry_t) -> [String: Any] {
    var current: io_registry_entry_t = 0
    guard IORegistryEntryGetParentEntry(entry, kIOServicePlane, &current) == KERN_SUCCESS else { return [:] }
    for _ in 0..<16 {
        let node = current
        defer { IOObjectRelease(node) }
        if IOObjectConformsTo(node, "IOPCIDevice") != 0 {
            return pciWord(node, "class-code").map { $0 >> 16 == 3 } == true
                ? displayIdentity(node) : [:]
        }
        guard IORegistryEntryGetParentEntry(node, kIOServicePlane, &current) == KERN_SUCCESS else { return [:] }
    }
    IOObjectRelease(current)
    return [:]
}

private func typedProperty(_ value: CFTypeRef) -> [String: Any] {
    if CFGetTypeID(value) == CFBooleanGetTypeID(), let number = value as? NSNumber {
        return ["type": "CFBoolean", "value": number.boolValue]
    }
    if let data = value as? Data {
        return ["type": "CFData", "length": data.count,
                "base64Prefix": data.prefix(4096).base64EncodedString()]
    }
    if let number = value as? NSNumber { return ["type": "CFNumber", "value": number.stringValue] }
    if let string = value as? String { return ["type": "CFString", "value": String(string.prefix(4096))] }
    if let array = value as? [CFTypeRef] {
        return ["type": "CFArray", "count": array.count,
                "elementTypeIDs": array.prefix(32).map { CFGetTypeID($0) }]
    }
    if let dictionary = value as? [String: Any] {
        return ["type": "CFDictionary", "keys": dictionary.keys.sorted().prefix(64).map { $0 }]
    }
    return ["typeID": CFGetTypeID(value)]
}

func labInventory() -> Int32 {
    var iterator: io_iterator_t = 0
    let status = IORegistryCreateIterator(kIOMainPortDefault, kIOServicePlane,
                                         IOOptionBits(kIORegistryIterateRecursively), &iterator)
    var entries: [[String: Any]] = []
    if status == KERN_SUCCESS {
        defer { IOObjectRelease(iterator) }
        while case let entry = IOIteratorNext(iterator), entry != 0 {
            defer { IOObjectRelease(entry) }
            let isDisplay = pciWord(entry, "class-code").map { $0 >> 16 == 3 } ?? false
            let isAccelerator = IOObjectConformsTo(entry, "IOAccelerator") != 0
            let property = registryProperty(entry, "IOGVAXDecode")
            guard isDisplay || isAccelerator || property != nil else { continue }
            var id: UInt64 = 0
            let idStatus = IORegistryEntryGetRegistryEntryID(entry, &id)
            var row: [String: Any] = ["path": registryPath(entry), "displayPCI": isDisplay,
                                      "accelerator": isAccelerator,
                                      "registryIDStatus": idStatus, "registryID": String(id, radix: 16)]
            if let name = IOObjectCopyClass(entry)?.takeRetainedValue() { row["class"] = name as String }
            if isDisplay || isAccelerator {
                row.merge(isDisplay ? displayIdentity(entry) : displayAncestor(entry)) { first, _ in first }
            }
            if let property { row["IOGVAXDecode"] = typedProperty(property) }
            entries.append(row)
        }
    }
    let candidates = ["/System/Library/Video/Plug-Ins", "/System/Library/Video/Decoders",
                      "/System/Library/PrivateFrameworks/AppleGVA.framework",
                      "/Library/Video/Plug-Ins"]
    let files = FileManager.default
    var bundles: [[String: Any]] = []
    for path in candidates {
        guard let items = files.enumerator(atPath: path) else { continue }
        for case let item as String in items {
            guard item.localizedCaseInsensitiveContains("VPX") ||
                (item.hasSuffix(".bundle/Contents/Info.plist") && item.localizedCaseInsensitiveContains("vp9"))
            else { continue }
            let location = path + "/" + item
            var itemInfo: [String: Any] = ["path": location]
            if item.hasSuffix("Info.plist"), let data = files.contents(atPath: location),
               let plist = try? PropertyListSerialization.propertyList(from: data, format: nil),
               let info = plist as? [String: Any] {
                for key in ["CFBundleIdentifier", "CFBundleVersion", "CMClassImplementations"] {
                    if let value = info[key], JSONSerialization.isValidJSONObject([value]) { itemInfo[key] = value }
                }
            }
            bundles.append(itemInfo)
        }
    }
    let result: [String: Any] = ["registryStatus": status, "entries": entries, "searchPaths": candidates,
                                 "bundleMatches": bundles]
    guard let data = try? JSONSerialization.data(withJSONObject: result, options: [.prettyPrinted, .sortedKeys])
    else { return 1 }
    FileHandle.standardOutput.write(data)
    print()
    return status == KERN_SUCCESS ? 0 : 1
}

// This receipt captures the existing driver's ambient IRQ observation. Its
// counters can include other clients and never attribute one command alone.
func labEngineReceipt() -> Int32 {
    let entry = IORegistryGetRootEntry(kIOMainPortDefault)
    guard entry != 0 else { return 1 }
    defer { IOObjectRelease(entry) }
    var entries: [String: Any] = [:]
    for key in ["XELPVideoIRQReady", "XELPVideoIRQState", "TGLHostObservationRouted"] {
        if let value = registryProperty(entry, key) { entries[key] = typedProperty(value) }
    }
    guard let data = try? JSONSerialization.data(withJSONObject: entries, options: [.sortedKeys]) else { return 1 }
    FileHandle.standardOutput.write(data)
    print()
    return 0
}
