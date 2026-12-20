import CoreVideo
import Darwin
import Dispatch
import Foundation
import IOSurface
import Metal
import WexPlanarSurfaces

enum QualificationError: Error {
    case pixelBuffer(CVReturn), lock(CVReturn), baseAddress, noDevice, noQueue, noCommand
    case incorrectSample(plane: Int, row: Int, column: Int, expected: UInt16, actual: UInt16)
    case wrongIdentity, badControl, timeout, failedCommand(String)
}

func image(_ width: Int, _ height: Int, _ format: OSType) throws -> CVPixelBuffer {
    let attributes = [kCVPixelBufferIOSurfacePropertiesKey as String: [:],
                      kCVPixelBufferMetalCompatibilityKey as String: true] as CFDictionary
    var buffer: CVPixelBuffer?
    let result = CVPixelBufferCreate(kCFAllocatorDefault, width, height, format, attributes, &buffer)
    guard result == kCVReturnSuccess, let buffer else { throw QualificationError.pixelBuffer(result) }
    return buffer
}

func code(phase: Int, plane: Int, row: Int, column: Int, tenBit: Bool) -> UInt16 {
    let value = UInt16((phase * 71 + plane * 53 + row * 37 + column * 17) & (tenBit ? 1023 : 255))
    return tenBit ? value << 6 : value
}

func transferWords(_ buffer: CVPixelBuffer, tenBit: Bool, phase: Int, write: Bool) throws -> Int {
    let flags: CVPixelBufferLockFlags = write ? [] : .readOnly
    let result = CVPixelBufferLockBaseAddress(buffer, flags)
    guard result == kCVReturnSuccess else { throw QualificationError.lock(result) }
    defer { CVPixelBufferUnlockBaseAddress(buffer, flags) }
    var count = 0
    for plane in 0..<2 {
        guard let start = CVPixelBufferGetBaseAddressOfPlane(buffer, plane) else { throw QualificationError.baseAddress }
        let height = CVPixelBufferGetHeightOfPlane(buffer, plane)
        let columns = CVPixelBufferGetWidthOfPlane(buffer, plane) * (plane == 0 ? 1 : 2)
        let pitch = CVPixelBufferGetBytesPerRowOfPlane(buffer, plane)
        for row in 0..<height {
            let base = start.advanced(by: row * pitch)
            for column in 0..<columns {
                let expected: UInt16 = phase < 0 ? 0 : code(phase: phase, plane: plane, row: row, column: column,
                                                            tenBit: tenBit)
                if write {
                    if tenBit { base.storeBytes(of: expected, toByteOffset: 2 * column, as: UInt16.self) }
                    else { base.storeBytes(of: UInt8(expected), toByteOffset: column, as: UInt8.self) }
                } else {
                    let actual = tenBit ? base.load(fromByteOffset: 2 * column, as: UInt16.self) :
                                          UInt16(base.load(fromByteOffset: column, as: UInt8.self))
                    guard actual == expected else {
                        throw QualificationError.incorrectSample(plane: plane, row: row, column: column,
                                                                expected: expected, actual: actual)
                    }
                }
                count += 1
            }
        }
    }
    return count
}

// Independent Core Video import reads the same GPU-written allocation.
func referenceViews(_ buffer: CVPixelBuffer, tenBit: Bool, device: MTLDevice) throws {
    var cache: CVMetalTextureCache?
    guard CVMetalTextureCacheCreate(nil, nil, device, nil, &cache) == kCVReturnSuccess, let cache,
          let surface = CVPixelBufferGetIOSurface(buffer)?.takeUnretainedValue() else {
        throw QualificationError.wrongIdentity
    }
    for plane in 0..<2 {
        let format: MTLPixelFormat = tenBit ? (plane == 0 ? .r16Unorm : .rg16Unorm) :
                                             (plane == 0 ? .r8Unorm : .rg8Unorm)
        var ref: CVMetalTexture?
        guard CVMetalTextureCacheCreateTextureFromImage(nil, cache, buffer, nil, format,
                    CVPixelBufferGetWidthOfPlane(buffer, plane), CVPixelBufferGetHeightOfPlane(buffer, plane),
                    plane, &ref) == kCVReturnSuccess, let ref, let view = CVMetalTextureGetTexture(ref),
              let imported = view.iosurface, IOSurfaceGetID(imported) == IOSurfaceGetID(surface),
              view.iosurfacePlane == plane else { throw QualificationError.wrongIdentity }
    }
}

