// swift-tools-version: 5.9
// EngineProbe — CLI validation and benchmarking harness for WEXGraphics.
import PackageDescription

let package = Package(
    name: "EngineProbe",
    platforms: [.macOS(.v13)],
    products: [.executable(name: "EngineProbe", targets: ["EngineProbe"])],
    dependencies: [.package(path: "../WEXGraphics")],
    targets: [
        .executableTarget(name: "EngineProbe", dependencies: [.product(name: "WEXGraphics", package: "WEXGraphics")],
                          path: "Sources/EngineProbe"),
    ],
    swiftLanguageVersions: [.v5]
)
