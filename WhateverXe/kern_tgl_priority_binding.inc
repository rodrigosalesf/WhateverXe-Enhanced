// Adapted from 91270/WhateverXe dddda827 (see tests/README.md).
#include "kern_tgl_priority_binding.hpp"
namespace {
TGLPriorityBinding::Targets tglPriorityBindingTargets {};
uint64_t tglPriorityRetained {};
void tglFinishPriorityBinding(void *context,unsigned requested) {
    if (TGLPriorityBinding::finish(context,requested,tglPriorityBindingTargets))
        __atomic_fetch_add(&tglPriorityRetained,1ULL,__ATOMIC_RELAXED);
}
bool installTGLPriorityBinding(KernelPatcher &patcher,size_t index,mach_vm_address_t address,size_t size) {
    using namespace TGLPriorityBinding;
    if (!known(reinterpret_cast<const uint8_t *>(address),size)) return false;
    const auto update=patcher.solveSymbol<mach_vm_address_t>(index,
        "__ZN17IGHardwareContext19updateSchedPriorityEh",address,size);
    const auto rebind=patcher.solveSymbol<mach_vm_address_t>(index,
        "__ZN12IGScheduler56rebindEP17IGHardwareContexth",address,size);
    const auto allocate=patcher.solveSymbol<mach_vm_address_t>(index,
        "__ZN12IGScheduler517getNextStampIndexE10IGHwCsTypeh",address,size);
    const auto unbind=patcher.solveSymbol<mach_vm_address_t>(index,
        "__ZN12IGScheduler56unbindEP17IGHardwareContext",address,size);
    const auto shared=patcher.solveSymbol<mach_vm_address_t>(index,
        "__ZN12IGScheduler523updateSharedPrivateDataEP17IGHardwareContext",address,size);
    const bool admitted=update==address+0x7cb10 && rebind==address+0x38a14 &&
        allocate==address+0x38112 && unbind==address+0x38b46 && shared==address+0x39602;
    patcher.clearError();
    uint8_t after[Size];
    if (!admitted || !makeTail(reinterpret_cast<uintptr_t>(tglFinishPriorityBinding),after)) return false;
    tglPriorityBindingTargets={rebind,allocate,shared};
    auto site=reinterpret_cast<uint8_t *>(address+Site);
    patcher.routeBlock(address+Site,after,sizeof(after));
    const bool ready=patcher.getError()==KernelPatcher::Error::NoError && !memcmp(site,after,sizeof(after));
    patcher.clearError();
    return ready;
}
}
