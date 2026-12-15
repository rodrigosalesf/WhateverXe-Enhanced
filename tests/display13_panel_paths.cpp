// Execute the production installer and single-path consumer directly.
// Synthetic call sites encode the independently pinned donor contract;
// Lilu writes/routes, native path count and the pool lock are modeled leaves.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "kern_display13_output_wiring.hpp"
#include "kern_framebuffer_training_native.hpp"

static void require(bool condition,const char *message) {
    if(!condition) {std::fprintf(stderr,"panel-path contract: %s\n",message);std::abort();}
}
using mach_vm_address_t=uintptr_t;
struct IOService {};
static unsigned locks{},unlocks{},countCalls{},reuseCalls{},freePaths{};
static bool canReuse{},locked{};
static void *pool=reinterpret_cast<void *>(1);
void IORecursiveLockLock(void *owner) {
    require(owner==pool && !locked,"pool lock owner");locked=true;++locks;
}
void IORecursiveLockUnlock(void *owner) {
    require(owner==pool && locked,"pool unlock owner");locked=false;++unlocks;
}
static uint32_t nativeCount() {++countCalls;return freePaths;}

struct KernelPatcher {
    enum class Error {NoError,Failed};
    struct RouteRequest {
        const char *name;uintptr_t &original;
        RouteRequest(const char *n,uint32_t (*)(IOService *),uintptr_t &o):name(n),original(o) {}
    };
    Error error=Error::NoError;
    unsigned solves{},badSymbol{},writes{},failedWrite{},missingWrite{},lidCalls{};
    bool failLid{},missingOriginal{},writeBeforeError{};
    unsigned partialWrite {}, foreignWrite {};
    bool reportPartial {}, alterLid {}, refuseRestore {};
    std::vector<uintptr_t> sites;
    template<class T> T solveSymbol(size_t,const char *name,uintptr_t base,size_t) {
        ++solves;
        if(solves==badSymbol)return 0;
        const auto offset=std::strcmp(name,"__ZN21AppleIntelFramebuffer15connectionProbeEv")==0 ? 0x2DDF0U :
            std::strcmp(name,"__ZN31AppleIntelFramebufferController28testResourceConfigurationSetEP30AGDCResourceConfigurationSet_tS1_")==0 ? 0x6B7DCU :
            std::strcmp(name,"__ZN21AppleIntelDisplayPath16getFreePathCountEv")==0 ? 0x91672U :
            std::strcmp(name,"__ZN21AppleIntelDisplayPath13getPathByPipeEj")==0 ? 0x917C4U : 0U;
        require(offset!=0,"unexpected symbol");return static_cast<T>(base+offset);
    }
    void clearError() {error=Error::NoError;}
    Error getError() const {return error;}
    void routeBlock(uintptr_t address,const uint8_t *bytes,size_t length) {
        ++writes;sites.push_back(address);
        require(length==5,"single call width");
        if (writes == partialWrite) {
            // A torn displacement may reach neither the native callee nor the wrapper.
            std::memcpy(reinterpret_cast<void *>(address), bytes, 3);
            if (reportPartial)
                error = Error::Failed;
            return;
        }
        if (writes == foreignWrite) {
            *reinterpret_cast<uint8_t *>(address) = 0xCC;
            error = Error::Failed;
            return;
        }
        if (refuseRestore && lidCalls) {
            error = Error::Failed;
            return;
        }
        if(writes!=missingWrite && (writes!=failedWrite || writeBeforeError))
            std::memcpy(reinterpret_cast<void *>(address),bytes,length);
        if(writes==failedWrite)error=Error::Failed;
    }
    bool routeMultipleShort(size_t,RouteRequest *route,unsigned count,uintptr_t base,size_t) {
        ++lidCalls;
        require(count==1 && writes==2,"lid route follows both call sites");
        require(std::strcmp(route->name,"__ZN21AppleIntelFramebuffer15connectionProbeEv")==0,"lid route owner");
        if(!missingOriginal)route->original=base+0x2DDF0;
        if (alterLid)
            *reinterpret_cast<uint8_t *>(base + 0x2DDF0) = 0xCC;
        if(failLid)error=Error::Failed;
        return !failLid;
    }
};

struct XE {
    bool display13PanelPathsReady{};
    bool display13SharedModePatchFaulted{};
    Display13BootSelection display13Selection;
    Display13OutputWiring adlnOutputWiring;
    uintptr_t display13DPImage{},orgDisplay13LidProbe{};
    void *tglPathPoolLock=pool;
    bool processDisplay13PanelPaths(KernelPatcher &,size_t,uintptr_t,size_t);
    static uint32_t display13HasSinglePath();
    static bool display13CanReusePipeA() {require(locked,"reuse under native pool lock");++reuseCalls;return canReuse;}
    static uint32_t wrapDisplay13LidProbe(IOService *) {return 0;}
} instance,*callbackXE=&instance;

