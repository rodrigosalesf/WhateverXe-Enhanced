// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "WexAscensionMetal",
    platforms: [.macOS(.v13)],
    products: [.library(name: "WexAscensionMetal", type: .static, targets: ["WexAscensionMetal"])],
    targets: [
        .target(name: "WexAscensionMetal", path: ".", exclude: ["Ascension.metal", "main.swift", "Tests"],
                sources: ["RenderPSO.swift", "FencedHeapBuffers.swift", "TexturePyramid.swift"]),
        .testTarget(name: "WexAscensionMetalTests", dependencies: ["WexAscensionMetal"], path: "Tests"),
    ]
)
