import Foundation
import CoreImage
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers
import Metal
func grayLevels(_ bits:Int)->Int {
    let levels=(1<<bits)-1
    return Set((0..<256).map { Int((Double(Int((Double($0)*Double(levels)/255).rounded()))*255/Double(levels)).rounded()) }).count
}
func render(_ ctx:CIContext,_ width:Int,_ height:Int)->[String:Any] {
    let extent=CGRect(x:0,y:0,width:width,height:height)
    let src=CIImage(color:CIColor(red:0.2,green:0.5,blue:0.8)).cropped(to:extent)
    let filtered=src.applyingFilter("CIColorControls",parameters:["inputSaturation":0.0])
    let start=ProcessInfo.processInfo.systemUptime
    guard let cg=ctx.createCGImage(filtered,from:extent) else{return ["status":"render_unavailable","width":width,"height":height]}
    var result:[String:Any]=["status":"rendered","width":cg.width,"height":cg.height,"wall_seconds":ProcessInfo.processInfo.systemUptime-start]
    let data=NSMutableData()
    if let dest=CGImageDestinationCreateWithData(data,UTType.heic.identifier as CFString,1,nil){
        CGImageDestinationAddImage(dest,cg,[kCGImageDestinationLossyCompressionQuality:0.8] as CFDictionary)
        if CGImageDestinationFinalize(dest),let source=CGImageSourceCreateWithData(data,nil),let decoded=CGImageSourceCreateImageAtIndex(source,0,nil){
            result["heic"]=["status":"roundtrip","bytes":data.length,"width":decoded.width,"height":decoded.height]
        }else{result["heic"]=["status":"encode_or_decode_unavailable"]}
    }else{result["heic"]=["status":"encoder_unavailable"]}
    return result
}
if CommandLine.arguments.contains("--self-test"){
    precondition(grayLevels(8)==256)
    precondition(grayLevels(6)==64)
    print("2 quantization oracle assertions passed")
}else{
    let cpu=CIContext(options:[.useSoftwareRenderer:true])
    var report:[String:Any]=["quantization_reference":["eight_bit_levels":grayLevels(8),"six_bit_levels":grayLevels(6),"scope":"synthetic; not panel measurement"],"cpu":[render(cpu,1920,1080),render(cpu,3840,2160)]]
    if let d=MTLCreateSystemDefaultDevice(){let gpu=CIContext(mtlDevice:d);report["metal_context"]=[render(gpu,1920,1080),render(gpu,3840,2160)]}
    else{report["metal_context"]="unavailable"}
    let data=try JSONSerialization.data(withJSONObject:report,options:[.prettyPrinted,.sortedKeys]);FileHandle.standardOutput.write(data);print()
}