#include "kern_display13_panel_paths.inc"

alignas(16) static uint8_t image[0x91800];
static constexpr unsigned offsets[]={0x6B97D,0x6B98F};
static void initialize() {
    instance=XE{};std::memset(image,0,sizeof(image));
    instance.display13DPImage=reinterpret_cast<uintptr_t>(image);
    instance.adlnOutputWiring.valid=true;
    instance.adlnOutputWiring.panel=1;
    instance.adlnOutputWiring.hdmi=2;
    instance.adlnOutputWiring.ddc[1]=2;
    instance.adlnOutputWiring.dp=8;
    instance.display13Selection.optionalPanel=1;
    instance.display13Selection.retained=1;
    const uint8_t entry[]={0x55,0x48,0x89,0xe5,0x41,0x56,0x53};
    std::memcpy(image+0x2DDF0,entry,sizeof(entry));
    for(auto offset:offsets) {
        image[offset]=0xe8;
        const int32_t relative=0x91672-offset-5;
        std::memcpy(image+offset+1,&relative,4);
        image[offset+5]=0x85;image[offset+6]=0xc0;image[offset+7]=0x74;
    }
    locks=unlocks=countCalls=reuseCalls=0;locked=false;
}
static void observeCount(bool ready) {
    // Native getFreePathCount is a host leaf at its verified relative address.
    const auto base=instance.display13DPImage;
    instance.display13DPImage=reinterpret_cast<uintptr_t>(nativeCount)-0x91672;
    for(unsigned count:{0U,1U,3U})for(bool reuse:{false,true}) {
        freePaths=count;canReuse=reuse;
        const auto calls=countCalls,before=reuseCalls;
        const auto expected=count ? count : (ready && reuse ? 1U : 0U);
        require(XE::display13HasSinglePath()==expected,"incomplete install changed native path count");
        require(countCalls==calls+1,"native count called exactly once");
        require(reuseCalls==before+unsigned(ready && !count),"incomplete install reached reuse policy");
        require(!locked && locks==unlocks,"balanced native pool lock");
    }
    instance.display13DPImage=base;
}

static void observeUnavailable(bool faulted) {
    require(!instance.display13PanelPathsReady &&
                instance.display13SharedModePatchFaulted == faulted,
            "failed installation readiness and shared fault");
    require(!instance.adlnOutputWiring.panel && instance.adlnOutputWiring.hdmi == 2 &&
                instance.adlnOutputWiring.dp == 8 &&
                instance.display13Selection.optionalPanel == 1 &&
                instance.display13Selection.retained == 1,
            "recovery preserves external routes and boot provenance");
    observeCount(false);
}

