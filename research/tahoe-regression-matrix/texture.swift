import Foundation
import Metal
import IOSurface
import CoreVideo

let side = 64
func wait(_ cmd: MTLCommandBuffer) -> String {
    let sem = DispatchSemaphore(value: 0)
    cmd.addCompletedHandler { _ in sem.signal() }
    cmd.commit()
    guard sem.wait(timeout: .now() + 10) == .success else { return "timeout" }
    return cmd.status == .completed ? "completed" : "command_failed"
}
func pixel(_ texture: MTLTexture, x: Int, y: Int) -> [Int] {
    var bytes = [UInt8](repeating: 0, count: 4)
    bytes.withUnsafeMutableBytes {
        texture.getBytes($0.baseAddress!, bytesPerRow: 4, from: MTLRegionMake2D(x, y, 1, 1), mipmapLevel: 0)
    }
    return bytes.map(Int.init)
}
func expected(_ bgra: Bool, _ red: Bool) -> [Int] {
    if !red { return [0,255,0,255] }
    return bgra ? [0,0,255,255] : [255,0,0,255]
}
func render(_ device: MTLDevice, _ format: MTLPixelFormat, _ surface: IOSurfaceRef? = nil, size: Int = 64, privateTexture: Bool = false) -> [String: Any] {
    let side = size
    let bgra = format == .bgra8Unorm
    let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: side, height: side, mipmapped: false)
    desc.storageMode = privateTexture ? .private : .shared
    desc.usage = [.renderTarget, .shaderRead]
    let target: MTLTexture?
    if let surface = surface { target = device.makeTexture(descriptor: desc, iosurface: surface, plane: 0) }
    else { target = device.makeTexture(descriptor: desc) }
    guard let texture = target, let queue = device.makeCommandQueue() else { return ["status":"texture_or_queue_unavailable"] }
    let code = """
    #include <metal_stdlib>
    using namespace metal;
    vertex float4 vtx(uint id [[vertex_id]]) {
        const float2 p[3] = {float2(-0.7,-0.7),float2(0.7,-0.7),float2(0.0,0.7)};
        return float4(p[id],0,1);
    }
    fragment float4 frag() { return float4(0,1,0,1); }
    """
    do {
        let library = try device.makeLibrary(source: code, options: nil)
        let descriptor = MTLRenderPipelineDescriptor()
        descriptor.vertexFunction = library.makeFunction(name: "vtx")
        descriptor.fragmentFunction = library.makeFunction(name: "frag")
        descriptor.colorAttachments[0].pixelFormat = format
        let pipeline = try device.makeRenderPipelineState(descriptor: descriptor)
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColorMake(1,0,0,1)
        guard let cmd = queue.makeCommandBuffer(), let enc = cmd.makeRenderCommandEncoder(descriptor: pass) else { return ["status":"encoder_unavailable"] }
        enc.setRenderPipelineState(pipeline)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        enc.endEncoding()
        let status = wait(cmd)
        guard status == "completed" else { return ["status":status] }
        let stride = ((side*4+255)/256)*256
        guard let buffer = device.makeBuffer(length:stride*side,options:.storageModeShared),
              let copy = queue.makeCommandBuffer(), let blit = copy.makeBlitCommandEncoder() else { return ["status":"staging_unavailable"] }
        memset(buffer.contents(),0,stride*side)
        blit.copy(from:texture,sourceSlice:0,sourceLevel:0,sourceOrigin:MTLOrigin(x:0,y:0,z:0),sourceSize:MTLSize(width:side,height:side,depth:1),to:buffer,destinationOffset:0,destinationBytesPerRow:stride,destinationBytesPerImage:stride*side)
        blit.endEncoding()
        let copyStatus=wait(copy)
        guard copyStatus=="completed" else { return ["status":copyStatus,"stage":"readback"] }
        let data=buffer.contents().assumingMemoryBound(to:UInt8.self)
        let mid=(side/2)*stride+(side/2)*4
        let corner=(0..<4).map{Int(data[$0])}
        let center=(0..<4).map{Int(data[mid+$0])}
        var result: [String: Any] = ["status":corner == expected(bgra,true) && center == expected(bgra,false) ? "pass":"pixel_mismatch","staged_corner":corner,"staged_center":center,"staged_stride":stride,"size":side,"private_texture":privateTexture]
        if !privateTexture {
            result["direct_corner"]=pixel(texture,x:0,y:0)
            result["direct_center"]=pixel(texture,x:side/2,y:side/2)
        }
        if let surface = surface {
            let lock = IOSurfaceLock(surface,.readOnly,nil)
            result["surface_lock"] = Int(lock)
            if lock == 0 {
                let bytes = IOSurfaceGetBaseAddress(surface).assumingMemoryBound(to: UInt8.self)
                let stride = IOSurfaceGetBytesPerRow(surface)
                let offset = (side/2)*stride+(side/2)*4
                let directCorner = (0..<4).map { Int(bytes[$0]) }
                let directCenter = (0..<4).map { Int(bytes[offset+$0]) }
                result["surface_stride"] = stride
                result["surface_corner"] = directCorner
                result["surface_center"] = directCenter
                result["surface_readback"] = directCorner == expected(bgra,true) && directCenter == expected(bgra,false) ? "pass":"pixel_mismatch"
                result["surface_unlock"] = Int(IOSurfaceUnlock(surface,.readOnly,nil))
            }
        }
        return result
    } catch { return ["status":"pipeline_error","error":String(describing:error)] }
}
func surfaceProbe(_ d: MTLDevice) -> [String: Any] {
    let props: [CFString:Any] = [kIOSurfaceWidth:side,kIOSurfaceHeight:side,kIOSurfaceBytesPerElement:4,kIOSurfaceBytesPerRow:side*4,kIOSurfaceAllocSize:side*side*4,kIOSurfacePixelFormat:UInt32(kCVPixelFormatType_32BGRA)]
    guard let surface = IOSurfaceCreate(props as CFDictionary) else { return ["status":"allocation_unavailable"] }
    return render(d,.bgra8Unorm,surface)
}
func videoTexture(_ d: MTLDevice, _ format: OSType) -> [String: Any] {
    var buffer: CVPixelBuffer?
    let props: [CFString:Any] = [kCVPixelBufferIOSurfacePropertiesKey:[:], kCVPixelBufferMetalCompatibilityKey:true]
    let s = CVPixelBufferCreate(kCFAllocatorDefault,side,side,format,props as CFDictionary,&buffer)
    guard s == kCVReturnSuccess, let buffer = buffer else { return ["status":"pixel_buffer_unavailable","code":Int(s)] }
    var cache: CVMetalTextureCache?
    let cs = CVMetalTextureCacheCreate(kCFAllocatorDefault,nil,d,nil,&cache)
    guard cs == kCVReturnSuccess, let cache = cache else { return ["status":"texture_cache_unavailable","code":Int(cs)] }
    let count = CVPixelBufferGetPlaneCount(buffer)
    let formats: [MTLPixelFormat] = count == 2 ? [.r8Unorm,.rg8Unorm] : [.bgra8Unorm]
    var rows: [[String:Any]] = []
    for (i,pf) in formats.enumerated() {
        let w = count == 0 ? CVPixelBufferGetWidth(buffer):CVPixelBufferGetWidthOfPlane(buffer,i)
        let h = count == 0 ? CVPixelBufferGetHeight(buffer):CVPixelBufferGetHeightOfPlane(buffer,i)
        var cv: CVMetalTexture?
        let status = CVMetalTextureCacheCreateTextureFromImage(kCFAllocatorDefault,cache,buffer,nil,pf,w,h,i,&cv)
        let metal = cv.flatMap { CVMetalTextureGetTexture($0) }
        rows.append(["plane":i,"width":w,"height":h,"status":Int(status),"metal_texture_created":metal != nil])
    }
    return ["status":"observed","plane_count":count,"planes":rows,"gpu_processing":"not_tested"]
}
func eventProbe(_ d: MTLDevice) -> [String:Any] {
    guard let e = d.makeSharedEvent(), let q = d.makeCommandQueue(), let q2 = d.makeCommandQueue(), let b = d.makeBuffer(length:256,options:.storageModeShared), let c = q.makeCommandBuffer(), let enc = c.makeBlitCommandEncoder() else { return ["status":"unavailable"] }
    memset(b.contents(),0,256)
    enc.fill(buffer:b,range:0..<256,value:0x51)
    enc.endEncoding()
    c.encodeSignalEvent(e,value:1)
    let s = wait(c)
    guard s == "completed", e.signaledValue >= 1 else { return ["status":"signal_failed","command":s,"value":String(e.signaledValue)] }
    guard let c2=q2.makeCommandBuffer() else { return ["status":"second_queue_unavailable"] }
    c2.encodeWaitForEvent(e,value:1)
    guard let enc2=c2.makeBlitCommandEncoder() else { return ["status":"second_encoder_unavailable"] }
    enc2.fill(buffer:b,range:128..<256,value:0x62)
    enc2.endEncoding()
    let s2=wait(c2)
    guard s2 == "completed" else { return ["status":s2] }
    let p=b.contents().assumingMemoryBound(to:UInt8.self)
    return ["status":(0..<256).allSatisfy { p[$0] == ($0<128 ? 0x51:0x62) } ? "pass":"readback_mismatch","signal_value":String(e.signaledValue),"scope":"sequential queues; no concurrency claim"]
}
if CommandLine.arguments.contains("--self-test") {
    precondition(expected(true,true)==[0,0,255,255])
    precondition(expected(false,true)==[255,0,0,255])
    precondition(expected(true,false)==[0,255,0,255])
    print("3 pixel oracle assertions passed")
} else {
    let report=MTLCopyAllDevices().map { d -> [String:Any] in
        ["name":d.name,"bgra8_shared":render(d,.bgra8Unorm),"rgba8_shared":render(d,.rgba8Unorm),"bgra8_private":render(d,.bgra8Unorm,privateTexture:true),"rgba8_private":render(d,.rgba8Unorm,privateTexture:true),"bgra8_odd_size":render(d,.bgra8Unorm,size:67),"bgra8_1080_square":render(d,.bgra8Unorm,size:1080,privateTexture:true),"iosurface_render":surfaceProbe(d),"cv_bgra":videoTexture(d,kCVPixelFormatType_32BGRA),"cv_nv12":videoTexture(d,kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange),"shared_event":eventProbe(d)]
    }
    let data=try JSONSerialization.data(withJSONObject:report,options:[.prettyPrinted,.sortedKeys])
    FileHandle.standardOutput.write(data)
    print()
}
