// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "WexPipelineCache",
    platforms: [.macOS(.v13)],
    products: [
        .library(name: "WexComputeCache", type: .static, targets: ["WexComputeCache"]),
        .executable(name: "wex_pipeline_cache", targets: ["wex_pipeline_cache"]),
    ],
    targets: [
        .target(name: "WexComputeCache"),
        .executableTarget(name: "wex_pipeline_cache", dependencies: ["WexComputeCache"]),
        .testTarget(name: "WexComputeCacheTests", dependencies: ["WexComputeCache"]),
    ]
)
