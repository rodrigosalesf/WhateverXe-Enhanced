#ifndef KERN_DISPLAY13_COLOR_HPP
#define KERN_DISPLAY13_COLOR_HPP
#include <stdint.h>
namespace Display13Color {
// Exact donor DisplayPath::init stores these registers using pipe << 11.
// Pipe identity is independent of framebuffer and physical DDI indices.
constexpr uint32_t postIndex(unsigned pipe) {return pipe<3 ? 0x4A400+0x800*pipe : 0;}
constexpr uint32_t preIndex(unsigned pipe) {return pipe<3 ? 0x4A484+0x800*pipe : 0;}
inline bool registerPair(unsigned pipe,uint32_t index,uint32_t data,bool pre) {
    const auto expected=pre ? preIndex(pipe) : postIndex(pipe);
    return expected && index==expected && data==expected+4;
}
// Only qualified register pairs can have an upload slot. Reject gaps before
// any thread lookup or locked slot-owner read. The caller still checks the
// actual slot, thread, access object and endpoint exactly as before.
constexpr bool indexDataRegister(uint64_t reg,uint32_t base) {
    return reg>=base && reg<=uint64_t(base)+0x1004 && ((reg-base)&0x7fb)==0;
}
constexpr bool preGammaRegister(uint64_t reg) {return indexDataRegister(reg,preIndex(0));}
constexpr bool postGammaRegister(uint64_t reg) {return indexDataRegister(reg,postIndex(0));}
constexpr bool gammaEndpointRegister(uint64_t reg) {
    if(reg<postIndex(0)+0x20 || reg>postIndex(2)+0x38)return false;
    const auto off=(reg-postIndex(0))&0x7ff;
    return !(off&3) && ((off>=0x20 && off<=0x28) || (off>=0x30 && off<=0x38));
}
// The synchronous upload owner is claimed by CAS and retired by the
// existing native wrapper. A read-only identity check need not dirty the
// shared cache line with a locked add-zero. Retain seq_cst ordering.
inline bool ownsUpload(const volatile uintptr_t &owner,uintptr_t thread) {
    return thread && __atomic_load_n(&owner,__ATOMIC_SEQ_CST)==thread;
}
// Only expose words initialized by this upload; an incomplete upload
// must not publish residue from an earlier use of the same CPU slot.
template<unsigned N> inline uint32_t receiptWord(const uint32_t (&words)[N],uint32_t count,unsigned index) {
    return index<N && index<count ? words[index] : 0;
}
inline unsigned maxChannel(uint32_t index,uint64_t reg) {
    // EXT and EXT2 each have three aligned channel endpoints. Do not admit
    // gaps or another pipe's palette/endpoint registers.
    if(reg<index)return 6;
    const auto offset=reg-index;
    if(offset&3)return 6;
    if(offset>=0x20 && offset<=0x28)return static_cast<unsigned>((offset-0x20)/4);
    if(offset>=0x30 && offset<=0x38)return 3+static_cast<unsigned>((offset-0x30)/4);
    return 6;
}
// Read-only observation banks, independently derived in native Path::init:
// CSC pipe<<8, indexed palette pipe<<11, plane/transcoder pipe<<12.
inline uint32_t observationRegister(unsigned pipe,uint32_t reg) {
    if(pipe>=3 || (reg&3) || reg==0x4A404 || reg==0x4A488)return 0;
    const auto bank=(reg>=0x49000 && reg<0x49100) ? 0x100*pipe :
        (reg>=0x4A400 && reg<0x4A800) ? 0x800*pipe : 0x1000*pipe;
    return reg+bank;
}
// Display12 has 33 uniform knots [0,1] plus two extended-range knots.
// Display13 has 129 uniform knots plus the SAME two extended-range knots.
// Linear subdivision preserves the donor curve instead of replacing it with
// identity or disabling pre-CSC gamma. Preserve full 3.16 values and endpoints.
// Convert endpoints only for a complete, single-table, value-verified upload.
inline bool gammaEndpointEligible(unsigned channel,bool userGamma,bool tableReady,
                                 uint32_t tableCalls,uint32_t dataWrites,uint32_t verifiedWrites,
                                 uint32_t nested,uint32_t mismatches,uint32_t overflow) {
    return channel<6 && userGamma && tableReady && tableCalls==1 &&
        dataWrites==1024 && verifiedWrites==1024 && !nested && !mismatches && !overflow;
}
constexpr uint32_t gamma10MaxToU16(uint32_t value) {
    return value<=1023 ? static_cast<uint32_t>((uint64_t(value)*65536+511)/1023) : UINT32_MAX;
}
struct PreGammaStream {
    uint32_t inputs {},outputs {},previous {};
    template<typename Emit> bool push(uint32_t value,Emit emit) {
        if(inputs>=35)return false;
        if(!inputs || inputs>=33) {emit(value);++outputs;}
        else for(unsigned k=1;k<=4;++k) {
            emit(static_cast<uint32_t>((uint64_t(previous)*(4-k)+uint64_t(value)*k+2)/4));
            ++outputs;
        }
        previous=value;++inputs;return true;
    }
    bool complete() const {return inputs==35 && outputs==131;}
};
}
#endif
