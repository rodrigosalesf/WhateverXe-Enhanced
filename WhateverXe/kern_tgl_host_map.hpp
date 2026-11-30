// Bounded startup GGTT receipt lookup. No mapping ownership or PTE writes.
#pragma once
#include <stdint.h>
namespace TGLHostMap {
constexpr unsigned MaxPages=64,MaxRecords=1024;
// Lookup within one published history prefix. Newest matching record wins
// even if its attributes later fail validation; never fall back to stale data.
// Read returns nullptr for an unpublished slot; records remain immutable.
template<class Read> bool select(uint64_t gpu,unsigned pages,unsigned count,Read read,uint16_t (&selected)[MaxPages]) {
    for(auto &index:selected)index=0;
    if(!pages || pages>MaxPages || (gpu&4095) || gpu>0x100000000ULL-uint64_t(pages)*4096 || count>MaxRecords)return false;
    unsigned remaining=pages;
    unsigned upper=pages;
    for(unsigned i=count;i && remaining;--i) {
        const auto m=read(i-1);if(!m || !m[1])continue;
        unsigned first=0;
        if(m[0]>gpu) {
            const uint64_t delta=m[0]-gpu;
            if(delta>uint64_t(upper-1)*4096)continue;
            first=static_cast<unsigned>((delta+4095)/4096);
        }
        unsigned j=first;
        for(;j<upper;++j) {
            const uint64_t g=gpu+uint64_t(j)*4096;
            if(g<m[0] || g-m[0]>=m[1])break;
            if(!selected[j]) {selected[j]=static_cast<uint16_t>(i);--remaining;}
        }
        // The selected suffix cannot be changed by older history records.
        // If any page remains, upper is positive and bounds every unresolved page.
        if(j==upper && remaining)while(selected[upper-1])--upper;
    }
    return true;
}
}
