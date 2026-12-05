#include "kern_tgl_context_cache.hpp"
#include "test_check.hpp"
#include <array>
#include <algorithm>
#include <sys/mman.h>
#include <unistd.h>
int main() {
 // A rejected word store must leave every surrounding byte untouched.
 std::array<uint8_t,8> bounded{};bounded.fill(0xA5);const auto untouched=bounded;
 TEST_REQUIRE(!TGLContextCache::storeWord(bounded.data(),bounded.size(),5,0x12345678));
 TEST_REQUIRE(!TGLContextCache::storeWord(bounded.data(),bounded.size(),SIZE_MAX,0));
 TEST_REQUIRE(!TGLContextCache::storeWord(nullptr,bounded.size(),0,0));
 TEST_REQUIRE(bounded==untouched);
 TEST_REQUIRE(TGLContextCache::storeWord(bounded.data(),bounded.size(),4,0x12345678));
 uint32_t word=0;memcpy(&word,bounded.data()+4,sizeof(word));
 TEST_REQUIRE(word==0x12345678 && bounded[3]==0xA5);
 std::array<uint8_t,81920> image{},before{};std::array<uint8_t,8192> page{};
 const uint64_t gpu=0x402b3000;const uint32_t fields[]={0x21C0,uint32_t(gpu|5),0x21C4,0,0x21C8,0};
 memcpy(image.data()+0x1048,fields,sizeof(fields));before=image;
 TEST_REQUIRE(TGLContextCache::install(image.data(),image.size(),gpu));
 for(size_t i=0;i<image.size();++i)if((i<0x1054||i>=0x1058)&&(i<0x105C||i>=0x1060))TEST_REQUIRE(image[i]==before[i]);
 auto installed=image;TEST_REQUIRE(TGLContextCache::install(image.data(),image.size(),gpu));TEST_REQUIRE(image==installed);
 // Verify idempotence with an actual read-only mapping: even an identical
 // store is a fault. Test the two accepted partially populated states too.
 const size_t bytes=0x1060;
 auto mapped=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
 TEST_REQUIRE(mapped!=MAP_FAILED && bytes<=installed.size());
 // The mapping and source extent were both validated above. Copy only
 // the initialized prefix before changing the mapping to read-only.
 std::copy_n(installed.begin(),bytes,static_cast<uint8_t *>(mapped));
 TEST_REQUIRE(mprotect(mapped,bytes,PROT_READ)==0);
 TEST_REQUIRE(TGLContextCache::install(mapped,bytes,gpu));
 TEST_REQUIRE(!memcmp(mapped,installed.data(),bytes));
 TEST_REQUIRE(munmap(mapped,bytes)==0);
 for(unsigned field:{3U,5U}) {
  image=installed;TEST_REQUIRE(TGLContextCache::storeWord(image.data(),image.size(),0x1048+field*4,0));
  TEST_REQUIRE(TGLContextCache::install(image.data(),image.size(),gpu) && image==installed);
 }
 // Verify the exact minimum image extent and highest permitted GGTT base,
 // including unaligned CPU storage (all fields are copied as bytes).
 std::array<uint8_t,0x1062> edge{};edge.front()=0x5a;edge.back()=0xa5;
 const uint64_t maxGPU=0xFFFFE000ULL;
 const uint32_t maxFields[]={0x21C0,uint32_t(maxGPU|5),0x21C4,0,0x21C8,0};
 for(size_t i=0;i<sizeof(maxFields)/sizeof(maxFields[0]);++i)
  TEST_REQUIRE(TGLContextCache::storeWord(edge.data()+1,bytes,0x1048+i*4,maxFields[i]));
 TEST_REQUIRE(TGLContextCache::install(edge.data()+1,bytes,maxGPU));
 uint32_t maxPointer=0;
 TEST_REQUIRE(edge.size()>=1+0x1054+sizeof(maxPointer));
 memcpy(&maxPointer,edge.data()+1+0x1054,sizeof(maxPointer));
 TEST_REQUIRE(maxPointer==0xFFFFF001U && edge.front()==0x5a && edge.back()==0xa5);
 TEST_REQUIRE(!TGLContextCache::install(nullptr,bytes,gpu));
 for(unsigned field:{0U,1U,2U,3U,4U,5U}) {
  image=before;TEST_REQUIRE(TGLContextCache::storeWord(image.data(),image.size(),0x1048+field*4,0x12345678));auto copy=image;
  TEST_REQUIRE(!TGLContextCache::install(image.data(),image.size(),gpu));TEST_REQUIRE(image==copy);
 }
 for(uint64_t bad:{0ULL,0x402b3001ULL,0xFFFFF000ULL,0x100000000ULL})TEST_REQUIRE(!TGLContextCache::install(before.data(),before.size(),bad));
 TEST_REQUIRE(!TGLContextCache::install(before.data(),0x105F,gpu));
 page.fill(0xA5);TGLContextCache::batch(page.data());uint32_t words[16];memcpy(words,page.data()+4096,64);
 TEST_REQUIRE(words[0]==0x11000001 && words[1]==0x20D8 && words[2]==0x00400040);
 for(unsigned i=3;i<16;++i)TEST_REQUIRE(!words[i]);
 for(unsigned i=0;i<8192;++i)if(i<4096||i>=4160)TEST_REQUIRE(page[i]==0xA5);
 for(uint32_t old=0;old<65536;++old)TEST_REQUIRE(((old&~(words[2]>>16))|(words[2]&0xffff))==(old|0x40));
}
