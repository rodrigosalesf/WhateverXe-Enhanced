#include "../WhateverXe/kern_tgl_submit_capture.hpp"
#include <cassert>
#include <cstring>
#include <map>
#include <random>
#include <vector>
#include "test_check.hpp"

// Independent page-by-page oracle for the previous pending interval scan.
static void checkPendingPages(uint32_t head,uint32_t tail,uint32_t length) {
 uint32_t expected=0;
 for(uint32_t p=0;p<length;p+=4096) {
  const bool used=head<tail ? (p<tail && p+4096>head) :
   (head>tail && (p+4096>head || p<tail));
  if(used)expected|=1U<<(p/4096);
 }
 uint32_t mask=TGLSubmitCapture::pendingPageMask(head,tail,length);
 TEST_REQUIRE(mask==expected);
 unsigned previous=0;bool first=true;uint32_t visited=0;
 while(mask) {
  const auto index=static_cast<unsigned>(__builtin_ctz(mask));
  TEST_REQUIRE(index<length/4096 && (first || index>previous));
  visited|=1U<<index;mask&=mask-1;previous=index;first=false;
 }
 TEST_REQUIRE(visited==expected);
}

static void checkPendingPageBoundaries() {
 std::mt19937 rng(0x46a3);
 for(uint32_t length=4096;length<=32768;length*=2) {
  // Test offsets either side of every page boundary, plus equal and wrap cases.
  for(uint32_t h=0;h<length;h+=4096)for(uint32_t t=0;t<length;t+=4096)
   for(uint32_t dh:{0U,4U,4092U})for(uint32_t dt:{0U,8U,4088U})
    checkPendingPages(h+dh,t+dt,length);
  for(unsigned i=0;i<10000;++i)
   checkPendingPages((rng()%length)&~3U,(rng()%length)&~7U,length);
 }
}

