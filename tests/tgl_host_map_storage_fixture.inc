#include "test_check.hpp"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#define arrsize(x) (sizeof(x)/sizeof((x)[0]))
#include "records.inc"
using Bytes=std::vector<uint8_t>;
struct OSSerialize {Bytes bytes;};
static unsigned liveObjects=0;
static size_t byteLimit=SIZE_MAX;
struct Append {size_t offset;uintptr_t source;unsigned bytes;};
static std::vector<Append> appends;
struct OSData {
 Bytes bytes;
 static OSData *withCapacity(size_t size){auto p=new OSData;++liveObjects;p->bytes.reserve(size);return p;}
 bool appendBytes(const void *ptr,unsigned int n){if(n>byteLimit || bytes.size()>byteLimit-n)return false;appends.push_back({bytes.size(),reinterpret_cast<uintptr_t>(ptr),n});if(!ptr){bytes.insert(bytes.end(),n,uint8_t{0});return true;}auto p=static_cast<const uint8_t *>(ptr);bytes.insert(bytes.end(),p,p+n);return true;}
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
#include "publishers.inc"
static uint64_t word(const Bytes &bytes,size_t off){TEST_REQUIRE(off<=bytes.size() && bytes.size()-off>=8);uint64_t v;memcpy(&v,bytes.data()+off,8);return v;}
int main(){
 // All 1024 records stay available; only the unused backing words disappear.
 TEST_REQUIRE(arrsize(tglHost.map)==1024);
 TEST_REQUIRE(sizeof(tglHost.map[0])==136);
 TEST_REQUIRE(sizeof(tglHost.map)==139264);
 TEST_REQUIRE(sizeof(TGLHostRecord)*1024-sizeof(tglHost.map)==917504);
 TEST_REQUIRE(sizeof(tglHost.csb[0])==520 && sizeof(tglHost.wait[0])==520);
 TEST_REQUIRE(sizeof(tglHost.irq[0][0])==136 && sizeof(tglFBIRQ[0][0])==264);
 TEST_REQUIRE(sizeof(TGLHostRecord)*(1024+128+96+112)-sizeof(tglHost.csb)-sizeof(tglHost.wait)-sizeof(tglHost.irq)-sizeof(tglFBIRQ)==761856);
 tglHost.maps=1025;
 for(unsigned i=0;i<arrsize(tglHost.map);++i){
  auto &r=tglHost.map[i];for(unsigned j=0;j<16;++j)r.q[j]=uint64_t(i+1)*100+j;
  __atomic_store_n(&r.ready,i%3,__ATOMIC_RELEASE);
 }
 // Other groups retain their original capacity, record widths and paired semantics.
 tglHost.submits=1;tglHost.waits=129;tglHost.csbs=1025;
 for(unsigned j=0;j<128;++j)tglHost.submit[0].q[j]=j+1;
 tglHost.submit[0].ready=2;
 auto populate=[](auto &records,unsigned words){for(unsigned i=0;i<arrsize(records);++i){for(unsigned j=0;j<words;++j)records[i].q[j]=uint64_t(i+1)*100+j;__atomic_store_n(&records[i].ready,i%3,__ATOMIC_RELEASE);}};
 populate(tglHost.wait,64);
 // The native CSB writer publishes the prefix before the handler returns.
 // Simulate a partially written suffix, then a separately published suffix.
 for(unsigned i=0;i<arrsize(tglHost.csb);++i){
  auto &r=tglHost.csb[i];for(unsigned j=0;j<51;++j)r.q[j]=uint64_t(i+1)*100+j;
  __atomic_store_n(&r.q[51],uint64_t(i%3==2),__ATOMIC_RELEASE);
  __atomic_store_n(&r.ready,uint32_t(i%3!=0),__ATOMIC_RELEASE);
 }
 for(unsigned k=0;k<3;++k){tglHost.irqCount[k]=33;populate(tglHost.irq[k],16);}
 for(unsigned k=0;k<7;++k){tglFBIRQCount[k]=17;populate(tglFBIRQ[k],32);}
 OSSerialize out;TEST_REQUIRE(tglIRQLiveSerialize(nullptr,nullptr,&out));TEST_REQUIRE(!liveObjects);
 constexpr size_t mapOffset=128+7*16*(8+32*8)+128*(8+96*8)+3*32*(8+16*8)+128*(8+128*8)+128*(8+64*8)+1024*(8+64*8);
 constexpr size_t submitOffset=128+7*16*(8+32*8)+128*(8+96*8)+3*32*(8+16*8);
 constexpr size_t waitOffset=submitOffset+128*(8+128*8);
 TEST_REQUIRE(out.bytes.size()==mapOffset+1024*(8+16*8));
 TEST_REQUIRE(word(out.bytes,0)==4 && word(out.bytes,15*8)==1025);
 TEST_REQUIRE(word(out.bytes,submitOffset)==2);
 for(unsigned j=0;j<128;++j)TEST_REQUIRE(word(out.bytes,submitOffset+8+j*8)==j+1);
 auto verifyGroup=[&](size_t offset,unsigned count,unsigned words,bool paired){
  for(unsigned i=0;i<count;++i){const size_t off=offset+i*(8+words*8);const unsigned ready=i%3;TEST_REQUIRE(word(out.bytes,off)==ready);
   for(unsigned j=0;j<words;++j)TEST_REQUIRE(word(out.bytes,off+8+j*8)==(ready && (!paired || ready==2 || j<words/2)?uint64_t(i+1)*100+j:0));}
 };
 verifyGroup(waitOffset,128,64,true);
 constexpr size_t csbOffset=waitOffset+128*(8+64*8);
 auto csbValue=[](unsigned i,unsigned j)->uint64_t {
  if(i%3==0 || j>=52)return 0;
  if(j<45)return uint64_t(i+1)*100+j;
  if(i%3!=2)return 0;
  return j==51?1:uint64_t(i+1)*100+j;
 };
 for(unsigned i=0;i<1024;++i){
  const size_t off=csbOffset+i*(8+64*8);
  TEST_REQUIRE(word(out.bytes,off)==unsigned(i%3!=0));
  for(unsigned j=0;j<64;++j)TEST_REQUIRE(word(out.bytes,off+8+j*8)==csbValue(i,j));
 }
 for(unsigned k=0;k<7;++k)verifyGroup(128+k*16*(8+32*8),16,32,true);
 for(unsigned k=0;k<3;++k)verifyGroup(submitOffset-3*32*(8+16*8)+k*32*(8+16*8),32,16,false);
 for(unsigned i=0;i<1024;++i){
  const size_t off=mapOffset+i*(8+16*8);
  TEST_REQUIRE(word(out.bytes,off)==i%3);
  for(unsigned j=0;j<16;++j)TEST_REQUIRE(word(out.bytes,off+8+j*8)==(i%3?uint64_t(i+1)*100+j:0));
 }
 // The immutable groups append directly, or use OSData's zero-fill contract.
 // No temporary record copy; all other groups retain their existing behavior.
 auto checkDirect=[&](size_t offset,const auto &records){
  for(unsigned i=0;i<arrsize(records);++i){
   const auto &r=records[i];const size_t pos=offset+i*(8+sizeof(r.q))+8;
   bool found=false;
   for(const auto &a:appends)if(a.offset==pos){
    TEST_REQUIRE(!found && a.bytes==sizeof(r.q));found=true;
    TEST_REQUIRE(a.source==(r.ready?reinterpret_cast<uintptr_t>(r.q):uintptr_t{0}));
   }
   TEST_REQUIRE(found);
  }
 };
 checkDirect(mapOffset,tglHost.map);
 for(unsigned k=0;k<3;++k)checkDirect(submitOffset-3*32*(8+16*8)+k*32*(8+16*8),tglHost.irq[k]);
 // Header, zero-fill and published-payload failures propagate and release.
 constexpr size_t irqOffset=submitOffset-3*32*(8+16*8);
 for(size_t limit:{mapOffset,mapOffset+8,mapOffset+136+8,irqOffset,irqOffset+8,irqOffset+136+8}){byteLimit=limit;OSSerialize failed;TEST_REQUIRE(!tglIRQLiveSerialize(nullptr,nullptr,&failed));TEST_REQUIRE(!liveObjects && failed.bytes.empty());}
 byteLimit=SIZE_MAX;
 tglHostPublish();auto &props=IORegistryEntry::getRegistryRoot()->properties;
 TEST_REQUIRE(props.at("TGLHostSubmit0").size()==1024);
 auto verifyProperty=[&](const std::string &prefix,unsigned count,unsigned limit,unsigned words,bool paired,bool completedOnly){
  for(unsigned i=0;i<count;++i){const auto key=prefix+std::to_string(i);const unsigned ready=i%3;
   if(i>=limit || !ready || (completedOnly && ready!=2))TEST_REQUIRE(!props.count(key));
   else {const auto &bytes=props.at(key);const unsigned n=paired && ready==1?words/2:words;TEST_REQUIRE(bytes.size()==n*8);for(unsigned j=0;j<n;++j)TEST_REQUIRE(word(bytes,j*8)==uint64_t(i+1)*100+j);}}
 };
 verifyProperty("TGLHostWait",128,16,64,true,false);
 for(unsigned i=0;i<1024;++i){
  const auto key="TGLHostCSB"+std::to_string(i);
  if(i>=256 || i%3==0)TEST_REQUIRE(!props.count(key));
  else {const auto &bytes=props.at(key);TEST_REQUIRE(bytes.size()==64*8);
   for(unsigned j=0;j<64;++j)TEST_REQUIRE(word(bytes,j*8)==csbValue(i,j));}
 }
 for(unsigned k=0;k<3;++k)verifyProperty("TGLHostIRQ"+std::to_string(k)+"_",32,32,16,false,false);
 for(unsigned k=0;k<7;++k)verifyProperty("TGLFBIRQ"+std::to_string(k)+"_",16,16,32,false,true);
 for(unsigned i=0;i<1024;++i){
  auto key="TGLHostMap"+std::to_string(i);
  if(i>=256 || i%3==0)TEST_REQUIRE(!props.count(key));
  else {const auto &bytes=props.at(key);TEST_REQUIRE(bytes.size()==128);for(unsigned j=0;j<16;++j)TEST_REQUIRE(word(bytes,j*8)==uint64_t(i+1)*100+j);}
 }
 props.clear();tglHost.startupDone=true;tglHostPublish();TEST_REQUIRE(props.empty());
}
