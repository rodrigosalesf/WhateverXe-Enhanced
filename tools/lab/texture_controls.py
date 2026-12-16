"""Generate isolated controls in scratch. Keep the original Metal probe unchanged."""
import pathlib
source = pathlib.Path("tools/metal_probe.swift").read_text()
def edit(old, new):
    global source
    assert source.count(old)==1
    source=source.replace(old,new)
edit('    textureDescriptor.usage = .renderTarget', '''    textureDescriptor.usage = .renderTarget
    let variant = ProcessInfo.processInfo.environment["CONTROL"] ?? "normal"
    if backing == "shared" && variant == "cpu" { textureDescriptor.allowGPUOptimizedContents = false }
    if backing == "shared" && variant == "managed" { textureDescriptor.storageMode = .managed }''')
edit('        blit.endEncoding()\n        let timing: Timing', '''        if backing == "shared" && variant == "managed" { blit.synchronize(resource: target) }
        if backing == "shared" && variant == "optimize" { blit.optimizeContentsForCPUAccess(texture: target) }
        blit.endEncoding()
        let timing: Timing''')
edit('            renderReadback("texture-getBytes", device: device, stride: rowBytes, mismatch: mismatch)', '''            print("first pixel", Array(direct.prefix(4)))
            renderReadback("texture-getBytes", device: device, stride: rowBytes, mismatch: mismatch)
            if let mismatch { throw failure("direct-pixel-mismatch-at-"+mismatch) }''')
edit('width: 67, height: 35, inspectPaths: true','width: ProcessInfo.processInfo.environment["CONTROL"] == "aligned" ? 64 : 67, height: 35, inspectPaths: true')
edit('width=67 height=35','height=35')
pathlib.Path("control.swift").write_text(source)