static void recoveryChecks() {
    // Readback must catch torn CALL operands. A clean rollback preserves the
    // pinned native calls, including their adjacent test and branch, before
    // the producer authorizes external-only startup. Lilu writes are modeled.
    unsigned cases = 0;
    for (unsigned site : {1U, 2U}) {
        for (bool reported : {false, true}) {
            initialize();
            uint8_t before[2][8];
            for (unsigned i = 0; i < 2; ++i)
                std::memcpy(before[i], image + offsets[i], sizeof(before[i]));
            KernelPatcher patcher;
            patcher.partialWrite = site;
            patcher.reportPartial = reported;
            require(!instance.processDisplay13PanelPaths(
                        patcher, 17, reinterpret_cast<uintptr_t>(image), sizeof(image)),
                    "partial CALL write cannot complete installation");
            require(!patcher.lidCalls, "partial CALL cannot reach lid installation");
            for (unsigned i = 0; i < 2; ++i)
                require(!std::memcmp(image + offsets[i], before[i], sizeof(before[i])),
                        "partial CALL rollback restores native target and neighbors");
            observeUnavailable(false);
            ++cases;
        }
    }

    // A damaged lid entry, failed restoration or a foreign instruction cannot
    // authorize shared startup. Exercise the real producer's sticky flag and
    // retry guard, separately from the transaction helper's prefix sweep.
    enum class Fault { LidEntry, Restore, Foreign };
    for (auto fault : {Fault::LidEntry, Fault::Restore, Fault::Foreign}) {
        initialize();
        uint8_t before[2][8], entry[7];
        for (unsigned i = 0; i < 2; ++i)
            std::memcpy(before[i], image + offsets[i], sizeof(before[i]));
        std::memcpy(entry, image + 0x2DDF0, sizeof(entry));
        KernelPatcher patcher;
        patcher.failLid = fault != Fault::Foreign;
        patcher.alterLid = fault == Fault::LidEntry;
        patcher.refuseRestore = fault == Fault::Restore;
        patcher.foreignWrite = fault == Fault::Foreign ? 2 : 0;
        require(!instance.processDisplay13PanelPaths(
                    patcher, 17, reinterpret_cast<uintptr_t>(image), sizeof(image)),
                "unrecovered installation cannot complete");
        observeUnavailable(true);
        if (fault == Fault::LidEntry) {
            require(image[0x2DDF0] == 0xCC, "failed lid entry remains untrusted");
            for (unsigned i = 0; i < 2; ++i)
                require(!std::memcmp(image + offsets[i], before[i], sizeof(before[i])),
                        "lid failure restores both native callers");
        } else if (fault == Fault::Restore) {
            require(patcher.writes <= 6, "failed restoration is bounded");
        } else {
            require(image[offsets[1]] == 0xCC, "rollback preserves foreign instruction");
            require(!std::memcmp(image + offsets[0], before[0], sizeof(before[0])),
                    "foreign caller does not prevent independent owned rollback");
        }

        // Make the modeled image and optional topology admissible again, while
        // retaining the fault. A missing sticky guard would now install routes.
        for (unsigned i = 0; i < 2; ++i)
            std::memcpy(image + offsets[i], before[i], sizeof(before[i]));
        std::memcpy(image + 0x2DDF0, entry, sizeof(entry));
        instance.adlnOutputWiring.panel = 1;
        KernelPatcher retry;
        require(!instance.processDisplay13PanelPaths(
                    retry, 17, reinterpret_cast<uintptr_t>(image), sizeof(image)),
                "shared fault blocks a fresh admissible retry");
        require(!retry.solves && !retry.writes && !retry.lidCalls,
                "sticky fault prevents all new installation operations");
        observeUnavailable(true);
        ++cases;
    }
    std::printf("PASS panel paths recovery: %u partial-write and sticky-fault cases\n", cases);
}

int main() {
    unsigned cases=0;
    for(unsigned failure=0;failure<17;++failure) {
        initialize();KernelPatcher patcher;
        if(failure>=1 && failure<=4)patcher.badSymbol=failure;
        if(failure==5)image[0x2DDF0]^=1;
        if(failure==6 || failure==7)image[offsets[failure-6]+1]^=1;
        if(failure==8 || failure==9)patcher.failedWrite=failure-7;
        if(failure==10 || failure==11) {patcher.failedWrite=failure-9;patcher.writeBeforeError=true;}
        if(failure==12 || failure==13)patcher.missingWrite=failure-11;
        if(failure==14)patcher.failLid=true;
        if(failure==15)patcher.missingOriginal=true;
        if(failure==16)instance.tglPathPoolLock=nullptr;
        const auto ready=instance.processDisplay13PanelPaths(patcher,17,reinterpret_cast<uintptr_t>(image),sizeof(image));
        require(ready==(failure==0),"installer result");
        require(instance.display13PanelPathsReady==ready,"readiness requires the complete install");
        require(instance.adlnOutputWiring.panel==unsigned(ready),"failed installer admitted optional panel");
        require(instance.adlnOutputWiring.hdmi==2 && instance.adlnOutputWiring.dp==8 &&
                instance.display13Selection.optionalPanel==1 && instance.display13Selection.retained==1,
                "failure changed external routes or boot provenance");
        if(ready)for(auto offset:offsets) {
            int32_t relative;std::memcpy(&relative,image+offset+1,4);
            require(image[offset]==0xe8 && reinterpret_cast<uintptr_t>(image)+offset+5+relative==
                    reinterpret_cast<uintptr_t>(XE::display13HasSinglePath),"redirected call target");
        }
        observeCount(ready);++cases;
    }
    // A retained boot panel is never removed by optional-panel failure.
    initialize();instance.display13Selection.optionalPanel=0;instance.display13Selection.retained=0;
    KernelPatcher untouched;
    require(!instance.processDisplay13PanelPaths(untouched,17,reinterpret_cast<uintptr_t>(image),sizeof(image)),"boot panel is not optional");
    require(instance.adlnOutputWiring.panel==1 && !untouched.writes && !untouched.lidCalls,"active boot panel changed");
    std::printf("PASS panel paths: %u installer cases, native pass-through, retained panel protection\n",cases);
    recoveryChecks();
}
