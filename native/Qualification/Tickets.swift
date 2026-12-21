import Metal
import Foundation

@main struct Tickets {
    static func main() throws {
        guard let device = MTLCreateSystemDefaultDevice() else { exit(2) }
        let engine = try GraphicsEngine(device: device)
        let target = try engine.textures.lease(TextureRequest(width: 16, height: 16, pixelFormat: .rgba8Unorm, usage: [.renderTarget, .shaderRead], label: "completion"))
        let handle = try engine.submit([], target: target)
        try handle.wait()
        let readers = DispatchGroup()
        for _ in 0..<8 {
            DispatchQueue.global().async(group: readers) {
                do { try handle.wait() } catch { exit(3) }
            }
        }
        guard readers.wait(timeout: .now() + 3) == .success,
              handle.sharedEvent.signaledValue >= handle.sharedEventValue else {
            print("FAIL repeat wait or signal"); exit(1)
        }
        print("PASS eight repeat readers and GPU event")
    }
}
