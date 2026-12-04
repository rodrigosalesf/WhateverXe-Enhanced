#include "../WhateverXe/kern_tgl_vm.hpp"
#include "test_check.hpp"
#include <map>

int main() {
 const uint64_t direct=0xffff900000000000ULL, root=direct+0x1000;
 const uint64_t va=0xffffff9000002510ULL;
 std::map<uint64_t,uint64_t> memory;
 auto readEntry64=[&](uint64_t p,uint64_t &v) {auto i=memory.find(p);if(i==memory.end())return false;v=i->second;return true;};
 auto slot=[&](uint64_t table,unsigned shift) {return table+((va>>shift)&511)*8;};
 memory[slot(root,39)]=0x2001;
 memory[slot(direct+0x2000,30)]=0x3001;
 memory[slot(direct+0x3000,21)]=0x4001;
 memory[slot(direct+0x4000,12)]=0xd000209b; // 4K, PWT/PCD/PAT all set
 auto run=[&] {return TGLVM::inspect(root,direct,direct+0x10000,va,readEntry64);};
 auto a=run();TEST_REQUIRE(!a.status && a.shift==12 && a.physical==0xd0002510 && a.patIndex==7 && a.reads==4);
 // A no-fault read may copy a prefix before reporting failure.
 const unsigned shifts[]{39,30,21,12};
 for(unsigned fail=0;fail<4;++fail) {
  unsigned calls=0;
  auto shortRead=[&](uint64_t p,uint64_t &v) {
   const unsigned level=calls++;
   TEST_REQUIRE(level<=fail && p==slot(root+uint64_t(level)*4096,shifts[level]));
   if(level==fail) {v=0xDEADBEEFULL;return false;}
   return readEntry64(p,v);
  };
  const auto failed=TGLVM::inspect(root,direct,direct+0x10000,va,shortRead);
  TEST_REQUIRE(failed.status==2 && failed.reads==fail && calls==fail+1);
  TEST_REQUIRE(failed.physical==0 && failed.shift==0 && failed.patIndex==0);
  for(unsigned i=0;i<4;++i)
   TEST_REQUIRE(failed.entry[i]==(i<fail?a.entry[i]:0));
 }
 memory[slot(direct+0x3000,21)]=0xd000109b; // 2M, bit12 PAT
 a=run();TEST_REQUIRE(!a.status && a.shift==21 && a.physical==0xd0002510 && a.patIndex==7 && a.reads==3);
 memory[slot(direct+0x2000,30)]=0xc000109b; // 1G
 a=run();TEST_REQUIRE(!a.status && a.shift==30 && a.physical==0xc0002510 && a.patIndex==7 && a.reads==2);
 memory[slot(direct+0x2000,30)]=0x3000;TEST_REQUIRE(run().status==3);
 memory[slot(direct+0x2000,30)]=0x100001;TEST_REQUIRE(run().status==5);
 memory.erase(slot(root,39));TEST_REQUIRE(run().status==2);
 memory[slot(root,39)]=0x2081;TEST_REQUIRE(run().status==4);
 TEST_REQUIRE(TGLVM::inspect(root,direct,direct+0x10000,0x800000000000ULL,readEntry64).status==1);
 TEST_REQUIRE(TGLVM::inspect(root+1,direct,direct+0x10000,va,readEntry64).status==1);
}
