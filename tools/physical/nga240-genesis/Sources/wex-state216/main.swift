import Darwin
import Foundation
import GenesisCapture

let arguments = CommandLine.arguments
guard arguments.count == 4, let encoding = State216.Encoding(rawValue: arguments[1]) else {
    FileHandle.standardError.write(Data("usage: wex-state216 raw|hex before after\n".utf8))
    exit(2)
}
do {
    let before = try State216.read(URL(fileURLWithPath: arguments[2]), as: encoding)
    let after = try State216.read(URL(fileURLWithPath: arguments[3]), as: encoding)
    let encoder = JSONEncoder()
    encoder.outputFormatting = [.sortedKeys]
    FileHandle.standardOutput.write(try encoder.encode(before.difference(to: after)))
    FileHandle.standardOutput.write(Data([10]))
} catch {
    FileHandle.standardError.write(Data("invalid capture: \(error)\n".utf8))
    exit(1)
}
