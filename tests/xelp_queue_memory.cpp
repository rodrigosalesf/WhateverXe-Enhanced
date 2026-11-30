#include "../WhateverXe/kern_xelp_queue_memory.hpp"
#include "test_check.hpp"
#include <algorithm>
#include <cstddef>
#include <type_traits>
#include <cstring>
#include <vector>
int main() {
 using namespace XELPQueueMemory;
 std::vector<uint8_t> b(4096),s(256);
 // Both the source extent and the destination range are explicit.
 auto put=[](std::vector<uint8_t> &buf,std::size_t off,const auto &src){
  static_assert(std::is_trivially_copyable<typename std::remove_reference<decltype(src)>::type>::value,"fixture copy");
  TEST_REQUIRE(off<=buf.size() && sizeof(src)<=buf.size()-off);
  std::copy_n(reinterpret_cast<const uint8_t *>(&src),sizeof(src),buf.data()+off);
 };
 auto word=[&](unsigned o,uint32_t v){put(b,o,v);};
 word(0x514,0x61010014);word(0x61C,0x782A0000);word(0x8F8,0x782A0000);
 word(0x674,0x78080003);word(0x930,0x78080003);
 word(0x7A8,0x7B000008);word(0x7B0,3);word(0x7B8,1);word(0x950,0x7B000008);word(0x958,3);word(0x960,1);word(0xA84,0x05000000);
 word(0x53C,0x46681461);word(0x524,0x46801441);word(0x52C,0x46881441);word(0x554,0x468D1441);
 word(0x67C,0x46671000);word(0x938,0x46671060);word(0x620,0x40);word(0x8FC,0x60);
 const uint32_t bases[] {0x43393000,0x44514000,0x44514000,0x43C53100};
 for(unsigned i=0;i<4;++i){const uint32_t v[16] {(i==0 || i==3)?0x20094000U:0x20097000U,
   (i==0 || i==2)?0xCA000000U:0x8A000000U,0x03FF01FF,0x1FFF,0,0,0,0x09770000,bases[i],0,0,0,0,0,0,0};put(s,std::size_t{i}*64,v);}
 Program p;TEST_REQUIRE(program(b.data(),b.size(),p));
 TEST_REQUIRE(p.instruction==0x46681000 && p.surface==0x46801000 && p.vertex==0x46671000);
 TEST_REQUIRE(!program(b.data(),2695,p));TEST_REQUIRE(program(b.data(),2696,p));
 const Program saved=p;
 TEST_REQUIRE(!program(nullptr,b.size(),p) && !memcmp(&p,&saved,sizeof(p)));
 auto mutate=[&](unsigned o,uint32_t value){auto copy=b;put(copy,o,value);TEST_REQUIRE(!program(copy.data(),copy.size(),p));TEST_REQUIRE(!memcmp(&p,&saved,sizeof(p)));};
 mutate(0x514,0x61010013);mutate(0x8DC,0x05000000);mutate(0x7B0,0);mutate(0x8FC,0x40);mutate(0x938,0x46671100);
 uint64_t gpu[4];TEST_REQUIRE(surfaces(s.data(),s.size(),gpu));TEST_REQUIRE(gpu[0]==0x43393000 && gpu[1]==0x44514000 && gpu[3]==0x43C53100);
 TEST_REQUIRE(!surfaces(s.data(),255,gpu));auto copy=s;copy[0x20]=1;TEST_REQUIRE(!surfaces(copy.data(),copy.size(),gpu));
 copy=s;copy[0xA2]^=1;TEST_REQUIRE(!surfaces(copy.data(),copy.size(),gpu));
 const uint64_t expectedGpu[4] {bases[0],bases[1],bases[2],bases[3]};
 TEST_REQUIRE(!memcmp(gpu,expectedGpu,sizeof(gpu)));
 TEST_REQUIRE(!surfaces(nullptr,s.size(),gpu) && !memcmp(gpu,expectedGpu,sizeof(gpu)));
 TEST_REQUIRE(!surfaces(s.data(),s.size(),nullptr));
 // A late producer mismatch must not publish a partially decoded address.
 copy=s;uint32_t different=bases[2]+0x1000;put(copy,std::size_t{2}*64+32,different);
 TEST_REQUIRE(!surfaces(copy.data(),copy.size(),gpu) && !memcmp(gpu,expectedGpu,sizeof(gpu)));
 mutate(0x554,0); // late invalid bindless address; keep prior complete result.
 // Exercise high address words on each independently validated base. The
 // rejected candidate must not publish any partial state to the caller.
 for(unsigned offset : {0x540U,0x528U,0x530U,0x558U})
  mutate(offset,0x8000U);
 // Check the 47-bit aperture guard with a matching upload/readback alias.
 copy=s;
 const uint32_t high=0x8000U;
 put(copy,64+36,high);
 put(copy,128+36,high);
 const bool outside=surfaces(copy.data(),copy.size(),gpu);
 TEST_REQUIRE(!outside && !memcmp(gpu,expectedGpu,sizeof(gpu)));
}
