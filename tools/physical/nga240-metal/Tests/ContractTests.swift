import Metal
import XCTest
import WexAscensionMetal

final class ContractTests: XCTestCase {
    func testRequirementRejectsInvalidStageNamesAndBindingIndex() throws {
        XCTAssertThrowsError(try AscensionRenderPSO(vertex: "", target: .depth))
        XCTAssertThrowsError(try AscensionRenderPSO(vertex: "v",
                                 target: .rgba(fragment: "", palette: 0, tintIndex: 0)))
        for index in [-1, 31, Int.max] {
            XCTAssertThrowsError(try AscensionRenderPSO(vertex: "v",
                                     target: .rgba(fragment: "f", palette: 0, tintIndex: index)))
        }
        XCTAssertNoThrow(try AscensionRenderPSO(vertex: "v",
                           target: .rgba(fragment: "f", palette: 1, tintIndex: 0)))
    }

    func testMetalDimensionsAndCapacityRefuseInvalidResources() throws {
        guard let device = MTLCreateSystemDefaultDevice() else { throw XCTSkip("Metal device unavailable") }
        XCTAssertThrowsError(try TexturePyramid(device: device, width: 1, height: 1))
        XCTAssertThrowsError(try FencedHeapBuffers(device: device, length: 0))
        XCTAssertThrowsError(try FencedHeapBuffers(device: device, length: 3))
        XCTAssertThrowsError(try FencedHeapBuffers(device: device, length: Int.max))
        let texture = try TexturePyramid(device: device, width: 8, height: 8)
        XCTAssertThrowsError(try texture.view(of: 1..<1))
        XCTAssertThrowsError(try texture.view(of: 4..<5))
        let middle = try texture.view(of: 1..<2)
        XCTAssertEqual(middle.width, 4)
        XCTAssertTrue(middle.parent === texture.texture)
    }
}
