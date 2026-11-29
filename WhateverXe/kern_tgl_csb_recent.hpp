// Enhanced RC3: bounded, value-only recent CSB admission receipts.
// Diagnostic synchronization only: a single non-spinning try-gate per engine.
// No assumption of SPSC, no waiting for an interrupted writer, no allocation.
#ifndef KERN_TGL_CSB_RECENT_HPP
#define KERN_TGL_CSB_RECENT_HPP
#include <stdint.h>
namespace TGLCSBRecent {
static_assert(__atomic_always_lock_free(sizeof(uint32_t),nullptr),"IRQ try gate must not use a library lock");
static_assert(__atomic_always_lock_free(sizeof(uint64_t),nullptr),"IRQ drop counter must be native atomic");
struct Receipt {
 uint64_t sequence{}, timeNs{}, generation{}, raw{}, previousAccepted{};
 uint32_t head{}, tail{}, index{};
 uint8_t kind{}, source{}, retries{}, admitted{};
};
static_assert(sizeof(Receipt)==56,"bounded receipt layout");
template<unsigned Capacity=64> class History {
 static_assert(Capacity>0 && Capacity<=64,"bounded history");
 uint32_t busy{};
 uint64_t sequence{},dropped{};
 Receipt records[Capacity]{};
 bool claim() {
  uint32_t expected=0;
  return __atomic_compare_exchange_n(&busy,&expected,1U,false,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
 }
 void release() {__atomic_store_n(&busy,0U,__ATOMIC_RELEASE);}
public:
 bool append(const Receipt &receipt) {
  if(!claim()) {__atomic_fetch_add(&dropped,1ULL,__ATOMIC_RELAXED);return false;}
  if(sequence==UINT64_MAX) {release();__atomic_fetch_add(&dropped,1ULL,__ATOMIC_RELAXED);return false;}
  auto &slot=records[sequence%Capacity];
  slot=receipt;slot.sequence=++sequence;
  release();return true;
 }
 uint64_t drops() const {return __atomic_load_n(&dropped,__ATOMIC_RELAXED);}
 // Copy at most one receipt while holding the gate. The caller may format
 // or publish the copied value only after release. A busy gate is missing
 // evidence, never a reason to spin. Distance is newest-first.
 bool newest(unsigned distance,Receipt &out) {
  if(distance>=Capacity || !claim())return false;
  bool ok=sequence>distance;
  if(ok)out=records[(sequence-1-distance)%Capacity];
  release();return ok;
 }
 // Coherent bounded snapshot, for callers with preallocated storage. A
 // reader never holds the gate across formatting or native callbacks.
 unsigned snapshot(Receipt *out,unsigned capacity) {
  if(!out || !capacity || !claim())return 0;
  unsigned count=sequence<Capacity?static_cast<unsigned>(sequence):Capacity;
  if(count>capacity)count=capacity;
  for(unsigned i=0;i<count;++i)out[i]=records[(sequence-1-i)%Capacity];
  release();return count;
 }
};
}
#endif
