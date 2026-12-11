// SPDX-License-Identifier: BSD-3-Clause
// Activation host. This app never modifies PCI ownership or system protections.
#import <AppKit/AppKit.h>
#import <Security/Security.h>
#import <SystemExtensions/SystemExtensions.h>
#import "BundleIdentifiers.h"

static NSString *const kDriverIdentifier = @IMB_DRIVER_BUNDLE_ID;

static NSDictionary *ValidatedSigningInfo(NSURL *url, NSString **reason) {
    SecStaticCodeRef code = NULL;
    OSStatus result = SecStaticCodeCreateWithPath((__bridge CFURLRef)url,
                                                 kSecCSDefaultFlags, &code);
    if (result == errSecSuccess) {
        result = SecStaticCodeCheckValidity(code,
            kSecCSStrictValidate | kSecCSCheckAllArchitectures, NULL);
    }
    CFDictionaryRef information = NULL;
    if (result == errSecSuccess) {
        result = SecCodeCopySigningInformation(code, kSecCSSigningInformation,
                                               &information);
    }
    if (code) CFRelease(code);
    if (result != errSecSuccess || !information) {
        *reason = [NSString stringWithFormat:
            @"A valid signature is required (Security status %d). SDK-only builds cannot be activated.",
            (int)result];
        if (information) CFRelease(information);
        return nil;
    }
    NSDictionary *dictionary = CFBridgingRelease(information);
    NSString *team = dictionary[(__bridge NSString *)kSecCodeInfoTeamIdentifier];
    if (![team isKindOfClass:NSString.class] || team.length == 0) {
        *reason = @"An Apple-issued signing identity and provisioning profiles are required. Ad hoc signatures are insufficient.";
        return nil;
    }
    return dictionary;
}

static BOOL HasProvisioningProfile(NSURL *bundleURL) {
    // Xcode uses a shallow bundle for DriverKit and Contents/ for macOS apps.
    // Accept either documented bundle layout; the OS validates the profile.
    for (NSString *relative in @[@"embedded.provisionprofile",
                                 @"Contents/embedded.provisionprofile"]) {
        NSURL *candidate = [bundleURL URLByAppendingPathComponent:relative];
        NSDictionary *attributes = [NSFileManager.defaultManager
            attributesOfItemAtPath:candidate.path error:NULL];
        if ([attributes[NSFileType] isEqual:NSFileTypeRegular] &&
            [attributes[NSFileSize] unsignedLongLongValue] > 0) return YES;
    }
    return NO;
}

@interface IntelMediaBridgeHost : NSObject <NSApplicationDelegate, OSSystemExtensionRequestDelegate>
@property(nonatomic, strong) NSWindow *window;
@property(nonatomic, strong) NSTextField *status;
@property(nonatomic, strong) NSButton *activateButton;
@property(nonatomic, strong) NSButton *deactivateButton;
@property(nonatomic, strong) OSSystemExtensionRequest *pending;
@end

@implementation IntelMediaBridgeHost

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 650, 330)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                  NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title = @"IntelMediaBridge";
    [self.window center];

    NSTextField *title = [NSTextField labelWithString:@"IntelMediaBridge — development components"];
    title.font = [NSFont boldSystemFontOfSize:19];
    title.frame = NSMakeRect(24, 270, 600, 30);
    [self.window.contentView addSubview:title];

    NSTextField *description = [NSTextField wrappingLabelWithString:
        @"The DriverKit service validates media requests and manages isolated sessions. "
         "Native VP9 decoding requires hardware support already provided by macOS and separate validation. Installing this extension alone does not add VP9 or AV1 support."];
    description.frame = NSMakeRect(24, 174, 600, 85);
    [self.window.contentView addSubview:description];

    self.status = [NSTextField wrappingLabelWithString:
        @"Activation requires an Apple-authorized DriverKit profile, correctly signed host and driver, and user approval in System Settings. Unsigned CI artifacts are SDK-only."];
    self.status.frame = NSMakeRect(24, 78, 600, 82);
    [self.window.contentView addSubview:self.status];

    self.activateButton = [NSButton buttonWithTitle:@"Activate signed extension"
        target:self action:@selector(activate:)];
    self.activateButton.frame = NSMakeRect(24, 25, 235, 34);
    [self.window.contentView addSubview:self.activateButton];
    self.deactivateButton = [NSButton buttonWithTitle:@"Deactivate extension"
        target:self action:@selector(deactivate:)];
    self.deactivateButton.frame = NSMakeRect(277, 25, 210, 34);
    [self.window.contentView addSubview:self.deactivateButton];

    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

- (void)setRequestPending:(BOOL)pending {
    self.activateButton.enabled = !pending;
    self.deactivateButton.enabled = !pending;
}

- (BOOL)validateHost:(NSDictionary **)hostInformation reason:(NSString **)reason {
    NSURL *hostURL = NSBundle.mainBundle.bundleURL;
    NSDictionary *host = ValidatedSigningInfo(hostURL, reason);
    if (!host) return NO;
    NSDictionary *entitlements = host[(__bridge NSString *)kSecCodeInfoEntitlementsDict];
    if (![entitlements[@"com.apple.developer.system-extension.install"] isEqual:@YES]) {
        *reason = @"The host signature lacks the System Extension installation entitlement.";
        return NO;
    }
    if (!HasProvisioningProfile(hostURL)) {
        *reason = @"The host has no embedded Apple provisioning profile.";
        return NO;
    }
    if (hostInformation) *hostInformation = host;
    return YES;
}

