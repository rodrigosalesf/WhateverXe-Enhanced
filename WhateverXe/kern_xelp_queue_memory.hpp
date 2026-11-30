// Bounded, read-only qualification of the owned roundtrip probe's program.
#ifndef kern_xelp_queue_memory_hpp
#define kern_xelp_queue_memory_hpp
#include <stdint.h>
namespace XELPQueueMemory {
struct Program {uint64_t instruction {},surface {},dynamic {},bindless {},vertex {},bindings[2] {};};
// This is one admitted producer shape, not a general command decoder. Refuse
// a different layout before following any GPU address obtained from bytes.
inline bool program(const uint8_t *b,unsigned length,Program &p) {
 if(!b || length<2696)return false;
 auto d=[&](unsigned o)->uint32_t {return uint32_t(b[o])|(uint32_t(b[o+1])<<8)|(uint32_t(b[o+2])<<16)|(uint32_t(b[o+3])<<24);};
 auto address=[&](unsigned o)->uint64_t{return (uint64_t(d(o+4))<<32)|(d(o)&~4095U);};
 if(d(0x514)!=0x61010014 || d(0x61C)!=0x782A0000 || d(0x8F8)!=0x782A0000 ||
    d(0x674)!=0x78080003 || d(0x930)!=0x78080003 ||
    d(0x7A8)!=0x7B000008 || d(0x7B0)!=3 || d(0x7B8)!=1 ||
    d(0x950)!=0x7B000008 || d(0x958)!=3 || d(0x960)!=1 ||
    d(0x8DC)!=0 || d(0xA84)!=0x05000000)return false;
 Program candidate{};
 candidate.instruction=address(0x514+40);candidate.surface=address(0x514+16);
 candidate.dynamic=address(0x514+24);candidate.bindless=address(0x514+64);
 candidate.vertex=(uint64_t(d(0x680))<<32)|d(0x67C);
 candidate.bindings[0]=d(0x620);candidate.bindings[1]=d(0x8FC);
 if(!candidate.instruction || !candidate.surface || !candidate.dynamic || !candidate.bindless || (candidate.vertex&4095) ||
    !candidate.vertex || candidate.bindings[0]!=0x40 || candidate.bindings[1]!=0x60)return false;
 if(((uint64_t(d(0x93C))<<32)|d(0x938))!=candidate.vertex+0x60)return false;
 const uint64_t addresses[] {candidate.instruction,candidate.surface,candidate.dynamic,candidate.bindless,candidate.vertex};
 for(auto a:addresses)if(a>=0x800000000000ULL-0x8000)return false;
 // Publish addresses only after every producer-shape check succeeds.
 p=candidate;
 return true;
}
// Exact four producer surface states of the 2048x1024 RGBA8 probe. Preserve
// native order (upload source/dest, readback source/dest), not binding order.
inline bool surfaces(const uint8_t *b,unsigned length,uint64_t *gpu) {
 if(!b || !gpu || length<256)return false;
 uint64_t candidate[4] {};
 for(unsigned i=0;i<4;++i){const auto s=b+i*64;
  auto d=[&](unsigned o)->uint32_t{return uint32_t(s[o])|(uint32_t(s[o+1])<<8)|(uint32_t(s[o+2])<<16)|(uint32_t(s[o+3])<<24);};
  if(d(0)!=(i==0 || i==3?0x20094000U:0x20097000U) ||
     d(4)!=(i==0 || i==2?0xCA000000U:0x8A000000U) || d(8)!=0x03FF01FF ||
     d(12)!=0x1FFF || d(16) || d(20) || d(24) || d(28)!=0x09770000 ||
     d(40) || d(44) || d(48) || d(52) || d(56) || d(60))return false;
  candidate[i]=(uint64_t(d(36))<<32)|d(32);
  if(!candidate[i] || candidate[i]>=0x800000000000ULL-0x800000 || (candidate[i]&255))return false;
 }
 if(candidate[1]!=candidate[2])return false;
 for(unsigned i=0;i<4;++i)gpu[i]=candidate[i];
 return true;
}
}
#endif