int main() {
 checkPendingPageBoundaries();
 using namespace TGLSubmitCapture;
 static Record r;
 const uint64_t ctx=0xffff900000010000ULL,owner=ctx+0x1000,ring=ctx+0x2000;
 const uint64_t lrcbuf=ctx+0x3000,ringbuf=ctx+0x4000,lrc=ctx+0x10000,cpu=ctx+0x40000;
 std::map<uint64_t,uint64_t> mem {{ctx+0x50,owner},{ctx+0x7C,4},
  {ctx+0x89,0x80402bb319ULL},{ctx+0x58,ctx+0x5000},{ctx+0x98,lrcbuf},
  {ctx+0xB0,ring},{lrcbuf+0x38,lrc},{lrcbuf+0x20,81920},{lrcbuf,ctx+0x6000},
  {ring+0x20,ctx},{ring+0x10,owner},
  {ring+0x80,ringbuf},{ringbuf+0x38,cpu},{ring+0x8C,32768},{ring+0x40,0}};
 auto read=[&](uint64_t p,uint64_t &v) {auto i=mem.find(p);if(i==mem.end())return false;v=i->second;return true;};
 unsigned copies=0;uint32_t head=0,tail=96;
 std::vector<uint64_t> ringCopies;
 auto copy=[&](uint64_t p,uint8_t *out,uint64_t length)->uint64_t {
  assert((p==lrc && length==8192) ||
   (p>=lrc+8192 && p<lrc+81920 && length==4096) ||
   (p>=cpu && p<cpu+32768 && length==4096));
  ++copies;std::memset(out,0,length);
  if(p>=cpu && p<cpu+32768)ringCopies.push_back(p-cpu);
  if(p==lrc) {std::memcpy(out+0x1014,&head,4);std::memcpy(out+0x101C,&tail,4);}
  return length;
 };
 auto run=[&] {r=Record{};copies=0;ringCopies.clear();capture(r,ctx,owner,read,copy);};
 run();assert(!r.q[Status] && r.q[Stable] && copies==20 && r.q[ContextID]==4);
 assert(r.q[LRCCopied]==81920 && r.q[LRCPages]==0xfffff);
 assert(r.q[RingCopied]==4096 && r.q[RequestedPages]==1 && r.q[CopiedPages]==1);
 // Native scalar fields occupy only the low dword/byte of each read.
 // Adjacent high bytes must not alter the published scalar or admission.
 mem[ctx+0x7C]=0xABCDEF12FFFFFFFFULL;
 mem[ring+0x8C]=0xDEADBEEF00008000ULL;
 mem[ring+0x40]=0x123456789ABCDE00ULL;
 run();
 TEST_REQUIRE(r.q[Stable] && r.q[Status]==0 && copies==20);
 TEST_REQUIRE(r.q[ContextID]==UINT32_MAX && r.q[RingLength]==32768 && r.q[Engine]==0);
 TEST_REQUIRE(r.q[RequestedPages]==1 && r.q[CopiedPages]==1);
 mem[ring+0x40]=0x123456789ABCDE01ULL;run();
 TEST_REQUIRE(r.q[Status]==3 && !r.q[Stable] && !copies && r.q[Engine]==1);
 mem[ring+0x40]=0;mem[ring+0x8C]=0xDEADBEEF00003000ULL;run();
 TEST_REQUIRE(r.q[Status]==3 && !r.q[Stable] && !copies && r.q[RingLength]==12288);
 mem[ctx+0x7C]=4;mem[ring+0x8C]=32768;
 head=32760;tail=8;run();assert(!r.q[Status] && copies==21 && r.q[CopiedPages]==129);
 TEST_REQUIRE((ringCopies==std::vector<uint64_t>{0,28672}));
 head=8192;tail=8192;run();
 TEST_REQUIRE(r.q[Stable] && !r.q[RequestedPages] && !r.q[CopiedPages] && ringCopies.empty());
 head=4096;tail=12288;run();
 TEST_REQUIRE(r.q[Stable] && r.q[RequestedPages]==6 && r.q[CopiedPages]==6);
 TEST_REQUIRE((ringCopies==std::vector<uint64_t>{4096,8192}));
 head=12284;tail=8200;run(); // overlapping page in wrapped interval, copy each page once
 TEST_REQUIRE(r.q[Stable] && r.q[RequestedPages]==255 && r.q[CopiedPages]==255);
 TEST_REQUIRE(ringCopies.size()==8);
 for(unsigned i=0;i<8;++i)TEST_REQUIRE(ringCopies[i]==uint64_t(i)*4096);
 head=0;tail=96;
 mem[ctx+0x50]=owner+8;run();assert(r.q[Status]==1 && !copies);mem[ctx+0x50]=owner;
 mem[ring+0x20]=ctx+8;run();assert(r.q[Status]==2 && !copies);mem[ring+0x20]=ctx;
 mem[ring+0x8C]=65536;run();assert(r.q[Status]==3 && !copies);
 mem[ring+0x8C]=12288;run();assert(r.q[Status]==3 && !copies);mem[ring+0x8C]=32768;
 mem[ringbuf+0x38]=0x10000;run();assert(r.q[Status]==3 && !copies);mem[ringbuf+0x38]=cpu;
 r=Record{};
 capture(r,ctx,owner,read,[](uint64_t,uint8_t *,uint64_t)->uint64_t {return 0;});
 assert(r.q[Status]==4 && !r.q[Stable]);
 // Replacement during the second copy must not publish a qualified snapshot.
 r=Record{};
 capture(r,ctx,owner,read,[&](uint64_t p,uint8_t *out,uint64_t length)->uint64_t {
  const auto result=copy(p,out,length);if(p==cpu)mem[ctx+0x89]^=4096;return result;
 });
 assert(r.q[Status]==5 && !r.q[Stable]);
 mem[ctx+0x89]^=4096;
 static Record::Aux aux;
 mem[ctx+0xA0]=lrcbuf;mem[lrcbuf+0x20]=16384;
 auto auxCopy=[](uint64_t,uint8_t *out,uint64_t length)->uint64_t {std::memset(out,0,length);return length;};
 captureAux(aux,ctx+0xA0,0x40200000,ctx+0x6000,read,auxCopy);
 assert(!aux.q[13] && aux.q[12] && aux.q[8]==16384);
 aux=Record::Aux{};captureAux(aux,ctx+0xA0,0x40200000,ctx+0x6008,read,auxCopy);
 assert(aux.q[13]==2 && !aux.q[8]);
 mem[ctx+0xA0]=0;aux=Record::Aux{};captureAux(aux,ctx+0xA0,0,ctx+0x6000,read,auxCopy);
 assert(!aux.q[13] && aux.q[12] && !aux.q[1]);
 aux=Record::Aux{};captureAux(aux,ctx+0xA0,0x40200000,ctx+0x6000,read,auxCopy);
 assert(aux.q[13]==2 && !aux.q[12]);
 assert(!kernelRange(UINT64_MAX-4095,4096));
 assert(!kernelRange(0x800000000000ULL,4096));
}