- (void)activate:(id)sender {
    (void)sender;
    if (self.pending) return;
    NSString *reason = nil;
    NSDictionary *host = nil;
    if (![self validateHost:&host reason:&reason]) {
        self.status.stringValue = reason;
        return;
    }
    NSURL *driverURL = [NSBundle.mainBundle.bundleURL URLByAppendingPathComponent:
        [@"Contents/Library/SystemExtensions/" stringByAppendingString:
            [kDriverIdentifier stringByAppendingString:@".dext"]]];
    NSDictionary *driver = ValidatedSigningInfo(driverURL, &reason);
    if (!driver) {
        self.status.stringValue = reason;
        return;
    }
    NSString *hostTeam = host[(__bridge NSString *)kSecCodeInfoTeamIdentifier];
    NSString *driverTeam = driver[(__bridge NSString *)kSecCodeInfoTeamIdentifier];
    NSDictionary *entitlements = driver[(__bridge NSString *)kSecCodeInfoEntitlementsDict];
    NSString *driverID = driver[(__bridge NSString *)kSecCodeInfoIdentifier];
    if (![hostTeam isEqual:driverTeam] || ![driverID isEqual:kDriverIdentifier] ||
        ![entitlements[@"com.apple.developer.driverkit"] isEqual:@YES] ||
        !HasProvisioningProfile(driverURL)) {
        self.status.stringValue = @"Host/driver identity, DriverKit entitlement or embedded profile is missing or inconsistent. Build and sign with the authorized team profiles.";
        return;
    }
    self.pending = [OSSystemExtensionRequest
        activationRequestForExtension:kDriverIdentifier queue:dispatch_get_main_queue()];
    self.pending.delegate = self;
    self.status.stringValue = @"Activation submitted. macOS will validate authorization and may request approval in System Settings.";
    [self setRequestPending:YES];
    [OSSystemExtensionManager.sharedManager submitRequest:self.pending];
}

- (void)deactivate:(id)sender {
    (void)sender;
    if (self.pending) return;
    NSString *reason = nil;
    if (![self validateHost:NULL reason:&reason]) {
        self.status.stringValue = reason;
        return;
    }
    self.pending = [OSSystemExtensionRequest
        deactivationRequestForExtension:kDriverIdentifier queue:dispatch_get_main_queue()];
    self.pending.delegate = self;
    self.status.stringValue = @"Deactivation submitted. The system will close the extension through its normal lifecycle.";
    [self setRequestPending:YES];
    [OSSystemExtensionManager.sharedManager submitRequest:self.pending];
}

- (void)requestNeedsUserApproval:(OSSystemExtensionRequest *)request {
    (void)request;
    self.status.stringValue = @"Approve IntelMediaBridge in System Settings if you intend to install these development components. Hardware decoding has not been qualified on the target.";
}

- (OSSystemExtensionReplacementAction)request:(OSSystemExtensionRequest *)request
    actionForReplacingExtension:(OSSystemExtensionProperties *)existing
    withExtension:(OSSystemExtensionProperties *)replacement {
    (void)request;
    // A newer version may replace this product; never silently downgrade it.
    if (![existing.bundleIdentifier isEqual:kDriverIdentifier] ||
        ![replacement.bundleIdentifier isEqual:kDriverIdentifier])
        return OSSystemExtensionReplacementActionCancel;
    NSComparisonResult order = [replacement.bundleVersion compare:existing.bundleVersion
                                                         options:NSNumericSearch];
    return order == NSOrderedDescending ? OSSystemExtensionReplacementActionReplace
                                       : OSSystemExtensionReplacementActionCancel;
}

- (void)request:(OSSystemExtensionRequest *)request
    didFinishWithResult:(OSSystemExtensionRequestResult)result {
    (void)request;
    self.status.stringValue = result == OSSystemExtensionRequestWillCompleteAfterReboot
        ? @"The request will complete after restart. No decoding capability has been qualified."
        : @"The system extension request completed. This confirms lifecycle management only; native codec support and hardware execution require separate validation.";
    self.pending = nil;
    [self setRequestPending:NO];
}

- (void)request:(OSSystemExtensionRequest *)request didFailWithError:(NSError *)error {
    (void)request;
    self.status.stringValue = [NSString stringWithFormat:@"System extension request failed: %@ (%@ %ld).",
        error.localizedDescription, error.domain, (long)error.code];
    self.pending = nil;
    [self setRequestPending:NO];
}
@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *application = NSApplication.sharedApplication;
        static IntelMediaBridgeHost *delegate;
        delegate = [[IntelMediaBridgeHost alloc] init];
        application.delegate = delegate;
        [application setActivationPolicy:NSApplicationActivationPolicyRegular];
        [application run];
    }
    return 0;
}
