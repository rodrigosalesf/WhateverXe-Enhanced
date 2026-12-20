import Darwin
import Dispatch
import Foundation
import Metal

private enum Mode: String {
    case write, read, miss
}

private enum QualificationError: Error {
    case illegalPath
    case unexpectedStrictHit
    case missingResource
    case timeout
    case commandNotCompleted
    case incorrectWord(index: Int, expected: UInt32, actual: UInt32)
    case virtualTargetUnsupported
}

private func event(_ kind: String, _ fields: [String: Any] = [:]) {
    var object = fields
    object["event"] = kind
    object["pid"] = getpid()
    let data = try! JSONSerialization.data(withJSONObject: object, options: [.sortedKeys])
    print(String(decoding: data, as: UTF8.self))
    fflush(stdout)
}

private func use<T>(_ value: T?) throws -> T {
    guard let value else { throw QualificationError.missingResource }
    return value
}

private func readback(_ pipeline: MTLComputePipelineState, seed: UInt32) throws {
    let count = 128
    let queue = try use(pipeline.device.makeCommandQueue())
    let buffer = try use(pipeline.device.makeBuffer(length: count * MemoryLayout<UInt32>.stride,
                                                    options: .storageModeShared))
    let words = buffer.contents().bindMemory(to: UInt32.self, capacity: count)
    words.initialize(repeating: .max, count: count)
    let command = try use(queue.makeCommandBuffer())
    let encoder = try use(command.makeComputeCommandEncoder())
    encoder.setComputePipelineState(pipeline)
    encoder.setBuffer(buffer, offset: 0, index: 0)
    let width = min(32, min(pipeline.maxTotalThreadsPerThreadgroup, pipeline.device.maxThreadsPerThreadgroup.width))
    guard width > 0, count.isMultiple(of: width) else {
        encoder.endEncoding()
        throw QualificationError.missingResource
    }
    encoder.dispatchThreadgroups(MTLSize(width: count / width, height: 1, depth: 1),
                                 threadsPerThreadgroup: MTLSize(width: width, height: 1, depth: 1))
    encoder.endEncoding()
    let done = DispatchSemaphore(value: 0)
    command.addCompletedHandler { _ in done.signal() }
    command.commit()
    guard done.wait(timeout: .now() + 15) == .success else { throw QualificationError.timeout }
    if let failure = command.error { throw failure }
    guard command.status == .completed else { throw QualificationError.commandNotCompleted }
    for index in 0..<count {
        let expected = UInt32(index) * 37 + seed
        guard words[index] == expected else {
            throw QualificationError.incorrectWord(index: index, expected: expected, actual: words[index])
        }
    }
    event("readback", ["checkedWords": count, "seed": seed])
}

private func run(_ mode: Mode, device: MTLDevice, libraryPath: String, archivePath: String) throws {
    let fileManager = FileManager.default
    let archiveURL = URL(fileURLWithPath: archivePath)
    let archiveExists = fileManager.fileExists(atPath: archiveURL.path)
    guard mode == .write ? !archiveExists : archiveExists else { throw QualificationError.illegalPath }
    let library = try device.makeLibrary(URL: URL(fileURLWithPath: libraryPath))
    let original = try use(library.makeFunction(name: "archive_fill"))
    let pipelineDescriptor = MTLComputePipelineDescriptor()
    pipelineDescriptor.computeFunction = original

    // Apple paravirtual targets with this capability profile have trapped while
    // selecting a serialized archive slice. They cannot serve as disk controls.
    if device.name.lowercased().contains("paravirt") && !device.supportsFamily(.mac2) &&
        device.argumentBuffersSupport == .tier1 {
        throw QualificationError.virtualTargetUnsupported
    }

    let descriptor = MTLBinaryArchiveDescriptor()
    if mode != .write { descriptor.url = archiveURL }
    event(mode == .write ? "create" : "reopen")
    let archive = try device.makeBinaryArchive(descriptor: descriptor)
    if mode == .write {
        event("add")
        try archive.addComputePipelineFunctions(descriptor: pipelineDescriptor)
        event("serialize")
        try archive.serialize(to: archiveURL)
        event("serialized")
    }
    pipelineDescriptor.binaryArchives = [archive]
    event("strict-positive")
    let cached = try device.makeComputePipelineState(descriptor: pipelineDescriptor,
                                                      options: .failOnBinaryArchiveMiss, reflection: nil)
    try readback(cached, seed: 19)

    if mode == .miss {
        pipelineDescriptor.computeFunction = try use(library.makeFunction(name: "archive_uncached"))
        event("strict-negative")
        var rejected = false
        do {
            _ = try device.makeComputePipelineState(descriptor: pipelineDescriptor,
                                                   options: .failOnBinaryArchiveMiss, reflection: nil)
        } catch {
            let detail = error as NSError
            event("strict-negative-rejected", ["domain": detail.domain, "code": detail.code,
                                           "message": detail.localizedDescription])
            rejected = true
        }
        guard rejected else { throw QualificationError.unexpectedStrictHit }
        let uncached = try device.makeComputePipelineState(descriptor: pipelineDescriptor,
                                                              options: [], reflection: nil)
        try readback(uncached, seed: 91)
    }
    event("pass", ["mode": mode.rawValue])
}

private let arguments = CommandLine.arguments
guard arguments.count == 5, let mode = Mode(rawValue: arguments[1]), arguments[2].hasPrefix("0x"),
      let registry = UInt64(arguments[2].dropFirst(2), radix: 16) else {
    fputs("usage: wex_archive_qualify write|read|miss 0xregistryID input.metallib output.metalar\n", stderr)
    exit(2)
}
do {
    let device = try use(MTLCopyAllDevices().first { $0.registryID == registry })
    event("device", ["name": device.name, "registryID": String(registry, radix: 16), "mode": mode.rawValue])
    try run(mode, device: device, libraryPath: arguments[3], archivePath: arguments[4])
} catch {
    let detail = error as NSError
    event("error", ["domain": detail.domain, "code": detail.code, "message": detail.localizedDescription,
                    "detail": String(describing: error)])
    exit(1)
}
