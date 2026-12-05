#include "kern_tgl_ppgtt.hpp"
#include "test_check.hpp"
#include <array>
#include <map>
#include <vector>

int main() {
 using namespace TGLPPGTT;
 constexpr uint64_t base=0xffff900000000000ULL, table=base+0x1000;
 constexpr uint64_t gpu=0x123456789abcULL;
 constexpr uint64_t descriptors[]{base+0x2000,base+0x3000,base+0x4000,base+0x5000};
 constexpr uint64_t pages[]{base+0x10000,base+0x11000,base+0x12000,base+0x13000};
 constexpr uint64_t phys[]{0x10000,0x11000,0x12000,0x13000};
 constexpr uint64_t children[]{base+0x20000,base+0x24000,base+0x28000};
 constexpr unsigned shifts[]{39,30,21,12};
 constexpr uint64_t leaf=0x654321003ULL;
 std::map<uint64_t,uint64_t> memory{{table+0x40,descriptors[0]},{table+0x48,children[0]}};
 std::map<uint64_t,uint64_t> backing;
 for(unsigned i=0;i<4;++i) {
  memory[descriptors[i]+0x18]=phys[i];
  memory[descriptors[i]+0x20]=pages[i];
  backing[pages[i]]=phys[i];
  const auto index=(gpu>>shifts[i])&511;
  memory[pages[i]+index*8]=i<3?phys[i+1]|3:leaf;
  if(i<3) {
   const auto entry=children[i]+index*32;
   memory[entry]=descriptors[i+1];
   if(i<2)memory[entry+8]=children[i+1];
  }
 }
 const auto leafAddress=pages[3]+((gpu>>12)&511)*8;
 const std::array<uint64_t,10> softwareReads{{table+0x40,table+0x48,descriptors[0]+0x18,
  children[0]+((gpu>>39)&511)*32,children[0]+((gpu>>39)&511)*32+8,
  children[1]+((gpu>>30)&511)*32,children[1]+((gpu>>30)&511)*32+8,
  children[2]+((gpu>>21)&511)*32,descriptors[3]+0x20,leafAddress}};
 auto lookup=[&](uint64_t address,uint64_t &value) {
  const auto it=memory.find(address);if(it==memory.end())return false;
  value=it->second;return true;
 };
 auto translate=[&](uint64_t address,uint64_t &value) {
  const auto it=backing.find(address);if(it==backing.end())return false;
  value=it->second;return true;
 };
 std::vector<uint64_t> observed;
 auto record=[&](uint64_t address,uint64_t &value) {
  observed.push_back(address);return lookup(address,value);
 };
 auto good=inspect(table,gpu,record);
 TEST_REQUIRE(good.status==0 && good.reads==softwareReads.size());
 TEST_REQUIRE(observed==std::vector<uint64_t>(softwareReads.begin(),softwareReads.end()));
 TEST_REQUIRE(good.rootPhysical==phys[0] && good.pteAddress==leafAddress && good.pte==leaf);
 TEST_REQUIRE(good.physical==0x654321abcULL);
 for(unsigned i=0;i<4;++i)TEST_REQUIRE(good.descriptors[i]==descriptors[i]);
 auto chain=inspectChain(table,gpu,lookup,translate);
 TEST_REQUIRE(chain.q[1]==0 && chain.q[2]==12 && chain.q[3]==4 && chain.q[6]==0);
 TEST_REQUIRE(chain.q[4]==phys[0] && chain.q[5]==good.physical);
 // Failed translations must not publish a callback's discarded output.
 for(unsigned fail=0;fail<4;++fail) {
  unsigned calls=0;
  auto failedTranslation=[&](uint64_t address,uint64_t &value) {
   const unsigned level=calls++;
   TEST_REQUIRE(level<=fail && address==pages[level]);
   if(level==fail) {value=0xDEADBEEFULL;return false;}
   return translate(address,value);
  };
  const auto result=inspectChain(table,gpu,lookup,failedTranslation);
  TEST_REQUIRE(result.q[1]==3 && result.q[2]==3*fail+2 && result.q[3]==fail);
  TEST_REQUIRE(result.q[4]==phys[0] && result.q[5]==0 && calls==fail+1);
  TEST_REQUIRE(result.rows[fail][3]==0 && result.rows[fail][4]==0 && result.rows[fail][5]==0);
  for(unsigned i=0;i<fail;++i)TEST_REQUIRE(result.rows[i][3]==phys[i]);
 }
 // A successful but different translation must still report a mismatch.
 auto differentTranslation=[&](uint64_t address,uint64_t &value) {
  if(!translate(address,value))return false;
  if(address==pages[1])value+=4096;
  return true;
 };
 const auto mismatch=inspectChain(table,gpu,lookup,differentTranslation);
 TEST_REQUIRE(mismatch.q[1]==0 && mismatch.q[6]==(1ULL<<1));
 TEST_REQUIRE(mismatch.rows[1][3]==phys[1]+4096);
 // A failed reader can modify its output. A failed field must remain unknown,
 // successful preceding fields and the exact read count must survive.
 for(unsigned fail=0;fail<softwareReads.size();++fail) {
  observed.clear();
  auto shortRead=[&](uint64_t address,uint64_t &value) {
   observed.push_back(address);
   if(address==softwareReads[fail]) {value=0xDEADBEEFULL;return false;}
   return lookup(address,value);
  };
  const auto result=inspect(table,gpu,shortRead);
  TEST_REQUIRE(result.status==1 && result.reads==fail && observed.size()==fail+1);
  TEST_REQUIRE(result.rootPhysical==(fail>2?phys[0]:0));
  TEST_REQUIRE(result.pte==0 && result.pteAddress==0 && result.physical==0);
  for(unsigned i=0;i<4;++i) {
   constexpr unsigned completed[]{0,3,5,7};
   TEST_REQUIRE(result.descriptors[i]==(fail>completed[i]?descriptors[i]:0));
  }
 }
 // Missing/nonpresent leaf retains a successfully observed root.
 memory[leafAddress]=0;
 auto missing=inspect(table,gpu,lookup);
 TEST_REQUIRE(missing.status==4 && missing.rootPhysical==phys[0] && missing.physical==0);
 memory[leafAddress]=leaf;
 // The first scalar's entire eight-byte span must fit in the address space.
 auto forbidden=[](uint64_t,uint64_t &)->bool {std::abort();};
 TEST_REQUIRE(inspect(UINT64_MAX-0x40-6,gpu,forbidden).status==1);
 TEST_REQUIRE(inspect(UINT64_MAX-0x40+1,gpu,forbidden).status==1);
 TEST_REQUIRE(inspect(table,0x800000000000ULL,forbidden).status==2);
 // Last fully representable scalar is admitted; the next field would wrap.
 observed.clear();
 auto boundary=[&](uint64_t address,uint64_t &value) {
  observed.push_back(address);value=descriptors[0];return true;
 };
 auto edge=inspect(UINT64_MAX-0x40-7,gpu,boundary);
 TEST_REQUIRE(edge.status==1 && edge.reads==1 && observed.size()==1);
 TEST_REQUIRE(observed.front()==UINT64_MAX-7);
 // Fail a hardware-entry read after a successful software walk.
 auto chainRead=[&](uint64_t address,uint64_t &value) {
  if(address==pages[0]+((gpu>>39)&511)*8) {value=0xDEADBEEFULL;return false;}
  return lookup(address,value);
 };
 auto failed=inspectChain(table,gpu,chainRead,translate);
 TEST_REQUIRE(failed.q[1]==4 && failed.q[2]==2 && failed.q[3]==0);
 TEST_REQUIRE(failed.rows[0][5]==0 && failed.rows[0][4]==0);
 puts("PASS PPGTT read bounds, partial failures, preserved root, ordered software and hardware walks");
}
