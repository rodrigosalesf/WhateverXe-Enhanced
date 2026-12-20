import Darwin
import Foundation
import Metal
import ObjectiveC

func members(_ cls: AnyClass) {
    var count: UInt32 = 0
    if let properties = class_copyPropertyList(cls, &count) {
        defer { free(properties) }
        for index in 0..<Int(count) {
            let property = properties[index]
            let name = String(cString: property_getName(property))
            print("property=\(name) encoding=\(property_getAttributes(property).map { String(cString: $0) } ?? "?")")
        }
    }
    if let methods = class_copyMethodList(cls, &count) {
        defer { free(methods) }
        for index in 0..<Int(count) {
            let method = methods[index]
            let name = NSStringFromSelector(method_getName(method))
            let encoding = method_getTypeEncoding(method).map { String(cString: $0) } ?? "?"
            var image = Dl_info()
            let address = unsafeBitCast(method_getImplementation(method), to: UnsafeRawPointer.self)
            let owner = dladdr(address, &image) != 0 ? image.dli_fname.map { String(cString: $0) } : nil
            print("method=\(name) encoding=\(encoding) image=\(owner ?? "?")")
        }
    }
}

// Class metadata only. This path makes no calls to private constructors or factories.
let devices = MTLCopyAllDevices()
for device in devices {
    print("Metal device=\(device.name) registry=\(String(device.registryID, radix: 16))")
}
for name in ["MTLArchitecture", "MTLTargetDeviceArchitecture"] {
    guard let type = NSClassFromString(name) else {
        print("class=\(name) unavailable")
        continue
    }
    print("class=\(name) superclass=\(class_getSuperclass(type).map(NSStringFromClass) ?? "?")")
    members(type)
    if let meta = object_getClass(type) {
        print("metaclass=\(name)")
        members(meta)
    }
}
