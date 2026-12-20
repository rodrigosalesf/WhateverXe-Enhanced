// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "GenesisCapture",
    platforms: [.macOS(.v13)],
    products: [
        .library(name: "GenesisCapture", targets: ["GenesisCapture"]),
        .executable(name: "wex-state216", targets: ["wex-state216"]),
    ],
    targets: [
        .target(name: "GenesisCapture"),
        .executableTarget(name: "wex-state216", dependencies: ["GenesisCapture"]),
        .testTarget(name: "GenesisCaptureTests", dependencies: ["GenesisCapture"]),
    ]
)
