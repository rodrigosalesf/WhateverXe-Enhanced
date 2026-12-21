import Metal
import Foundation
@main struct Pool {
    static func main() throws {
        guard let device = MTLCreateSystemDefaultDevice() else { exit(2) }
        let engine = try GraphicsEngine(device: device)
        let pool = engine.buffers
        let a = try pool.makeBuffer(size: 128)
        try pool.release(a)
        let b = try pool.makeBuffer(size: 128)
        let textures = engine.textures
        let req = TextureRequest(width: 32, height: 32, pixelFormat: .rgba8Unorm, usage: [.renderTarget], label: "test")
        let x = try textures.lease(req)
        try textures.release(x)
        let y = try textures.lease(req)
        let staleBuffer = (try? pool.resolve(a.handle)) != nil
        let staleTexture = (try? textures.release(x)) != nil
        print("stale buffer accepted=\(staleBuffer), stale texture accepted=\(staleTexture)")
        guard !staleBuffer, !staleTexture, a.buffer === b.buffer, x.texture === y.texture else { exit(1) }
        try textures.release(y)
        try pool.release(b)
        let request = BufferRequest(size: 256, alignment: 256, cpuAccessible: false, role: .indirect)
        let old = try pool.lease(request)
        try pool.release(old)
        let fresh = try pool.lease(request)
        guard fresh.buffer === old.buffer, (try? pool.resolve(old.handle)) == nil else {
            print("FAIL private reuse"); exit(5)
        }
        try pool.release(fresh)
        pool.setFreeBytesLimit(0)
        guard pool.stats.capacityBytes == 0 else { exit(6) }
        pool.setFreeBytesLimit(128 << 20)
        let tiny = TexturePool(device: device, maxTextureBytes: 4096)
        let large = try tiny.lease(req)
        try tiny.release(large)
        var small = req
        small.width = 16
        let half = try tiny.lease(small)
        guard tiny.stats.entries == 1, (try? tiny.lease(req)) == nil else {
            print("FAIL retained or reused over budget"); exit(7)
        }
        try tiny.release(half)
        DispatchQueue.concurrentPerform(iterations: 512) { _ in
            do {
                let s = try pool.makeBuffer(size: 1024)
                let t = try textures.lease(req)
                try textures.release(t)
                try pool.release(s)
            } catch { exit(3) }
        }
        pool.trim()
        guard pool.stats.capacityBytes == 0, textures.stats.inUse == 0 else { exit(4) }
        print("PASS 512 parallel leases and trim")
    }
}
