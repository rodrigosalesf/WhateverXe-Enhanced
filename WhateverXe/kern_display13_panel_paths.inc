// Install only for an optional panel. Keep the two-path and joined
// admission calls, the global path count and getBuiltInPort unchanged.
bool XE::processDisplay13PanelPaths(KernelPatcher &patcher,size_t index,mach_vm_address_t address,size_t size) {
    display13PanelPathsReady=false;
    const auto unavailable=[&]() {
        display13Selection.externalOnly(adlnOutputWiring);
        return false;
    };
    auto external=adlnOutputWiring;
    if(!display13Selection.externalOnly(external) || display13DPImage!=address || !tglPathPoolLock)
        return unavailable();
    const auto resolve=[&](const char *name) {
        const auto fn=patcher.solveSymbol<mach_vm_address_t>(index,name,address,size);
        patcher.clearError();return fn;
    };
    const char *probe="__ZN21AppleIntelFramebuffer15connectionProbeEv";
    const uint8_t entry[]={0x55,0x48,0x89,0xe5,0x41,0x56,0x53};
    if(size<=0x917D4 || resolve(probe)!=address+0x2DDF0 ||
       memcmp(reinterpret_cast<void *>(address+0x2DDF0),entry,sizeof(entry)) ||
       resolve("__ZN31AppleIntelFramebufferController28testResourceConfigurationSetEP30AGDCResourceConfigurationSet_tS1_")!=address+0x6B7DC ||
       resolve("__ZN21AppleIntelDisplayPath16getFreePathCountEv")!=address+0x91672 ||
       resolve("__ZN21AppleIntelDisplayPath13getPathByPipeEj")!=address+0x917C4)return unavailable();
    FramebufferTrainingNative::SinglePathCalls calls;
    if(!calls.prepare(address,reinterpret_cast<uintptr_t>(display13HasSinglePath)))return unavailable();
    for(const auto &call:calls.sites) {
        patcher.routeBlock(address+call.offset,call.bytes,sizeof(call.bytes));
        const bool ok=patcher.getError()==KernelPatcher::Error::NoError &&
            !memcmp(reinterpret_cast<void *>(address+call.offset),call.bytes,sizeof(call.bytes));
        patcher.clearError();if(!ok)return unavailable();
    }
    KernelPatcher::RouteRequest lid(probe,wrapDisplay13LidProbe,orgDisplay13LidProbe);
    const bool ready=patcher.routeMultipleShort(index,&lid,1,address,size);
    patcher.clearError();
    display13PanelPathsReady=ready && orgDisplay13LidProbe;
    return display13PanelPathsReady || unavailable();
}

// The donor uses only zero/nonzero at these single-path call sites.
// Predict eligibility under the same pool lock as allocation, without
// reserving a path or changing the number of joinable paths.
uint32_t XE::display13HasSinglePath() {
    auto s=callbackXE;
    // A partial installation may already have redirected either call site.
    // Until every route is installed, preserve the native count exactly.
    if(!s->display13PanelPathsReady)
        return reinterpret_cast<uint32_t (*)()>(s->display13DPImage+0x91672)();
    IORecursiveLockLock(s->tglPathPoolLock);
    auto count=reinterpret_cast<uint32_t (*)()>(s->display13DPImage+0x91672)();
    if(!count && display13CanReusePipeA())count=1;
    IORecursiveLockUnlock(s->tglPathPoolLock);
    return count;
}
