// swift-tools-version: 5.9
// WEXGraphics: a dependency-free, dynamic Swift library for deterministic Metal work orchestration.
// Build: xcrun swift build -c release --package-path native/WEXGraphics
import PackageDescription

let package = Package(
    name: "WEXGraphics",
    platforms: [.macOS(.v13)],
    products: [
        .library(name: "WEXGraphics", type: .dynamic, targets: ["WEXGraphics"]),
    ],
    targets: [
        .target(
            name: "WEXGraphics",
            path: "Sources/WEXGraphics",
            swiftSettings: [.unsafeFlags(["-strict-concurrency=minimal"])]
        ),
    ],
    swiftLanguageVersions: [.v5]
)
