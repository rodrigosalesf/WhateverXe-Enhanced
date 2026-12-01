// Read-only Objective-C method ownership, not private selector invocation.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <objc/runtime.h>
#import <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static NSString *safe(const char *s) {
    return s ? ([NSString stringWithUTF8String:s] ?: @"<invalid-utf8>") : @"";
}
static NSDictionary *observe(Class start, SEL target) {
    NSMutableArray *hierarchy = [NSMutableArray array];
    NSMutableArray *matches = [NSMutableArray array];
    NSMutableArray *declarations = [NSMutableArray array];
    BOOL truncated = NO;
    Class cls = start;
    for (unsigned depth = 0; cls && depth < 64; ++depth, cls = class_getSuperclass(cls)) {
        NSString *owner = safe(class_getName(cls));
        [hierarchy addObject:owner];
        unsigned int count = 0;
        Method *methods = class_copyMethodList(cls, &count);
        if (count > 65536) truncated = YES;
        for (unsigned int i = 0; methods && i < count && i < 65536; ++i) {
            Method m = methods[i];
            if (!sel_isEqual(method_getName(m), target)) continue;
            IMP imp = method_getImplementation(m);
            Dl_info info = {0};
            NSString *image = @"";
            if (imp && dladdr((const void *)imp, &info) && info.dli_fname)
                image = safe(info.dli_fname).lastPathComponent;
            [matches addObject:@{@"owner":owner, @"depth":@(depth),
                @"encoding":safe(method_getTypeEncoding(m)), @"image_basename":image,
                @"implementation_present":@(imp != NULL)}];
        }
        free(methods);
        unsigned int np = 0;
        Protocol *__unsafe_unretained *protocols = class_copyProtocolList(cls, &np);
        if (np > 1024) truncated = YES;
        for (unsigned int i = 0; protocols && i < np && i < 1024; ++i) {
            for (int required = 0; required <= 1; ++required) {
                struct objc_method_description d =
                    protocol_getMethodDescription(protocols[i], target, required != 0, YES);
                if (d.name)
                    [declarations addObject:@{@"adopting_class":owner,
                        @"protocol":safe(protocol_getName(protocols[i])),
                        @"required":@(required != 0), @"encoding":safe(d.types)}];
            }
        }
        free(protocols);
    }
    if (cls) truncated = YES;
    return @{@"selector":NSStringFromSelector(target), @"hierarchy":hierarchy,
        @"registered_methods":matches, @"protocol_observations":declarations,
        @"truncated":@(truncated),
        @"interpretation":@"metadata-only; no private call, return value or capability proof"};
}

@protocol WEXDeclaration <NSObject>
@optional
- (id)wexDeclarationOnly;
@end
@interface WEXBase : NSObject
- (id)wexArchitecture;
@end
@implementation WEXBase
- (id)wexArchitecture { return nil; }
@end
@interface WEXChild : WEXBase <WEXDeclaration>
@end
@implementation WEXChild
@end
@interface WEXOverride : WEXChild
@end
@implementation WEXOverride
- (id)wexArchitecture { return nil; }
@end

static BOOL selfTest(void) {
    NSDictionary *base = observe(WEXBase.class, @selector(wexArchitecture));
    NSDictionary *child = observe(WEXChild.class, @selector(wexArchitecture));
    NSDictionary *override = observe(WEXOverride.class, @selector(wexArchitecture));
    NSDictionary *decl = observe(WEXChild.class, @selector(wexDeclarationOnly));
    NSDictionary *missing = observe(WEXChild.class, sel_registerName("wexMissingSelector"));
    NSArray *b = base[@"registered_methods"], *c = child[@"registered_methods"];
    NSArray *o = override[@"registered_methods"];
    return b.count == 1 && [b[0][@"depth"] isEqual:@0] &&
           c.count == 1 && [c[0][@"depth"] isEqual:@1] &&
           [c[0][@"owner"] isEqual:@"WEXBase"] &&
           o.count == 2 && [o[0][@"owner"] isEqual:@"WEXOverride"] &&
           [decl[@"registered_methods"] count] == 0 &&
           [decl[@"protocol_observations"] count] == 1 &&
           [missing[@"registered_methods"] count] == 0 &&
           [missing[@"protocol_observations"] count] == 0;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        if (argc == 2 && strcmp(argv[1], "--self-test") == 0) {
            if (!selfTest()) return 1;
            puts("PASS direct, inherited, overridden, protocol-only and absent selectors");
            return 0;
        }
        if (argc != 3 || strcmp(argv[1], "--registry-id") != 0) return 2;
        NSString *input = safe(argv[2]);
        if (input.length == 0 || input.length > 20) return 2;
        uint64_t idValue = 0;
        for (NSUInteger i = 0; i < input.length; ++i) {
            unichar c = [input characterAtIndex:i];
            if (c < '0' || c > '9' || idValue > (UINT64_MAX - (c - '0')) / 10) return 2;
            idValue = idValue * 10 + (c - '0');
        }
        if (!idValue) return 2;
        id<MTLDevice> found = nil;
        for (id<MTLDevice> dev in MTLCopyAllDevices()) {
            if (dev.registryID != idValue) continue;
            if (found) return 3;
            found = dev;
        }
        if (!found) return 3;
        NSMutableArray *rows = [NSMutableArray array];
        for (NSString *name in @[@"targetDeviceArchitecture", @"targetDeviceInfo",
                                  @"architecture", @"newBinaryArchiveWithDescriptor:error:"]) {
            [rows addObject:observe(object_getClass(found), NSSelectorFromString(name))];
        }
        NSDictionary *receipt = @{@"schema":@1, @"registry_id":input,
            @"device_name":found.name ?: @"", @"gpu_submission":@NO,
            @"private_invocation":@NO, @"observations":rows,
            @"os":NSProcessInfo.processInfo.operatingSystemVersionString};
        NSError *error = nil;
        NSData *json = [NSJSONSerialization dataWithJSONObject:receipt options:NSJSONWritingPrettyPrinted error:&error];
        if (!json) return 1;
        fwrite(json.bytes, 1, json.length, stdout);
        puts("");
        return 0;
    }
}
