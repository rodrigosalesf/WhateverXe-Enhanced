import Foundation
import CoreVideo
import VideoToolbox
import CoreMedia

final class Counts {
    let lock = NSLock()
    var indices = Set<Int64>()
    var invalid = false
    var bytes = 0
    func receive(_ status: OSStatus, _ flags: VTEncodeInfoFlags, _ sample: CMSampleBuffer?) {
        lock.lock()
        defer { lock.unlock() }
        guard status == noErr, !flags.contains(.frameDropped), let sample,
              CMSampleBufferDataIsReady(sample), CMSampleBufferGetNumSamples(sample) == 1,
              let block = CMSampleBufferGetDataBuffer(sample), CMBlockBufferGetDataLength(block) > 0
        else { invalid = true; return }
        let pts = CMSampleBufferGetPresentationTimeStamp(sample)
        let index = CMTimeConvertScale(pts, timescale: 30, method: .default)
        guard pts.isNumeric, CMTimeCompare(pts,index) == 0,
              (0..<30).contains(index.value), indices.insert(index.value).inserted else { invalid = true; return }
        bytes += CMBlockBufferGetDataLength(block)
    }
}
func run() -> Bool {
    let codec = CommandLine.arguments[1] == "avc" ? kCMVideoCodecType_H264 : kCMVideoCodecType_HEVC
    let required = CommandLine.arguments[2] == "required"
    let spec = [kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder as String: required,
                kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder as String: required] as CFDictionary
    let attrs = [kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                 kCVPixelBufferIOSurfacePropertiesKey as String: [String:Any]()] as CFDictionary
    var output: VTCompressionSession?
    let counts = Counts()
    let status = VTCompressionSessionCreate(allocator: nil, width: 1920, height: 1080, codecType: codec,
        encoderSpecification: spec, imageBufferAttributes: attrs, compressedDataAllocator: nil,
        outputCallback: nil, refcon: nil, compressionSessionOut: &output)
    print("create", status)
    guard status == noErr, let session = output else { return false }
    defer { VTCompressionSessionInvalidate(session) }
    guard VTSessionSetProperty(session, key: kVTCompressionPropertyKey_AverageBitRate, value: NSNumber(value: 6000000)) == noErr,
          VTCompressionSessionPrepareToEncodeFrames(session) == noErr,
          let pool = VTCompressionSessionGetPixelBufferPool(session) else { return false }
    for frame in 0..<30 {
        var raw: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil,pool,&raw) == kCVReturnSuccess, let image = raw,
              CVPixelBufferGetPixelFormatType(image) == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
              CVPixelBufferGetPlaneCount(image)==2, CVPixelBufferLockBaseAddress(image,[]) == kCVReturnSuccess else { return false }
        for plane in 0..<2 {
            guard let base = CVPixelBufferGetBaseAddressOfPlane(image,plane) else {
                CVPixelBufferUnlockBaseAddress(image,[])
                return false
            }
            let stride = CVPixelBufferGetBytesPerRowOfPlane(image,plane)
            for y in 0..<CVPixelBufferGetHeightOfPlane(image,plane) {
                memset(base.advanced(by:y*stride), plane == 0 ? Int32(16+(y+frame*3)%220) : 128, stride)
            }
        }
        guard CVPixelBufferUnlockBaseAddress(image,[]) == kCVReturnSuccess else { return false }
        let sent = VTCompressionSessionEncodeFrame(session, imageBuffer: image,
            presentationTimeStamp: CMTime(value:Int64(frame),timescale:30), duration: CMTime(value:1,timescale:30),
            frameProperties: nil, infoFlagsOut: nil) { status, flags, sample in
                counts.receive(status,flags,sample)
            }
        guard sent == noErr else { print("submit",sent); return false }
    }
    guard VTCompressionSessionCompleteFrames(session, untilPresentationTimeStamp: .invalid) == noErr else { return false }
    var observed: CFTypeRef?
    let property = withUnsafeMutablePointer(to: &observed) { pointer in
        VTSessionCopyProperty(session,key:kVTCompressionPropertyKey_UsingHardwareAcceleratedVideoEncoder,
            allocator:nil,valueOut:UnsafeMutableRawPointer(pointer))
    }
    counts.lock.lock()
    defer { counts.lock.unlock() }
    print("frames",counts.indices.count,"bytes",counts.bytes,"invalid",counts.invalid,"property",property,"value",observed as Any)
    return property == noErr && observed.map{ CFGetTypeID($0) == CFBooleanGetTypeID() } == true &&
        (observed as? NSNumber)?.boolValue == required && counts.indices.count == 30 && !counts.invalid
}
exit(run() ? 0 : 1)
