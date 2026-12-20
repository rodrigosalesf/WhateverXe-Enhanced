import Foundation
import Metal

public enum SpatialFilter: String, CaseIterable {
    case bilinear, bicubic, lanczos, edge, easu
}

public enum SpatialSharpening {
    case adaptive, rcas
}

public struct MotionFailure: Error, CustomStringConvertible {
    public let description: String
    public init(_ description: String) { self.description = description }
}

public final class SpatialScaler {
    private let device: MTLDevice
    private let pipelines: [SpatialFilter: MTLComputePipelineState]
    private let sharpen: MTLComputePipelineState
    private let rcas: MTLComputePipelineState

    public init(device: MTLDevice, library: MTLLibrary) throws {
        func pipeline(_ name: String) throws -> MTLComputePipelineState {
            guard let function = library.makeFunction(name: name) else {
                throw MotionFailure("Missing Metal function \(name)")
            }
            return try device.makeComputePipelineState(function: function)
        }
        var states: [SpatialFilter: MTLComputePipelineState] = [:]
        for filter in SpatialFilter.allCases {
            states[filter] = try pipeline("wex_\(filter.rawValue)")
        }
        self.device = device
        self.pipelines = states
        self.sharpen = try pipeline("wex_sharpen")
        self.rcas = try pipeline("wex_rcas")
    }

    // Textures represent opaque, already color-converted SDR samples. The
    // caller owns allocation, command submission and resource lifetime.
    public func encode(
        _ filter: SpatialFilter, input: MTLTexture, output: MTLTexture,
        in command: MTLCommandBuffer, intermediate: MTLTexture? = nil, sharpness: Float = 0,
        sharpening: SpatialSharpening = .adaptive
    ) throws {
        func valid(_ texture: MTLTexture) -> Bool {
            texture.device === device && texture.textureType == .type2D
                && [.rgba8Unorm, .bgra8Unorm].contains(texture.pixelFormat)
        }
        guard command.device === device, valid(input), valid(output),
              input.pixelFormat == output.pixelFormat,
              input !== output, output.width >= input.width, output.height >= input.height,
              input.usage.contains(.shaderRead), output.usage.contains(.shaderWrite),
              (0...1).contains(sharpness), let state = pipelines[filter] else {
            throw MotionFailure("Invalid spatial scaling resources or parameters")
        }

        let scaled: MTLTexture
        if sharpness > 0 {
            guard let intermediate, valid(intermediate), intermediate.pixelFormat == output.pixelFormat,
                  intermediate !== input, intermediate !== output,
                  intermediate.width == output.width, intermediate.height == output.height,
                  intermediate.usage.contains([.shaderRead, .shaderWrite]) else {
                throw MotionFailure("Sharpening requires a distinct output-sized intermediate")
            }
            scaled = intermediate
        } else {
            scaled = output
        }
        try dispatch(state, from: input, to: scaled, in: command)
        if sharpness > 0 {
            try dispatch(sharpening == .rcas ? rcas : sharpen, from: scaled, to: output, in: command, strength: sharpness)
        }
    }

    private func dispatch(
        _ state: MTLComputePipelineState, from input: MTLTexture, to output: MTLTexture,
        in command: MTLCommandBuffer, strength: Float? = nil
    ) throws {
        guard let encoder = command.makeComputeCommandEncoder() else {
            throw MotionFailure("Could not create spatial compute encoder")
        }
        encoder.setComputePipelineState(state)
        encoder.setTexture(input, index: 0)
        encoder.setTexture(output, index: 1)
        if var strength {
            encoder.setBytes(&strength, length: MemoryLayout<Float>.size, index: 0)
        }
        let width = state.threadExecutionWidth
        let height = min(8, state.maxTotalThreadsPerThreadgroup / width)
        encoder.dispatchThreadgroups(
            MTLSize(width: (output.width + width - 1) / width,
                    height: (output.height + height - 1) / height, depth: 1),
            threadsPerThreadgroup: MTLSize(width: width, height: height, depth: 1)
        )
        encoder.endEncoding()
    }
}
