#include "kern_tgl_host_map.hpp"
#include <array>
#include "test_check.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>

using Row=std::array<uint64_t,2>;
using Rows=std::array<Row,TGLHostMap::MaxRecords>;
constexpr uint64_t Base=0x40200000;
// Independent page-first oracle: preserve newest published record, even when
// unaligned/short. Attribute validation belongs to the caller, not selection.
template<class Read>
void verify(uint64_t gpu,unsigned pages,unsigned count,Read loadRecord) {
    TEST_REQUIRE(pages > 0 && pages <= TGLHostMap::MaxPages);
    TEST_REQUIRE(count <= TGLHostMap::MaxRecords);
    uint16_t selected[64];
    unsigned visits=0;
    TEST_REQUIRE(TGLHostMap::select(gpu,pages,count,[&](unsigned i){TEST_REQUIRE(i<count);++visits;return loadRecord(i);},selected));
    TEST_REQUIRE(visits<=count);
    for(unsigned j=0;j<64;++j) {
        unsigned expected=0;
        if(j<pages) {
            const uint64_t g=gpu+uint64_t(j)*4096;
            for(unsigned i=count;i;--i) {
                const auto m=loadRecord(i-1);
                if(m && g>=m[0] && g-m[0]<m[1]) {expected=i;break;}
            }
        }
        TEST_REQUIRE(selected[j]==expected);
    }
}
int main(int argc,char **argv) {
    // Invalid bounds must be rejected before the record callback runs.
    uint16_t invalid[64]{};
    auto noRead=[](unsigned)->const uint64_t * {TEST_REQUIRE(false);return nullptr;};
    TEST_REQUIRE(!TGLHostMap::select(Base,65,1,noRead,invalid));
    TEST_REQUIRE(!TGLHostMap::select(Base,1,1025,noRead,invalid));
    TEST_REQUIRE(!TGLHostMap::select(Base+1,1,1,noRead,invalid));
    Rows rows{};
    for(auto &row:rows)row={Base+4096,63*4096};
    auto loadRecord=[&](unsigned i){return rows.at(i).data();};
    // An unresolved first page with a fully covered suffix must still find
    // its oldest matching record; no fallback from the newer suffix.
    verify(Base,64,1024,loadRecord);
    rows[0]={Base,64*4096};
    verify(Base,64,1024,loadRecord);
    rows[0]={Base,1};
    verify(Base,64,1024,loadRecord);
    // Mirror the suffix-heavy regression and leave a hole between two
    // resolved ends. Older records must still fill the exact missing pages.
    for(auto &row:rows)row={Base,31*4096};
    verify(Base,64,1024,loadRecord);
    rows[0]={Base+31*4096,33*4096};
    verify(Base,64,1024,loadRecord);
    for(auto &row:rows)row={Base,31*4096};
    rows[1023]={Base+33*4096,31*4096};
    verify(Base,64,1024,loadRecord);
    rows[0]={Base+31*4096,8192};
    verify(Base,64,1024,loadRecord);
    for(unsigned n=1;n<=64;++n) {
        rows[0]={Base,64*4096};
        rows[1]={Base+uint64_t(n-1)*4096,1};
        verify(Base,n,2,loadRecord);
    }
    // Interior overlap: both outer pages unresolved, so the trimmed interval
    // cannot hide the large middle. Exercise one-page/half-open boundaries.
    for(auto &row:rows)row={Base+4096,62*4096};
    verify(Base,64,1024,loadRecord);
    // A fully covered interior interval may be skipped only for a subset.
    // Partial overlaps must resolve new pages; older intervals cannot replace
    // newer selections or hide unresolved pages at either boundary.
    rows[1022]={Base+2*4096,60*4096};
    rows[1021]={Base+4096,62*4096};
    rows[0]={Base,64*4096};
    verify(Base,64,1024,loadRecord);
    rows[1023]={Base+16*4096,16*4096};
    rows[1022]={Base+8*4096,16*4096};
    rows[1021]={Base+24*4096,16*4096};
    rows[1020]={Base+12*4096,28*4096};
    rows[1019]={Base,8*4096};
    rows[1018]={Base+40*4096,24*4096};
    verify(Base,64,1024,loadRecord);
    for(uint64_t offset: {0ULL,1ULL,4095ULL,4096ULL,4097ULL}) {
        for(uint64_t length: {0ULL,1ULL,4095ULL,4096ULL,4097ULL,8192ULL,static_cast<unsigned long long>(UINT64_MAX)}) {
            rows[0]={Base+offset,length};
            rows[1]={Base+2*4096,1};
            verify(Base,8,2,loadRecord);
        }
    }
    rows[0]={0xfffff000,UINT64_MAX};
    verify(0xfffff000,1,1,loadRecord);
    verify(0,64,0,loadRecord);
    std::mt19937_64 rng(0x46a3);
    for(unsigned n=0;n<4000;++n) {
        const unsigned pages=1+rng()%64,count=rng()%1025;
        for(unsigned i=0;i<count;++i) {
            uint64_t start=Base-8192+rng()%(70*4096),len=rng()%(70*4096);
            if(rng()%4==0)start&=~4095ULL;
            if(rng()%13==0)len=UINT64_MAX;
            if(rng()%17==0)len=0;
            if(rng()%41==0)start=UINT64_MAX;
            rows[i]={start,len};
        }
        verify(Base,pages,count,[&](unsigned i)->const uint64_t* {return i%7?rows.at(i).data():nullptr;});
    }
    // Optional wall-clock microbenchmark. No flaky timing threshold in CI;
    // CPU-only and synthetic, not Metal/GPU latency or a CodSpeed report.
    if(argc==2 && std::strcmp(argv[1],"--benchmark")==0) {
        volatile unsigned sink=0;
        for(unsigned pattern=0;pattern<6;++pattern) {
            for(unsigned i=0;i<1024;++i) {
                if(pattern==0)rows[i]={Base,64*4096};
                if(pattern==1)rows[i]={Base+4096,63*4096};
                if(pattern==2)rows[i]={Base+uint64_t(i%64)*4096,4096};
                if(pattern==3)rows[i]={Base+64*4096,4096};
                if(pattern==4)rows[i]={Base+4096,62*4096};
                if(pattern==5)rows[i]={Base,31*4096};
            }
            const auto start=std::chrono::steady_clock::now();
            for(unsigned i=0;i<10000;++i) {
                uint16_t selected[64];
                if(!TGLHostMap::select(Base,64,1024,loadRecord,selected))return 1;
                sink+=selected[i%64];
            }
            const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            std::printf("pattern=%u iterations=10000 elapsed_ms=%.3f\n",pattern,elapsed);
        }
        std::printf("checksum=%u\n",static_cast<unsigned>(sink));
    }
}
