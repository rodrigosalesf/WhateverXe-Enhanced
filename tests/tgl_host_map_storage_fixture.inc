#include "test_check.hpp"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#define arrsize(x) (sizeof(x)/sizeof((x)[0]))
#include "records.inc"
static TGLHostRecord tglFBIRQ[7][16];
static uint32_t tglFBIRQCount[7]{};
using Bytes=std::vector<uint8_t>;
struct OSSerialize {Bytes bytes;};
static unsigned liveObjects=0;
static size_t byteLimit=SIZE_MAX;
struct OSData {
 Bytes bytes;
 static OSData *withCapacity(size_t size){auto p=new OSData;++liveObjects;p->bytes.reserve(size);return p;}
 bool appendBytes(const void *ptr,size_t n){if(n>byteLimit || bytes.size()>byteLimit-n)return false;auto p=static_cast<const uint8_t *>(ptr);bytes.insert(bytes.end(),p,p+n);return true;}
 bool serialize(OSSerialize *s){s->bytes=bytes;return true;}
 void release(){--liveObjects;delete this;}
};
struct IORegistryEntry {
 std::map<std::string,Bytes> properties;
 static IORegistryEntry *getRegistryRoot(){static IORegistryEntry root;return &root;}
 // Match the kernel SDK byte-pointer contract: const storage cannot bind here.
 bool setProperty(const char *key,void *ptr,unsigned int n){auto p=static_cast<const uint8_t *>(ptr);properties[key]=Bytes(p,p+n);return true;}
 bool setProperty(const char *key,unsigned long long value,unsigned int bits){TEST_REQUIRE(bits==32);uint32_t word=static_cast<uint32_t>(value);return setProperty(key,&word,sizeof(word));}
};
static void tglFBIRQPublish(){}
#include "publishers.inc"
static uint64_t word(const Bytes &bytes,size_t off){TEST_REQUIRE(off<=bytes.size() && bytes.size()-off>=8);uint64_t v;memcpy(&v,bytes.data()+off,8);return v;}
int main(){
 // All 1024 records stay available; only the unused backing words disappear.
 TEST_REQUIRE(arrsize(tglHost.map)==1024);
 TEST_REQUIRE(sizeof(tglHost.map[0])==136);
 TEST_REQUIRE(sizeof(tglHost.map)==139264);
 TEST_REQUIRE(sizeof(TGLHostRecord)*1024-sizeof(tglHost.map)==917504);
 tglHost.maps=1025;
 for(unsigned i=0;i<arrsize(tglHost.map);++i){
  auto &r=tglHost.map[i];for(unsigned j=0;j<16;++j)r.q[j]=uint64_t(i+1)*100+j;
  __atomic_store_n(&r.ready,i%3,__ATOMIC_RELEASE);
 }
 // Other groups retain their original capacity, record widths and paired semantics.
 tglHost.submits=1;tglHost.waits=1;
 for(unsigned j=0;j<128;++j){tglHost.submit[0].q[j]=j+1;tglHost.wait[0].q[j]=j+2;}
 tglHost.submit[0].ready=2;tglHost.wait[0].ready=1;
 OSSerialize out;TEST_REQUIRE(tglIRQLiveSerialize(nullptr,nullptr,&out));TEST_REQUIRE(!liveObjects);
 constexpr size_t mapOffset=128+7*16*(8+32*8)+128*(8+96*8)+3*32*(8+16*8)+128*(8+128*8)+128*(8+64*8)+1024*(8+64*8);
 constexpr size_t submitOffset=128+7*16*(8+32*8)+128*(8+96*8)+3*32*(8+16*8);
 constexpr size_t waitOffset=submitOffset+128*(8+128*8);
 TEST_REQUIRE(out.bytes.size()==mapOffset+1024*(8+16*8));
 TEST_REQUIRE(word(out.bytes,0)==4 && word(out.bytes,15*8)==1025);
 TEST_REQUIRE(word(out.bytes,submitOffset)==2 && word(out.bytes,waitOffset)==1);
 for(unsigned j=0;j<128;++j)TEST_REQUIRE(word(out.bytes,submitOffset+8+j*8)==j+1);
 for(unsigned j=0;j<64;++j)TEST_REQUIRE(word(out.bytes,waitOffset+8+j*8)==(j<32?j+2:0));
 for(unsigned i=0;i<1024;++i){
  const size_t off=mapOffset+i*(8+16*8);
  TEST_REQUIRE(word(out.bytes,off)==i%3);
  for(unsigned j=0;j<16;++j)TEST_REQUIRE(word(out.bytes,off+8+j*8)==(i%3?uint64_t(i+1)*100+j:0));
 }
 // Both header and payload append failures in the compact map path propagate.
 for(size_t limit:{mapOffset,mapOffset+8}){byteLimit=limit;OSSerialize failed;TEST_REQUIRE(!tglIRQLiveSerialize(nullptr,nullptr,&failed));TEST_REQUIRE(!liveObjects && failed.bytes.empty());}
 byteLimit=SIZE_MAX;
 tglHostPublish();auto &props=IORegistryEntry::getRegistryRoot()->properties;
 TEST_REQUIRE(props.at("TGLHostSubmit0").size()==1024 && props.at("TGLHostWait0").size()==256);
 for(unsigned i=0;i<1024;++i){
  auto key="TGLHostMap"+std::to_string(i);
  if(i>=256 || i%3==0)TEST_REQUIRE(!props.count(key));
  else {const auto &bytes=props.at(key);TEST_REQUIRE(bytes.size()==128);for(unsigned j=0;j<16;++j)TEST_REQUIRE(word(bytes,j*8)==uint64_t(i+1)*100+j);}
 }
 props.clear();tglHost.startupDone=true;tglHostPublish();TEST_REQUIRE(props.empty());
}
