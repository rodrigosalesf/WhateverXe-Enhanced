#include "kern_tgl_submit_history.hpp"
#include <algorithm>
#include <array>
#include "test_check.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>
using namespace TGLSubmitHistory;
static void checkScalarBounds() {
 uint64_t value=0;
 // Rejected requests must never invoke the reader, even once.
 auto forbidden=[](uint64_t,void *,unsigned)->unsigned {
  std::fputs("Unexpected scalar read for rejected input\n",stderr);
  std::abort();
 };
 for(unsigned n:{0U,2U,3U,5U,6U,7U,9U,UINT32_MAX}) {
  value=UINT64_MAX;
  TEST_REQUIRE(!readScalar(forbidden,0x100,0,value,n));
  TEST_REQUIRE(value==0);
 }
 for(unsigned n:{1U,4U,8U}) {
  value=UINT64_MAX;
  TEST_REQUIRE(!readScalar(forbidden,0,1,value,n) && value==0);
  TEST_REQUIRE(!readScalar(forbidden,UINT64_MAX-n+1,0,value,n));
  TEST_REQUIRE(!readScalar(forbidden,UINT64_MAX-3,4,value,n));
  TEST_REQUIRE(value==0);
  struct Receipt {uint64_t address;unsigned width;};
  std::vector<Receipt> receipts;
  auto copyBytes=[&](uint64_t p,void *out,unsigned requested)->unsigned {
   TEST_REQUIRE(out && requested==n && requested<=sizeof(uint64_t));
   receipts.push_back({p,requested});
   std::fill_n(static_cast<uint8_t *>(out),requested,uint8_t{0xAB});
   return requested;
  };
  TEST_REQUIRE(readScalar(copyBytes,UINT64_MAX-4-n,4,value,n));
  TEST_REQUIRE(receipts.size()==1);
  TEST_REQUIRE(receipts.front().address==UINT64_MAX-n && receipts.front().width==n);
  uint64_t expected=0;
  std::fill_n(reinterpret_cast<uint8_t *>(&expected),n,uint8_t{0xAB});
  TEST_REQUIRE(value==expected);
  for(unsigned count=0;count<n;++count) {
   auto partial=[&](uint64_t,void *out,unsigned requested)->unsigned {
    TEST_REQUIRE(out && requested==n && count<requested);
    std::fill_n(static_cast<uint8_t *>(out),count,uint8_t{0xCD});
    return count;
   };
   value=UINT64_MAX;
   TEST_REQUIRE(!readScalar(partial,0x100,0,value,n) && value==0);
  }
  auto overreported=[](uint64_t,void *,unsigned requested){return requested+1;};
  value=UINT64_MAX;
  TEST_REQUIRE(!readScalar(overreported,0x100,0,value,n) && value==0);
 }
}

static void checkCaptureAdmission() {
 for(uint32_t ack:{0U,1U,4U,8U,0xFFFFFFFDU,UINT32_MAX})
  TEST_REQUIRE(!captureReadable(ack));
 for(uint32_t ack:{2U,3U,6U,0xFFFFFFFEU})
  TEST_REQUIRE(captureReadable(ack));
 for(uint32_t ack=0;ack<65536;++ack)
  TEST_REQUIRE(captureReadable(ack)==((ack&2U)!=0));
}

static void checkWireOrder() {
 History<2,1> h{};
 Record r{};
 for(unsigned i=1;i<=3;++i) {r.q[3]=i;h.append(r);}
 h.freeze(10);
 static_assert(History<>::SlotCount==320,"schema 1 slot count");
 static_assert(h.SlotCount==3,"all slots");
 constexpr std::array<uint64_t,3> expected{1,3,2};
 for(unsigned i=0;i<h.SlotCount;++i) {
  Record out{};
  TEST_REQUIRE(h.copyPublished(i,out)==expected[i]);
  TEST_REQUIRE(out.q[3]==expected[i]);
 }
 Record out{};
 out.q[3]=42;
 h.recent[0].busy=1;
 TEST_REQUIRE(!h.copyPublished(1,out));
 TEST_REQUIRE(!h.copyPublished(h.SlotCount,out));
 TEST_REQUIRE(!h.copyPublished(UINT32_MAX,out));
 TEST_REQUIRE(out.q[3]==42);
}

