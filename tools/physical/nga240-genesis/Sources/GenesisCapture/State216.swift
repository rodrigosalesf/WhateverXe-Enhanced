import Foundation

/// An opaque, fixed-length capture. Byte positions carry no implicit private ABI semantics.
public struct State216: Equatable, Sendable, Codable {
    public static let byteCount = 216

    public enum Failure: Error, Equatable, Sendable {
        case length(Int)
        case oversizedInput
        case malformedHex(position: Int)
        case offset(Int)
    }

    public enum Encoding: String, Sendable {
        case raw, hex

        fileprivate var inputLimit: Int {
            switch self {
            case .raw: State216.byteCount
            case .hex: 4096
            }
        }
    }

    public let bytes: [UInt8]

    public init(bytes: [UInt8]) throws {
        guard bytes.count == Self.byteCount else { throw Failure.length(bytes.count) }
        self.bytes = bytes
    }

    public init(from decoder: any Decoder) throws {
        var container = try decoder.unkeyedContainer()
        if let count = container.count, count != Self.byteCount { throw Failure.length(count) }
        var bytes: [UInt8] = []
        bytes.reserveCapacity(Self.byteCount)
        while !container.isAtEnd {
            guard bytes.count < Self.byteCount else { throw Failure.oversizedInput }
            try bytes.append(container.decode(UInt8.self))
        }
        try self.init(bytes: bytes)
    }

    public func encode(to encoder: any Encoder) throws {
        var container = encoder.unkeyedContainer()
        try container.encode(contentsOf: bytes)
    }

    /// Reads only one capture, with a fixed bound even for malformed inputs.
    public static func read(_ url: URL, as encoding: Encoding) throws -> Self {
        let file = try FileHandle(forReadingFrom: url)
        defer { try? file.close() }
        var data = Data()
        let limit = encoding.inputLimit
        while data.count <= limit {
            guard let chunk = try file.read(upToCount: limit + 1 - data.count), !chunk.isEmpty else { break }
            data.append(chunk)
        }
        guard data.count <= limit else { throw Failure.oversizedInput }
        switch encoding {
        case .raw: return try Self(bytes: Array(data))
        case .hex: return try Self(hex: data)
        }
    }

    /// Accepts ASCII hex with optional whitespace between whole bytes.
    public init(hex: Data) throws {
        guard hex.count <= Encoding.hex.inputLimit else { throw Failure.oversizedInput }
        var bytes: [UInt8] = []
        var high: UInt8?
        for (position, character) in hex.enumerated() {
            let nibble: UInt8
            switch character {
            case 48...57: nibble = character - 48
            case 65...70: nibble = character - 55
            case 97...102: nibble = character - 87
            case 9...13, 32:
                guard high == nil else { throw Failure.malformedHex(position: position) }
                continue
            default: throw Failure.malformedHex(position: position)
            }
            if let first = high {
                guard bytes.count < Self.byteCount else { throw Failure.oversizedInput }
                bytes.append(first << 4 | nibble)
                high = nil
            } else {
                high = nibble
            }
        }
        guard high == nil else { throw Failure.malformedHex(position: hex.count) }
        try self.init(bytes: bytes)
    }

    public func littleEndianUInt32(at offset: Int) throws -> UInt32 {
        guard offset >= 0, offset <= Self.byteCount - 4 else { throw Failure.offset(offset) }
        return UInt32(bytes[offset]) | UInt32(bytes[offset + 1]) << 8
            | UInt32(bytes[offset + 2]) << 16 | UInt32(bytes[offset + 3]) << 24
    }

    public struct Difference: Equatable, Encodable, Sendable {
        public struct Byte: Equatable, Encodable, Sendable {
            public let offset: Int
            public let before: UInt8
            public let after: UInt8
            public let xor: UInt8
        }

        public let changed: [Byte]
        public let changedBits: Int
    }

    public func difference(to other: Self) -> Difference {
        let changes = bytes.indices.compactMap { index -> Difference.Byte? in
            let before = bytes[index]
            let after = other.bytes[index]
            guard before != after else { return nil }
            return Difference.Byte(offset: index, before: before, after: after, xor: before ^ after)
        }
        return Difference(changed: changes, changedBits: changes.reduce(0) { $0 + $1.xor.nonzeroBitCount })
    }
}
