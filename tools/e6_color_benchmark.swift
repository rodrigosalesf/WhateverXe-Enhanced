// Controlled offscreen Metal gradient/blending benchmark. No WindowServer
// hook, display mode changes, ICC writes, or assertion about physical output.
import Foundation
import Metal

let width = 4096
let height = 4
let shader = """
#include <metal_stdlib>
using namespace metal;
struct E6Vertex { float4 position [[position]]; };
vertex E6Vertex e6_vertex(uint i [[vertex_id]]) {
    const float2 p[3] = {float2(-1,-1),float2(3,-1),float2(-1,3)};
    E6Vertex out; out.position=float4(p[i],0,1); return out;
}
fragment float4 e6_fragment(float4 p [[position]]) {
    float t = (p.x - 0.5f) / 4095.0f;
    uint y = uint(p.y);
    if(y==0) return float4(t,t,t,1);
    if(y==1) return float4(t/8,t/8,t/8,1);
    if(y==2) return float4(t, t/2, 1-t,1);
    return float4(t,t/2,1-t,0.375);
}
"""

func half(_ v: UInt16) -> Double {
    let sign = (v & 0x8000) == 0 ? 1.0 : -1.0
    let exponent = Int((v >> 10) & 31)
    let fraction = Double(v & 1023) / 1024
    if exponent == 31 { return fraction == 0 ? sign * Double.infinity : Double.nan }
    if exponent == 0 { return sign * fraction * pow(2.0, -14.0) }
    return sign * (1 + fraction) * pow(2.0, Double(exponent - 15))
}
func ideal(_ x: Int, _ y: Int) -> [Double] {
    let t = Double(x) / Double(width - 1)
    switch y {
    case 0: return [t,t,t]
    case 1: return [t/8,t/8,t/8]
    case 2: return [t,t/2,1-t]
    default:
        return [t*0.375+0.125*0.625, t/2*0.375+0.25*0.625, (1-t)*0.375+0.5*0.625]
    }
}
func rgb(_ p: UnsafeRawPointer, _ format: MTLPixelFormat) -> [Double] {
    if format == .rgba8Unorm {
        return (0..<3).map { Double(p.load(fromByteOffset: $0, as: UInt8.self))/255 }
    }
    if format == .rgb10a2Unorm {
        let v = p.load(as: UInt32.self)
        return (0..<3).map { Double((v >> (10*$0)) & 1023)/1023 }
    }
    return (0..<3).map { half(p.load(fromByteOffset: 2*$0, as: UInt16.self)) }
}
func measure(_ device: MTLDevice, _ queue: MTLCommandQueue, _ library: MTLLibrary,
             _ format: MTLPixelFormat, _ name: String) throws -> [String: Any] {
    let bpp = format == .rgba16Float ? 8 : 4
    let stride = width * bpp
    let descriptor = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: width,
                                                               height: height, mipmapped: false)
    descriptor.storageMode = .private
    descriptor.usage = [.renderTarget]
    guard let texture = device.makeTexture(descriptor: descriptor),
          let buffer = device.makeBuffer(length: stride*height, options: .storageModeShared),
          let command = queue.makeCommandBuffer(),
          let vertex = library.makeFunction(name: "e6_vertex"),
          let fragment = library.makeFunction(name: "e6_fragment") else {
        throw NSError(domain: "E6Resources", code: 1)
    }
    let pd = MTLRenderPipelineDescriptor()
    pd.vertexFunction = vertex
    pd.fragmentFunction = fragment
    let color = pd.colorAttachments[0]!
    color.pixelFormat = format
    color.isBlendingEnabled = true
    color.sourceRGBBlendFactor = .sourceAlpha
    color.destinationRGBBlendFactor = .oneMinusSourceAlpha
    color.sourceAlphaBlendFactor = .one
    color.destinationAlphaBlendFactor = .zero
    let pipeline = try device.makeRenderPipelineState(descriptor: pd)
    let pass = MTLRenderPassDescriptor()
    let target = pass.colorAttachments[0]!
    target.texture = texture
    target.loadAction = .clear
    target.storeAction = .store
    target.clearColor = MTLClearColorMake(0.125,0.25,0.5,1)
    guard let render = command.makeRenderCommandEncoder(descriptor: pass) else {
        throw NSError(domain: "E6Render", code: 2)
    }
    render.setRenderPipelineState(pipeline)
    render.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    render.endEncoding()
    guard let blit = command.makeBlitCommandEncoder() else {
        throw NSError(domain: "E6Blit", code: 3)
    }
    blit.copy(from: texture, sourceSlice: 0, sourceLevel: 0,
              sourceOrigin: MTLOrigin(x: 0,y: 0,z: 0),
              sourceSize: MTLSize(width: width,height: height,depth: 1),
              to: buffer,destinationOffset: 0,destinationBytesPerRow: stride,
              destinationBytesPerImage: stride*height)
    blit.endEncoding()
    let start = ProcessInfo.processInfo.systemUptime
    command.commit()
    command.waitUntilCompleted()
    let elapsed = ProcessInfo.processInfo.systemUptime - start
    guard command.status == .completed else {
        throw NSError(domain: "E6GPUExecution", code: 4)
    }
    var rows: [[String: Any]] = []
    let labels = ["gray","dark-gray","mixed-rgb","alpha-blend"]
    for y in 0..<height {
        var codes = Set<Double>()
        var sum = 0.0, bias = 0.0, maxError = 0.0
        var reversals = 0
        var prior = -1.0
        for x in 0..<width {
            let values = rgb(UnsafeRawPointer(buffer.contents().advanced(by: y*stride+x*bpp)),format)
            let expected = ideal(x,y)
            guard values.allSatisfy({ $0.isFinite && $0 >= 0 && $0 <= 1 }) else {
                throw NSError(domain: "E6InvalidPixels",code: 5)
            }
            if values[0] < prior { reversals += 1 }
            prior = values[0]
            codes.insert(values[0])
            for c in 0..<3 {
                let e = values[c]-expected[c]
                sum += e*e
                bias += e
                maxError = max(maxError,abs(e))
            }
        }
        let n = Double(width*3)
        rows.append(["pattern":labels[y],"distinct_red":codes.count,"rmse":sqrt(sum/n),
                     "bias":bias/n,"max_error":maxError,"red_reversals":reversals])
    }
    return ["format":name,"status":"measured-offscreen","rows":rows,"wall_seconds":elapsed]
}
func selfTest() -> Bool {
    let words: [UInt32] = [0x3ff | (0x200<<10)]
    let packed = words.withUnsafeBytes { rgb($0.baseAddress!, .rgb10a2Unorm) }
    return half(0x3c00)==1 && half(0x3800)==0.5 && half(1)==pow(2.0,-24.0) &&
        half(0x7c00).isInfinite && half(0x7e00).isNaN &&
        packed[0]==1 && abs(packed[1]-512.0/1023)<1e-10 && packed[2]==0 &&
        ideal(0,0)==[0,0,0] && ideal(width-1,1)==[0.125,0.125,0.125] &&
        ideal(0,3)==[0.078125,0.15625,0.6875]
}
let args = Array(CommandLine.arguments.dropFirst())
if args == ["--self-test"] {
    guard selfTest() else { exit(1) }
    print("PASS E6 packed RGB and half-float decoder; host only")
    exit(0)
}
guard args.isEmpty else { exit(2) }
guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue() else {
    FileHandle.standardError.write(Data("Metal device unavailable\n".utf8)); exit(3)
}
do {
    let library = try device.makeLibrary(source: shader, options: nil)
    var results: [[String: Any]] = []
    let formats: [(MTLPixelFormat,String)] = [(.rgba8Unorm,"rgba8Unorm"),
                                                  (.rgb10a2Unorm,"rgb10a2Unorm"),
                                                  (.rgba16Float,"rgba16Float")]
    for (format,name) in formats {
        do { results.append(try measure(device,queue,library,format,name)) }
        catch { results.append(["format":name,"status":"unavailable-or-failed"]) }
    }
    let matchingBuiltIn = MTLCopyAllDevices().filter {
        $0.location == .builtIn && $0.locationNumber == device.locationNumber
    }
    var identity: [String: Any] = [:]
    if device.location == .builtIn, (0...1).contains(device.locationNumber),
       matchingBuiltIn.count == 1, matchingBuiltIn.first?.registryID == device.registryID {
        identity = ["location":"built-in","number":device.locationNumber]
    }
    let report: [String:Any] = ["schema":2,"status":"offscreen-only",
        "device":device.name,"device_identity":identity,
        "width":width,"height":height,"results":results,
        "limitation":"Same-machine built-in GPU comparison only; not WindowServer, ICC, eDP scanout or optical measurement; no visual quality claim."]
    let data = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted,.sortedKeys])
    print(String(decoding:data,as:UTF8.self))
    if results.contains(where: { ($0["status"] as? String) != "measured-offscreen" }) { exit(4) }
} catch { FileHandle.standardError.write(Data("Metal shader unavailable\n".utf8)); exit(3) }
