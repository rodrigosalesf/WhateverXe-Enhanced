import Foundation
import XCTest
@testable import GenesisCapture

/// Fixtures establish parser and comparison behavior. They carry no adapter semantics.
final class State216Tests: XCTestCase {
    func testEveryInputEntryEnforcesLength() throws {
        let live = try State216(bytes: Array(repeating: 0x12, count: 216))
        XCTAssertEqual(try JSONDecoder().decode(State216.self, from: JSONEncoder().encode(live)), live)
        for size in [0, 215, 217, 1024] {
            let bytes = Array(repeating: UInt8(7), count: size)
            XCTAssertThrowsError(try State216(bytes: bytes))
            XCTAssertThrowsError(try JSONDecoder().decode(State216.self, from: JSONEncoder().encode(bytes)))
        }
    }

    func testPositionalByteComparisonAndBitCount() throws {
        let before = try State216(bytes: Array(repeating: 0, count: 216))
        var changed = before.bytes
        changed[0] = 0x81
        changed[13] = 0x01
        changed[215] = 0xF0
        let after = try State216(bytes: changed)
        let report = before.difference(to: after)
        XCTAssertEqual(report.changed.map(\.offset), [0, 13, 215])
        XCTAssertEqual(report.changed.map(\.before), [0, 0, 0])
        XCTAssertEqual(report.changed.map(\.after), [0x81, 0x01, 0xF0])
        XCTAssertEqual(report.changedBits, 7)
        XCTAssertEqual(after.difference(to: before).changed.map(\.before), [0x81, 0x01, 0xF0])
        XCTAssertEqual(after.difference(to: after).changedBits, 0)
    }

    func testSafeLittleEndianReads() throws {
        let state = try State216(bytes: Array(0...215))
        XCTAssertEqual(try state.littleEndianUInt32(at: 1), 0x04030201)
        XCTAssertEqual(try state.littleEndianUInt32(at: 212), 0xD7D6D5D4)
        for offset in [Int.min, -1, 213, Int.max] {
            XCTAssertThrowsError(try state.littleEndianUInt32(at: offset)) {
                XCTAssertEqual($0 as? State216.Failure, .offset(offset))
            }
        }
    }

    func testHexInputMatchesFramedBytesAndRejectsBadCharacters() throws {
        let expected = try State216(bytes: Array(repeating: 0xef, count: 216))
        for input in [String(repeating: "eF", count: 216), String(repeating: "\teF \r\n", count: 216)] {
            XCTAssertEqual(try State216(hex: Data(input.utf8)), expected)
        }
        for input in ["e f", "éf", "0xef", "ef!", "e", String(repeating: "00", count: 217)] {
            XCTAssertThrowsError(try State216(hex: Data(input.utf8)), input)
        }
    }

    func testCaptureFileBoundsThroughProductionReader() throws {
        let directory = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: false)
        defer { try? FileManager.default.removeItem(at: directory) }
        let capture = directory.appendingPathComponent("capture")
        let exact = Data(repeating: 0xB6, count: 216)
        try exact.write(to: capture)
        XCTAssertEqual(try State216.read(capture, as: .raw).bytes, Array(exact))
        try Data(repeating: 0xB6, count: 217).write(to: capture)
        XCTAssertThrowsError(try State216.read(capture, as: .raw)) {
            XCTAssertEqual($0 as? State216.Failure, .oversizedInput)
        }
        try Data(repeating: 0x20, count: 4097).write(to: capture)
        XCTAssertThrowsError(try State216.read(capture, as: .hex)) {
            XCTAssertEqual($0 as? State216.Failure, .oversizedInput)
        }
    }
}
