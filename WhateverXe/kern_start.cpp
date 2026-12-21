//
//  kern_start.cpp
//  WhateverXe
//
//  Copyright © 2017 vit9696. All rights reserved.
//

#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
#include <Headers/kern_util.hpp>

#include "kern_host.hpp"
#include "kern_graphics_activation.hpp"
#include "kern_wxge_surface_pitch_receipt.hpp"

#ifndef WEX_GIT_REVISION
#define WEX_GIT_REVISION ""
#endif

void WXGESurfacePitch::publish(bool requested, State state, uint32_t physicalPCI) {
#ifdef DEBUG
    constexpr auto configuration = Configuration::Debug;
#else
    constexpr auto configuration = Configuration::Release;
#endif
    auto receipt = encode(requested, state, physicalPCI, configuration, WEX_GIT_REVISION);
    if (auto *root = IORegistryEntry::getRegistryRoot())
        root->setProperty(Property, receipt.bytes, sizeof(receipt.bytes));
}

static XeHost host;

static const char *bootargOff[] {
	"-wexoff"
};

static const char *bootargDebug[] {
	"-wexdbg"
};

static const char *bootargBeta[] {
	"-wexbeta"
};

PluginConfiguration ADDPR(config) {
	xStringify(PRODUCT_NAME),
	parseModuleVersion(xStringify(MODULE_VERSION)),
	LiluAPI::AllowNormal | LiluAPI::AllowInstallerRecovery | LiluAPI::AllowSafeMode,
	bootargOff,
	arrsize(bootargOff),
	bootargDebug,
	arrsize(bootargDebug),
	bootargBeta,
	arrsize(bootargBeta),
	KernelVersion::BigSur,
	KernelVersion::Tahoe,
	[]() {
		const bool pitchRequested = checkKernelArgument("-wex-h264-pitch-fix");
		WXGESurfacePitch::publish(pitchRequested, WXGESurfacePitch::bootState(pitchRequested), 0);
		host.init();
		WEXGraphicsActivation::publish();
	}
};

// Match Xcode's kext lifecycle. The kernel runs C++ initializers; libkmod
// forwards the start/stop callbacks through _realmain and _antimain.
extern "C" {
extern kern_return_t _start(kmod_info_t *, void *);
extern kern_return_t _stop(kmod_info_t *, void *);
extern kern_return_t WhateverXe_kern_start(kmod_info_t *, void *);
extern kern_return_t WhateverXe_kern_stop(kmod_info_t *, void *);
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(org.b00t0x.WhateverXe, "0.2.0", _start, _stop)
__attribute__((visibility("hidden"))) kmod_start_func_t *_realmain = WhateverXe_kern_start;
__attribute__((visibility("hidden"))) kmod_stop_func_t *_antimain = WhateverXe_kern_stop;
__attribute__((visibility("hidden"))) int _kext_apple_cc = __APPLE_CC__;
}
