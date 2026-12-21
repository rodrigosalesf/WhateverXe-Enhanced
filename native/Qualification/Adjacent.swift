import Foundation
import Metal
import WEXGraphics

// Equal input on both paths. Wall time includes planning and completion,
// excluding command construction and the full CPU readback/oracle.
@main struct Adjacent {
    static func main() throws {
        guard let gpu = MTLCreateSystemDefaultDevice() else { exit(2) }
        let engine = try GraphicsEngine(device: gpu)
        let target = try engine.textures.lease(TextureRequest(width: 256, height: 256, pixelFormat: .rgba8Unorm))
        let p = try engine.pipeline(PipelineSpec(material: "tiles", vertex: "instancedVertex", fragment: "materialFragment"))
        let buf = try engine.buffers.makeBuffer(size: InstanceData.stride * 1024)
        let data = buf.contents(as: InstanceData.self)!
        var commands = [Command]()
        for i in 0..<1024 {
            let x = i % 32, y = i / 32
            let center = SIMD2<Float>((Float(x)+0.5)/16-1, 1-(Float(y)+0.5)/16)
            data[i] = InstanceData(position: center, size: .init(repeating: 1.0/32), rotation: 0,
                                   mask: 1, color: .init(Float(x%2), Float(y%2), 1, 1), flags: 0, group: 0, depth: 0.5)
            commands.append(.draw(.init(pipeline: p, instances: buf.handle, instanceOffsetBytes: i * InstanceData.stride)))
        }
        var expected = [UInt8]()
        for y in 0..<256 {
            for x in 0..<256 {
                expected += [UInt8(x/8%2*255), UInt8(y/8%2*255), 255, 255]
            }
        }
        print("iteration,warmup,selection,draws,total_ms,encode_ms,verified_pixels")
        for i in 0..<34 {
            let modes: [BackendSelection] = [.direct, .automatic(.adaptive)]
            for mode in i.isMultiple(of: 2) ? modes : Array(modes.reversed()) {
                let t = DispatchTime.now().uptimeNanoseconds
                let r = try engine.submit(commands, target: target, selection: mode).wait()
                let elapsed = Double(DispatchTime.now().uptimeNanoseconds - t) / 1e6
                let image = try engine.textures.readback(target)
                guard r.drawCalls == (mode == .direct ? 1024 : 1), image == expected else {
                    fputs("unexpected draw count or tile mismatch\n", stderr)
                    exit(1)
                }
                print("\(i),\(i<2),\(mode.name),\(r.drawCalls),\(elapsed),\(1000*r.encodeSeconds),65536")
            }
        }
    }
}