int main() {
 Sampling sampling;
 unsigned pairs=0;
 for(unsigned n=0;n<1024;++n) {
  const bool record=sampling.capture(1,n);
  if(n<32)TEST_REQUIRE(record);
  if(record)++pairs;
 }
 TEST_REQUIRE(pairs==94);
 std::printf("Progressing render history pairs 1024 -> %u\n",pairs);
 for(unsigned n=0;n<50;++n)TEST_REQUIRE(sampling.capture(1,1023));
 TEST_REQUIRE(sampling.capture(2,1024));
 TEST_REQUIRE(sampling.capture(2,1));
 checkWireOrder();
 checkCaptureAdmission();
 checkScalarBounds();
 History<8,2> h{};Record r{},out{};
 for(unsigned i=0;i<19;++i) {r.q[3]=i;h.append(r);}
 TEST_REQUIRE(h.attempts==19 && !h.drops);
 for(unsigned i=0;i<8;++i) {
  const auto seq=h.copy(h.recent[i],out);
  TEST_REQUIRE(seq>=12 && seq<=19 && seq-1==out.q[3] && (seq-1)%8==i);
 }
 for(unsigned i=0;i<2;++i)TEST_REQUIRE(h.copy(h.early[i],out)==i+1 && out.q[3]==i);
 h.recent[3].busy=1;h.append(r);TEST_REQUIRE(h.drops==1);
 TEST_REQUIRE(!h.copy(h.recent[3],out));h.recent[3].busy=0;
 h.freeze(123);h.append(r);TEST_REQUIRE(h.attempts==20 && h.frozenAt==123);
 TEST_REQUIRE(!h.put(h.recent[0],100,r));TEST_REQUIRE(h.copy(h.recent[0],out)==17);

 // Model a writer delayed across a ring wrap: the newer receipt must win.
 History<8,2> delayed{};Record older{},latest{};
 older.q[3]=0;latest.q[3]=8;
 TEST_REQUIRE(delayed.put(delayed.recent[0],9,latest));
 TEST_REQUIRE(!delayed.put(delayed.recent[0],1,older));
 TEST_REQUIRE(delayed.copy(delayed.recent[0],out)==9 && out.q[3]==8);
 TEST_REQUIRE(!delayed.put(delayed.recent[0],9,older));
 TEST_REQUIRE(!delayed.put(delayed.recent[1],0,older));
 TEST_REQUIRE(delayed.copy(delayed.recent[0],out)==9 && out.q[3]==8);
 TEST_REQUIRE(delayed.put(delayed.recent[0],17,older));
 TEST_REQUIRE(delayed.copy(delayed.recent[0],out)==17 && out.q[3]==0);

 // Exact donor-shaped memory, including both banks and a shared active item.
 std::vector<uint8_t> memory(0x30000);
 auto put=[&](uint64_t p,uint64_t value,unsigned n=8){memcpy(memory.data()+p,&value,n);};
 auto copyFromFixture=[&](uint64_t p,void *to,unsigned n)->unsigned {
  if(!to || n>sizeof(uint64_t) || p>memory.size() || n>memory.size()-p)return 0;
  std::copy_n(memory.data()+p,n,static_cast<uint8_t *>(to));
  return n;
 };
 constexpr uint64_t owner=0x100,streamer=0x200,desc=0x300,item=0x400,ctx=0x500;
 constexpr uint64_t buffer=0x600,ring=0x1000,stamps=0x2000,image=0x10000;
 put(streamer+0x10,owner);put(streamer+0x28,desc);put(desc,0,1);
 put(streamer+0x30,item);put(streamer+0x40,item);put(item,ctx);
 put(ctx+0x50,owner);put(ctx+0x6c,0,1);put(ctx+0x89,0xc0402d9319);
 put(ctx+0x98,buffer);put(ctx+0xb0,ring);put(ctx+0x7c,6,4);
 put(buffer+0x20,81920);put(buffer+0x38,image);
 put(image+0x101c,0x4010,4);put(image+0x12d8,0x2084,4);put(image+0x12dc,0xffff0446,4);
 put(ring+0x10,owner);put(ring+0x30,stamps);put(ring+0x38,1,4);
 put(stamps+64,768,4);put(ring+0x8a0,769,4);
 for(unsigned bank=0;bank<2;++bank) {
  r={};r.q[5]=owner;r.q[6]=streamer;put(streamer+0x50,bank,4);
  contextSlots(r,copyFromFixture);TEST_REQUIRE(!r.q[9] && !r.q[10] && r.q[8]==bank);
  TEST_REQUIRE(r.slots[0][5]==0xffff0446 && r.slots[0][6]==768 && r.slots[0][7]==769);
  TEST_REQUIRE(!memcmp(r.slots[0],r.slots[2],sizeof(r.slots[0])) && !r.slots[1][0]);
 }
 // A short no-fault read may have already written a prefix. Reject that
 // field without publishing the incomplete value or following its pointer.
 put(streamer+0x40,0);
 const uint64_t partialTargets[]{streamer+0x50,streamer+0x30,item};
 for(const auto target:partialTargets) {
  const unsigned width=target==streamer+0x50?4:8;
  for(unsigned count=1;count<width;++count) {
   r={};r.q[5]=owner;r.q[6]=streamer;
   unsigned followed=0;
   contextSlots(r,[&](uint64_t p,void *out,unsigned n)->unsigned {
    if(p==ctx+0x50)++followed;
    if(p==target) {
     TEST_REQUIRE(out && count<n && n<=sizeof(uint64_t));
     std::fill_n(static_cast<uint8_t *>(out),count,uint8_t{0xAB});
     return count;
    }
    return copyFromFixture(p,out,n);
   });
   TEST_REQUIRE(r.q[9]==(target==streamer+0x50?1:3));
   TEST_REQUIRE(r.q[10]==(target==item?2:1) && followed==0);
   const auto value=target==streamer+0x50?r.q[8]:
    (target==streamer+0x30?r.slots[0][0]:r.slots[0][1]);
   TEST_REQUIRE(value==0);
  }
 }
 put(streamer+0x40,item);
 auto reject=[&](){r={};r.q[5]=owner;r.q[6]=streamer;contextSlots(r,copyFromFixture);TEST_REQUIRE(r.q[9]);};
 put(image+0x12d8,0x2080,4);reject();put(image+0x12d8,0x2084,4);
 put(buffer+0x20,4096);reject();put(buffer+0x20,81920);
 put(ring+0x38,64,4);reject();put(ring+0x38,1,4);
 put(ctx+0x50,owner+1);reject();put(ctx+0x50,owner);
 put(streamer+0x50,2,4);reject();put(streamer+0x50,0,4);
 put(desc,1,1);reject();put(desc,0,1);
 put(buffer+0x38,memory.size());reject();
 puts("PASS bounded history: overwrite, early receipts, busy omission, freeze, donor slots and failed ownership/layout/read guards");
}
