// Bounded receipts at existing native submission boundaries. No waiting.
#ifndef kern_tgl_submit_history_hpp
#define kern_tgl_submit_history_hpp
#include <stdint.h>
#include "kern_tgl_capture_scalar.hpp"
#include <string.h>
namespace TGLSubmitHistory {
// Only gates optional history. Never gate the submission or its barriers.
// Decide once per pair. A reset, startup or lack of observed CSB progress
// retains full capture. The independent pre-STOP snapshot bypasses this.
struct Sampling {
 uint64_t sequence {},generation {},completed {};
 bool capture(uint64_t epoch,uint64_t consumed) {
  const auto n=__atomic_fetch_add(&sequence,1ULL,__ATOMIC_RELAXED);
  const auto previousEpoch=__atomic_exchange_n(&generation,epoch,__ATOMIC_RELAXED);
  const auto previous=__atomic_exchange_n(&completed,consumed,__ATOMIC_RELAXED);
  return n<32 || previousEpoch!=epoch || consumed<=previous || (n&15U)==0;
 }
};
// All-ones MMIO is inaccessible, not an acknowledged render wake.
// A readable ACK alone is not an ownership or lifetime guarantee.
inline bool captureReadable(uint32_t ack) { return ack!=UINT32_MAX && (ack&2U); }
constexpr uint32_t Registers[] {0x2030,0x2034,0x2038,0x203c,0x2064,0x2068,
 0x2074,0x2078,0x2084,0x209c,0x2234,0x2238,0x2510,0x2514,0x21c4,0x21c8};
struct Record {
 // schema, begin/end ns, native submit ordinal, phase (before/after/pre-STOP),
 // owner, streamer, reset epoch, active bank, guard, read errors,
 // consumed CSBs, software CSB head, last CSB, render ACK, thread.
 uint64_t q[16];
 // Four native bank slots: item, context, descriptor, image, image TAIL,
 // image CMD_BUF_CCTL, retired stamp, CPU write index, force flag, context ID.
 uint64_t slots[4][10];
 uint32_t registers[16];
};
static_assert(sizeof(Record)==512,"submission history wire record");
template<unsigned Capacity=256,unsigned Early=64> struct History {
 static_assert(Capacity>0 && Early>0 && Capacity<=UINT32_MAX-Early,"bounded slot counts");
 static constexpr unsigned RecentCount=Capacity, EarlyCount=Early, SlotCount=Capacity+Early;
 struct Slot {uint32_t busy;uint64_t sequence;Record record;};
 Slot recent[Capacity]{},early[Early]{};
 uint64_t attempts{},drops{},frozenAt{};
 uint32_t frozen{};
 bool stopped() const {return __atomic_load_n(&frozen,__ATOMIC_ACQUIRE)!=0;}
 bool put(Slot &s,uint64_t sequence,const Record &r) {
  uint32_t free=0;
  if(!__atomic_compare_exchange_n(&s.busy,&free,1U,false,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return false;
  // A delayed writer can arrive after a newer attempt reused this slot.
  // Reject stale/duplicate sequence numbers while holding the same slot gate.
  const bool ok=!stopped() && sequence>s.sequence;
  if(ok) {s.record=r;s.sequence=sequence;}
  __atomic_store_n(&s.busy,0U,__ATOMIC_RELEASE);return ok;
 }
 void append(const Record &r) {
  if(stopped())return;
  const auto n=__atomic_fetch_add(&attempts,1ULL,__ATOMIC_RELAXED);
  if(!put(recent[n%Capacity],n+1,r))__atomic_fetch_add(&drops,1ULL,__ATOMIC_RELAXED);
  if(n<Early)put(early[n],n+1,r);
 }
 void freeze(uint64_t ns) {
  frozenAt=ns;__atomic_store_n(&frozen,1U,__ATOMIC_RELEASE);
 }
 // A busy slot is explicitly absent. Never race its writer or wait for it.
 static uint64_t copy(Slot &s,Record &out) {
  uint32_t free=0;
  if(!__atomic_compare_exchange_n(&s.busy,&free,1U,false,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return 0;
  const auto sequence=s.sequence;if(sequence)out=s.record;
  __atomic_store_n(&s.busy,0U,__ATOMIC_RELEASE);return sequence;
 }
 // Schema 1 exports early receipts first, then physical ring order.
 uint64_t copyPublished(unsigned index,Record &out) {
  if(index>=SlotCount)return 0;
  return copy(index<Early?early[index]:recent[index-Early],out);
 }
};
using TGLCapture::readScalar;
template<class Read>
void contextSlots(Record &r,Read readBytes) {
 auto field=[&](uint64_t p,unsigned off,uint64_t &v,unsigned n=8) {
  if(!readScalar(readBytes,p,off,v,n)) {++r.q[10];return false;}
  return true;
 };
 uint64_t owner=0,desc=0,engine=255;
 r.q[9]=1;
 if(!field(r.q[6],0x10,owner) || owner!=r.q[5] ||
    !field(r.q[6],0x28,desc) || !field(desc,0,engine,1) || engine ||
    !field(r.q[6],0x50,r.q[8],4) || r.q[8]>1)return;
 r.q[9]=2;
 for(unsigned i=0;i<4;++i) {
  auto s=r.slots[i];uint64_t buffer=0,length=0,ring=0,stamps=0,index=0,reg=0;
  if(!field(r.q[6],0x30+i*8,s[0]))continue;
  if(!s[0])continue;
  if(!field(s[0],0,s[1]) || !field(s[1],0x50,owner) || owner!=r.q[5] ||
     !field(s[1],0x6c,engine,1) || engine || !field(s[1],0x89,s[2]) || !(s[2]&1) ||
     !field(s[1],0x98,buffer) || !field(buffer,0x20,length) || length!=81920 ||
     !field(buffer,0x38,s[3]) || !field(s[3],0x101c,s[4],4) ||
     !field(s[3],0x12d8,reg,4) || reg!=0x2084 || !field(s[3],0x12dc,s[5],4) ||
     !field(s[1],0xb0,ring) || !field(ring,0x10,owner) || owner!=r.q[5] ||
     !field(ring,0x30,stamps) || !field(ring,0x38,index,4) || index>=64 ||
     !field(stamps,unsigned(index*64),s[6],4) || !field(ring,0x8a0,s[7],4) ||
     !field(s[1],0xc9,s[8],1) || !field(s[1],0x7c,s[9],4)) {++r.q[10];continue;}
 }
 r.q[9]=r.q[10]?3:0;
}
}
#endif
