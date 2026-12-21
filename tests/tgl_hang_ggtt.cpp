#include "kern_tgl_hang_ggtt.hpp"
#include "kern_tgl_host_map.hpp"
#include <cassert>
#include <initializer_list>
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
   assert(TGLHostMap::select(base,n,7,read,selected) && visits<=7);
   for(unsigned j=0;j<n;++j) {
    unsigned want=0;const uint64_t g=base+j*4096;
    for(unsigned i=7;i;--i)if((mask&(1U<<(i-1))) && g>=rows[i-1][0] &&
         g-rows[i-1][0]<rows[i-1][1]) {want=i;break;}
    assert(selected[j]==want);
   }
  }
  uint16_t selected[64];auto none=[](unsigned)->const uint64_t* {assert(false);return nullptr;};
  assert(!TGLHostMap::select(base,65,0,none,selected));
  assert(!TGLHostMap::select(base,1,1025,none,selected));
  assert(!TGLHostMap::select(0xfffff000,2,0,none,selected));
  assert(TGLHostMap::select(0xfffff000,1,0,none,selected) && !selected[0]);
 }
 constexpr uint64_t cpu=0xffff800000001000ULL,gpu=0x40200000,pa=0x212345000;
 unsigned reads=0,walks=0;uint64_t value=pa|1;
 auto physical=[&](uint64_t p,uint64_t &v){++walks;assert(p==cpu);v=pa;return true;};
 auto pte=[&](uint64_t g){++reads;assert(g==gpu);return value;};
 Capture c{};page(c,0,0,cpu,gpu,pa,true,physical,pte);
 assert(c.q[4]==1 && !c.q[5] && !c.q[6] && !c.q[7] && reads==2 && walks==2);
 value=pa+4096+1;page(c,0,1,cpu,gpu,pa,true,physical,pte);assert(c.rows[1][7]==4);
 value=pa;page(c,0,2,cpu,gpu,pa,true,physical,pte);assert(c.rows[2][7]==4);
 value=pa|1;auto changing=[&](uint64_t g){auto v=pte(g);value+=4096;return v;};
 page(c,0,3,cpu,gpu,pa,true,physical,changing);assert(c.rows[3][7]==6);
 const auto count=reads;
 for(uint64_t bad:{uint64_t(0),gpu+1,uint64_t(0x100000000ULL)})page(c,1,0,cpu,bad,pa,true,physical,pte);
 page(c,1,0,cpu,gpu,pa,false,physical,pte);
 assert(reads==count && c.q[6]==4);
 auto changedCPU=[&](uint64_t,uint64_t &v){v=pa+4096;return true;};value=pa|1;
 page(c,1,0,cpu,gpu,pa,true,changedCPU,pte);assert(c.rows[8][7]==2);
 auto missing=[](uint64_t,uint64_t &){return false;};
 page(c,1,0,cpu,gpu,pa,true,missing,pte);assert(c.rows[9][7]==1);
 // All ones can satisfy the valid bit and max physical page mask.
 {Capture inaccessible{};
  auto maxPhysical=[](uint64_t,uint64_t &v){v=0x7ffffff000ULL;return true;};
  auto allOnes=[](uint64_t){return UINT64_MAX;};
  page(inaccessible,0,0,cpu,gpu,0x7ffffff000ULL,true,maxPhysical,allOnes);
  assert(inaccessible.q[6]==1 && inaccessible.q[5]==1 && inaccessible.rows[0][7]==5);
 }
 // The same address bits in local memory do not describe the CPU RAM page.
 {Capture local{};
  auto localPTE=[&](uint64_t){return pa|3;};
  page(local,0,0,cpu,gpu,pa,true,physical,localPTE);
  assert(local.rows[0][7]==4 && local.q[5]==1 && local.q[6]==0 && local.q[7]==0);
 }
 c.q[4]=29;const auto end=reads;page(c,1,0,cpu,gpu,pa,true,physical,pte);assert(reads==end);
}