func finish(_ command: MTLCommandBuffer) throws {
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    command.commit()
    guard done.wait(timeout: .now() + 15) == .success else { throw QualificationError.timeout }
    guard command.status == .completed else {
        throw QualificationError.failedCommand(String(describing: command.error))
    }
}

func qualify(device: MTLDevice, width: Int, height: Int, tenBit: Bool) throws {
    let format = tenBit ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange :
                          kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
    let source = try image(width, height, format)
    let destination = try image(width, height, format)
    let importer = PlanarSurfaces(device: device)
    let input = try importer.importFrame(source)
    let output = try importer.importFrame(destination)
    guard let firstQueue = device.makeCommandQueue(), let secondQueue = device.makeCommandQueue(),
          let invalid = firstQueue.makeCommandBuffer() else { throw QualificationError.noQueue }
    do {
        try importer.encodeCopy(from: input, to: importer.importFrame(source), on: invalid)
        throw QualificationError.badControl
    } catch PlanarSurfaces.Failure.sameAllocation {}
    let mismatch = try importer.importFrame(image(width + 2, height, format))
    do {
        try importer.encodeCopy(from: input, to: mismatch, on: invalid)
        throw QualificationError.badControl
    } catch PlanarSurfaces.Failure.differentLayout {}
    let otherRange = tenBit ? kCVPixelFormatType_420YpCbCr10BiPlanarFullRange :
                              kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
    let wrongFormat = try importer.importFrame(image(width, height, otherRange))
    do {
        try importer.encodeCopy(from: input, to: wrongFormat, on: invalid)
        throw QualificationError.badControl
    } catch PlanarSurfaces.Failure.differentLayout {}
    invalid.commit()
    do {
        try importer.encodeCopy(from: input, to: output, on: invalid)
        throw QualificationError.badControl
    } catch PlanarSurfaces.Failure.wrongCommandState {}
    do {
        _ = try importer.importFrame(image(width, height, kCVPixelFormatType_32BGRA))
        throw QualificationError.badControl
    } catch PlanarSurfaces.Failure.pixelFormat {}
    _ = try transferWords(destination, tenBit: tenBit, phase: -1, write: true)
    try referenceViews(destination, tenBit: tenBit, device: device)
    var checked = 0
    for (oneBased, queue) in [firstQueue, secondQueue].enumerated() {
        let phase = oneBased + 1
        _ = try transferWords(source, tenBit: tenBit, phase: phase, write: true)
        // Reuse the original imported views after a new CPU producer write.
        guard let command = queue.makeCommandBuffer() else { throw QualificationError.noCommand }
        try importer.encodeCopy(from: input, to: output, on: command)
        try finish(command)
        checked += try transferWords(destination, tenBit: tenBit, phase: phase, write: false)
    }
    // Use temporary imports and an unretained command buffer to exercise
    // the extra lifetime guarantee of encodeCopy, independent of default Metal retention.
    _ = try transferWords(source, tenBit: tenBit, phase: 3, write: true)
    _ = try transferWords(destination, tenBit: tenBit, phase: -1, write: true)
    guard let unretained = secondQueue.makeCommandBufferWithUnretainedReferences() else {
        throw QualificationError.noCommand
    }
    weak var view: MTLTexture?
    do {
        let temporarySource = try importer.importFrame(source)
        let temporaryDestination = try importer.importFrame(destination)
        view = temporarySource.luma
        try importer.encodeCopy(from: temporarySource, to: temporaryDestination, on: unretained)
    }
    guard view != nil else { throw QualificationError.wrongIdentity }
    try finish(unretained)
    let retainedSamples = try transferWords(destination, tenBit: tenBit, phase: 3, write: false)
    print("PASS planar-copy format=\(tenBit ? "P010" : "NV12") geometry=\(width)x\(height) samples=\(checked) queues=2 controls=5 retained_samples=\(retainedSamples)")
}

func copyWithCoreVideo(from source: CVPixelBuffer, to destination: CVPixelBuffer,
                       tenBit: Bool) throws {
    let sourceStatus = CVPixelBufferLockBaseAddress(source, .readOnly)
    guard sourceStatus == kCVReturnSuccess else { throw QualificationError.lock(sourceStatus) }
    defer { CVPixelBufferUnlockBaseAddress(source, .readOnly) }
    let destinationStatus = CVPixelBufferLockBaseAddress(destination, [])
    guard destinationStatus == kCVReturnSuccess else { throw QualificationError.lock(destinationStatus) }
    defer { CVPixelBufferUnlockBaseAddress(destination, []) }
    for plane in 0..<2 {
        guard let input = CVPixelBufferGetBaseAddressOfPlane(source, plane),
              let output = CVPixelBufferGetBaseAddressOfPlane(destination, plane) else {
            throw QualificationError.baseAddress
        }
        let height = CVPixelBufferGetHeightOfPlane(source, plane)
        let width = CVPixelBufferGetWidthOfPlane(source, plane)
        let length = width * (plane == 0 ? 1 : 2) * (tenBit ? 2 : 1)
        let inputPitch = CVPixelBufferGetBytesPerRowOfPlane(source, plane)
        let outputPitch = CVPixelBufferGetBytesPerRowOfPlane(destination, plane)
        for row in 0..<height {
            memcpy(output.advanced(by: row * outputPitch), input.advanced(by: row * inputPitch), length)
        }
    }
}

