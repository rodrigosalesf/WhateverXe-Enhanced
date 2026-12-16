// Appended to the unchanged production types, without the AppKit entry point.
@main
private enum SurfaceControl {
    static func main() async throws {
        let args = CommandLine.arguments
        let asset = AVURLAsset(url:URL(fileURLWithPath:args[1]))
        let format = PlanarFormat(rawValue:args[2])!
        let tracks = try await asset.loadTracks(withMediaType:.video)
        guard tracks.count == 1 else { throw Failure.input }
        let reader = try AVAssetReader(asset:asset)
        let output = AVAssetReaderTrackOutput(track:tracks[0], outputSettings:[
            kCVPixelBufferPixelFormatTypeKey as String: format.pixelFormat,
            kCVPixelBufferIOSurfacePropertiesKey as String: [String:Any]()
        ])
        output.alwaysCopiesSampleData = false
        guard reader.canAdd(output) else { throw Failure.reader }
        reader.add(output)
        guard reader.startReading() else { throw Failure.reader }
        var cache = OutputFormat()
        var previous: CMVideoFormatDescription?
        var count = 0, hits = 0
        var baselineTime: UInt64 = 0, cachedTime: UInt64 = 0
        var last: CMTime?
        while let sample = output.copyNextSampleBuffer() {
            let pts = CMSampleBufferGetPresentationTimeStamp(sample)
            guard let image = CMSampleBufferGetImageBuffer(sample), let bytes = format.allocationSize(image),
                  bytes <= PresentationQueue.byteLimit, pts.isNumeric,
                  last.map({CMTimeCompare(pts,$0)>0}) ?? true else { throw Failure.surface }
            last = pts
            var fresh: CMVideoFormatDescription?
            let start = DispatchTime.now().uptimeNanoseconds
            guard CMVideoFormatDescriptionCreateForImageBuffer(allocator:kCFAllocatorDefault,
                imageBuffer:image,formatDescriptionOut:&fresh)==noErr, let fresh else { throw Failure.surface }
            let middle = DispatchTime.now().uptimeNanoseconds
            let reused = try cache.resolve(image)
            let end = DispatchTime.now().uptimeNanoseconds
            baselineTime += middle-start
            cachedTime += end-middle
            guard CMVideoFormatDescriptionMatchesImageBuffer(reused,imageBuffer:image),
                  CFEqual(fresh,reused) else { throw Failure.surface }
            if let previous, previous === reused { hits += 1 }
            previous = reused
            count += 1
        }
        print("frames",count,"sameDescription",hits,"freshNs",baselineTime,"resolveNs",cachedTime)
        guard reader.status == .completed, count == Int(args[3]) else { throw Failure.incomplete }
    }
}
