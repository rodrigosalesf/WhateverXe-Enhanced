import Metal
import WEXGraphics

// Build with the release WEXGraphics dylib. A label containing a field
// delimiter cannot turn a non-specialised shader into a specialised hit.
@main
struct PipelineIdentity {
    static func main() throws {
        guard let device = MTLCreateSystemDefaultDevice() else { exit(77) }
        let engine = try GraphicsEngine(device: device)
        var first = PipelineSpec(material: "test", vertexDescriptor: "scene|c[mode]=1")
        let second = PipelineSpec(material: "test", constants: ["mode": 1])
        guard first.cacheKey(libraryGeneration: 1) != second.cacheKey(libraryGeneration: 1) else {
            print("FAIL delimiter collision")
            exit(1)
        }
        first.vertexDescriptor = "scene"
        let handle = try engine.pipeline(first)
        DispatchQueue.concurrentPerform(iterations: 128) { _ in
            precondition((try? engine.pipeline(first)) == handle)
        }
        first.constants = ["mode": Int64.max]
        guard (try? engine.pipeline(first)) == nil else { exit(2) }
        print("PASS distinct PSO keys, concurrent handle reuse and Int32 bounds")
    }
}