func benchmark(device: MTLDevice, tenBit: Bool, repetitions: Int) throws {
    let format = tenBit ? kCVPixelFormatType_420YpCbCr10BiPlanarVideoRange :
                          kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
    let width = 1920, height = 1080
    let source = try image(width, height, format)
    let directResult = try image(width, height, format)
    let cpuResult = try image(width, height, format)
    let importer = PlanarSurfaces(device: device)
    let input = try importer.importFrame(source)
    let output = try importer.importFrame(directResult)
    _ = try transferWords(source, tenBit: tenBit, phase: 3, write: true)
    guard let queue = device.makeCommandQueue() else { throw QualificationError.noQueue }

    func directCopy() throws {
        guard let command = queue.makeCommandBuffer() else { throw QualificationError.noCommand }
        try importer.encodeCopy(from: input, to: output, on: command)
        try finish(command)
    }

    func cpuCopy() throws {
        try copyWithCoreVideo(from: source, to: cpuResult, tenBit: tenBit)
    }

    try directCopy()
    try cpuCopy()
    func timed(_ operation: () throws -> Void) rethrows -> Double {
        let before = DispatchTime.now().uptimeNanoseconds
        try operation()
        return Double(DispatchTime.now().uptimeNanoseconds - before) / 1_000_000
    }
    var gpuTimes = [Double](), cpuTimes = [Double]()
    for iteration in 0..<repetitions {
        if iteration.isMultiple(of: 2) {
            gpuTimes.append(try timed(directCopy))
            cpuTimes.append(try timed(cpuCopy))
        } else {
            cpuTimes.append(try timed(cpuCopy))
            gpuTimes.append(try timed(directCopy))
        }
    }
    let verified = try transferWords(directResult, tenBit: tenBit, phase: 3, write: false) +
                   transferWords(cpuResult, tenBit: tenBit, phase: 3, write: false)
    func percentile(_ samples: [Double], _ proportion: Double) -> String {
        let sorted = samples.sorted()
        let index = max(0, Int(ceil(proportion * Double(samples.count))) - 1)
        return String(format: "%.4f", sorted[index])
    }
    print("PASS bench-\(tenBit ? "P010" : "NV12") 1920x1080 reps=\(repetitions) checked=\(verified) gpu_ms_p50=\(percentile(gpuTimes, 0.5)) gpu_ms_p95=\(percentile(gpuTimes, 0.95)) corevideo_cpu_ms_p50=\(percentile(cpuTimes, 0.5)) corevideo_cpu_ms_p95=\(percentile(cpuTimes, 0.95))")
}

let args = CommandLine.arguments
if args.count == 2, args[1] == "--list" {
    for device in MTLCopyAllDevices() { print("0x\(String(device.registryID, radix: 16)) \(device.name)") }
    exit(0)
}

let benchmarkMode = args.count == 4 && args[2] == "--benchmark"
guard args.count == 2 || benchmarkMode, args[1].hasPrefix("0x"),
      let registry = UInt64(args[1].dropFirst(2), radix: 16),
      let repetitions = benchmarkMode ? Int(args[3]) : 1, (1...200).contains(repetitions) else {
    fputs("usage: wex_planar_surfaces --list|0xregistryID [--benchmark repetitions]\n", stderr)
    exit(2)
}
do {
    guard let device = MTLCopyAllDevices().first(where: { $0.registryID == registry }) else {
        throw QualificationError.noDevice
    }
    print("device=\(device.name) registry=\(args[1])")
    for tenBit in [false, true] {
        if benchmarkMode {
            try benchmark(device: device, tenBit: tenBit, repetitions: repetitions)
        } else {
            try qualify(device: device, width: 66, height: 38, tenBit: tenBit)
            try qualify(device: device, width: 65, height: 37, tenBit: tenBit)
        }
    }
} catch {
    fputs("FAIL \(error)\n", stderr)
    exit(1)
}
