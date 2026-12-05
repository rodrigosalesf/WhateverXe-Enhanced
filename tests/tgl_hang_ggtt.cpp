#include "kern_tgl_hang_ggtt.hpp"
#include "kern_tgl_host_map.hpp"
#include "test_check.hpp"
#include <initializer_list>
#include <limits>
#include <type_traits>
using namespace TGLHangGGTT;
int main() {
 // Compare bounded newest-first lookup against original per-page search,
 // including overlaps, unaligned/short newer records, unpublished entries
 // and lengths near UINT64_MAX. Invalid newest records must shadow older.
 {
  constexpr uint64_t base=0x40200000;
  const uint64_t rows[][2]={{base,64*4096},{base+4096,8192},{base+4097,4096},
      {base+32*4096,UINT64_MAX},{base+63*4096,1},{UINT64_MAX,UINT64_MAX},
      {base,64*4096}};
  for(unsigned mask=0;mask<128;++mask)for(unsigned n=1;n<=64;++n) {
   uint16_t selected[64];unsigned visits=0;
   auto read=[&](unsigned i)->const uint64_t* {++visits;return mask&(1U<<i)?rows[i]:nullptr;};
   TEST_REQUIRE(TGLHostMap::select(base,n,7,read,selected) && visits<=7);
   for(unsigned j=0;j<n;++j) {
    unsigned want=0;const uint64_t g=base+j*4096;
    for(unsigned i=7;i;--i)if((mask&(1U<<(i-1))) && g>=rows[i-1][0] &&
         g-rows[i-1][0]<rows[i-1][1]) {want=i;break;}
    TEST_REQUIRE(selected[j]==want);
   }
  }
  uint16_t selected[64];auto none=[](unsigned)->const uint64_t* {TEST_REQUIRE(false);return nullptr;};
  TEST_REQUIRE(!TGLHostMap::select(base,65,0,none,selected));
  TEST_REQUIRE(!TGLHostMap::select(base,1,1025,none,selected));
  TEST_REQUIRE(!TGLHostMap::select(0xfffff000,2,0,none,selected));
  TEST_REQUIRE(TGLHostMap::select(0xfffff000,1,0,none,selected) && !selected[0]);
 }
 constexpr uint64_t cpu=0xffff800000001000ULL,gpu=0x40200000,pa=0x212345000;
 unsigned reads=0,walks=0;uint64_t value=pa|1;
 auto physical=[&](uint64_t p,uint64_t &v){++walks;TEST_REQUIRE(p==cpu);v=pa;return true;};
 auto pte=[&](uint64_t g){++reads;TEST_REQUIRE(g==gpu);return value;};
 Capture c{};page(c,0,0,cpu,gpu,pa,true,physical,pte);
 TEST_REQUIRE(c.q[4]==1 && !c.q[5] && !c.q[6] && !c.q[7] && reads==2 && walks==2);
 value=pa+4096+1;page(c,0,1,cpu,gpu,pa,true,physical,pte);TEST_REQUIRE(c.rows[1][7]==4);
 value=pa;page(c,0,2,cpu,gpu,pa,true,physical,pte);TEST_REQUIRE(c.rows[2][7]==4);
 value=pa|1;auto changing=[&](uint64_t g){auto v=pte(g);value+=4096;return v;};
 page(c,0,3,cpu,gpu,pa,true,physical,changing);TEST_REQUIRE(c.rows[3][7]==6);
 // Four admitted pages each performed two reads before the invalid cases.
 TEST_REQUIRE(reads==8);
 for(uint64_t bad:{uint64_t(0),gpu+1,uint64_t(0x100000000ULL)})page(c,1,0,cpu,bad,pa,true,physical,pte);
 page(c,1,0,cpu,gpu,pa,false,physical,pte);
 TEST_REQUIRE(reads==8 && c.q[6]==4);
 auto changedCPU=[&](uint64_t,uint64_t &v){v=pa+4096;return true;};value=pa|1;
 page(c,1,0,cpu,gpu,pa,true,changedCPU,pte);TEST_REQUIRE(c.rows[8][7]==2);
 auto missing=[](uint64_t,uint64_t &){return false;};
 page(c,1,0,cpu,gpu,pa,true,missing,pte);TEST_REQUIRE(c.rows[9][7]==1);
 // All ones can satisfy the valid bit and max physical page mask.
 {Capture inaccessible{};
  auto maxPhysical=[](uint64_t,uint64_t &v){v=0x7ffffff000ULL;return true;};
  const uint64_t inaccessiblePTE=std::numeric_limits<uint64_t>::max();
  auto allOnes=[inaccessiblePTE](uint64_t)->uint64_t{return inaccessiblePTE;};
  static_assert(std::is_same<decltype(allOnes(gpu)),uint64_t>::value,"64-bit PTE sentinel");
  TEST_REQUIRE(allOnes(gpu)==UINT64_MAX);
  page(inaccessible,0,0,cpu,gpu,0x7ffffff000ULL,true,maxPhysical,allOnes);
  TEST_REQUIRE(inaccessible.q[6]==1 && inaccessible.q[5]==1 && inaccessible.rows[0][7]==5);
 }
 // An identical numeric address in local memory cannot prove CPU RAM identity.
 {Capture local{};
  auto localPTE=[&](uint64_t){return pa|3;};
  page(local,0,0,cpu,gpu,pa,true,physical,localPTE);
  TEST_REQUIRE(local.rows[0][7]==4 && local.q[5]==1 && local.q[6]==0 && local.q[7]==0);
 }
 // Invalid coordinates must not invoke either callback.
 {Capture invalid{};unsigned calls=0;
  auto noPhysical=[&](uint64_t,uint64_t &){++calls;return false;};
  auto noPTE=[&](uint64_t){++calls;return uint64_t(0);};
  for(uint64_t bad:{uint64_t(0),cpu+1})page(invalid,0,0,bad,gpu,pa,true,noPhysical,noPTE);
  for(uint64_t bad:{pa+1,uint64_t(0x8000000000ULL)})page(invalid,0,0,cpu,gpu,bad,true,noPhysical,noPTE);
  TEST_REQUIRE(calls==0 && invalid.q[4]==4 && invalid.q[6]==4);
  for(unsigned i=0;i<4;++i)TEST_REQUIRE(invalid.rows[i][7]==1);
 }
 // Loss of CPU translation after the first observation is not stable evidence.
 {Capture lost{};unsigned walksLocal=0,readsLocal=0;
  auto disappears=[&](uint64_t,uint64_t &v){v=pa;return ++walksLocal==1;};
  auto samePTE=[&](uint64_t){++readsLocal;return pa|1;};
  page(lost,0,0,cpu,gpu,pa,true,disappears,samePTE);
  TEST_REQUIRE(walksLocal==2 && readsLocal==2 && lost.rows[0][7]==2 && lost.q[7]==1);
 }
 // A single inaccessible PTE sample must remain both unstable and invalid.
 for(unsigned inaccessibleAt=1;inaccessibleAt<=2;++inaccessibleAt) {
  Capture mixed{};unsigned samples=0;
  auto oneUnavailable=[&](uint64_t){return ++samples==inaccessibleAt?UINT64_MAX:pa|1;};
  page(mixed,0,0,cpu,gpu,pa,true,physical,oneUnavailable);
  TEST_REQUIRE(samples==2 && mixed.rows[0][7]==7 && mixed.q[5]==1 && mixed.q[6]==1 && mixed.q[7]==1);
 }
 c.q[4]=29;
 page(c,1,0,cpu,gpu,pa,true,physical,pte);
 // Five original PTE pairs and seven original CPU-walker pairs (including local and mixed fixtures).
 TEST_REQUIRE(reads==10 && walks==14 && c.q[4]==29);
}
