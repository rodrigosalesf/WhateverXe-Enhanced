// SPDX-License-Identifier: BSD-2-Clause
// Independent E7.1-B stage-zero PCI observer. No i915/DRM code is linked.
// The read-only sysctl performs a bounded snapshot, never an ownership claim.
namespace wex {
constexpr bool target(unsigned count, unsigned vendor, unsigned device, unsigned cls, unsigned sub) {
    return count == 1 && vendor == 0x8086 && device == 0x46a3 &&
           cls == 3 && (sub == 0 || sub == 0x80);
}
constexpr bool snapshot_ok(bool complete, unsigned count, unsigned vendor, unsigned device,
                           unsigned cls, unsigned sub) {
    return complete && target(count, vendor, device, cls, sub);
}
}
#if defined(WEX_E7B_HOST_TEST)
static_assert(wex::snapshot_ok(true,1,0x8086,0x46a3,3,0));
static_assert(wex::snapshot_ok(true,1,0x8086,0x46a3,3,0x80));
static_assert(!wex::snapshot_ok(false,1,0x8086,0x46a3,3,0));
static_assert(!wex::snapshot_ok(true,0,0x8086,0x46a3,3,0));
static_assert(!wex::snapshot_ok(true,2,0x8086,0x46a3,3,0));
static_assert(!wex::snapshot_ok(true,1,0x8086,0x46a6,3,0));
static_assert(!wex::snapshot_ok(true,1,0x10de,0x46a3,3,0));
static_assert(!wex::snapshot_ok(true,1,0x8086,0x46a3,2,0));
static_assert(!wex::snapshot_ok(true,1,0x8086,0x46a3,3,1));
int main() { return 0; }
#else
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <mach/kmod.h>
#include <sys/errno.h>
#include <sys/sysctl.h>
#include <string.h>

class WEXE7BPassive : public IOService {
    OSDeclareDefaultStructors(WEXE7BPassive)
};
OSDefineMetaClassAndStructors(WEXE7BPassive, IOService)

static int snapshot(struct sysctl_oid *, void *, int, struct sysctl_req *req)
{
    if (req->newptr)
        return EPERM;
    OSDictionary *match = IOService::serviceMatching("IOPCIDevice");
    OSIterator *it = match ? IOService::getMatchingServices(match) : nullptr;
    OSSafeReleaseNULL(match);
    unsigned count=0, vendor=0, device=0, cls=0, sub=0, clients=0, scanned=0;
    bool complete = it != nullptr;
    if (it) {
        while (OSObject *o = it->getNextObject()) {
            if (++scanned > 256) { complete = false; break; }
            IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, o);
            if (!pci) { complete = false; break; }
            const unsigned v = pci->configRead16(kIOPCIConfigVendorID);
            const unsigned c = pci->configRead8(kIOPCIConfigClassCode + 2);
            if (v == 0xffff || c == 0xff) { complete = false; continue; }
            if (v != 0x8086 || c != 3)
                continue;
            ++count;
            vendor=v; cls=c;
            device=pci->configRead16(kIOPCIConfigDeviceID);
            sub=pci->configRead8(kIOPCIConfigClassCode + 1);
            if (device == 0xffff || sub == 0xff) complete = false;
            OSIterator *children = pci->getClientIterator();
            if (!children) { complete = false; continue; }
            while (children->getNextObject()) {
                if (++clients > 256) { complete = false; break; }
            }
            children->release();
        }
        it->release();
    }
    char out[320];
    const bool ok = wex::snapshot_ok(complete,count,vendor,device,cls,sub);
    const int n = snprintf(out, sizeof(out),
        "schema=1 passive_only=1 complete=%u match=%u count=%u vendor=%04x device=%04x class=%02x subclass=%02x clients=%u ownership_authorized=0 stage=0",
        unsigned(complete),unsigned(ok),count,vendor,device,cls,sub,clients);
    if (n < 0 || size_t(n) >= sizeof(out))
        return EIO;
    return SYSCTL_OUT(req, out, size_t(n) + 1);
}
SYSCTL_PROC(_debug, OID_AUTO, wex_e7b_passive, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED,
            nullptr, 0, snapshot, "A", "Read-only E7.1-B PCI observation");
extern "C" {
kern_return_t _start(kmod_info_t *, void *);
kern_return_t _stop(kmod_info_t *, void *);
KMOD_EXPLICIT_DECL(org.whateverxe.E7BPassive, "0.1.0", _start, _stop)
kern_return_t _start(kmod_info_t *, void *) {
    sysctl_register_oid(&sysctl__debug_wex_e7b_passive);
    return KERN_SUCCESS;
}
// The test boot ends by reboot, not by unload; no live teardown claim.
kern_return_t _stop(kmod_info_t *, void *) { return KERN_FAILURE; }
}
#endif
