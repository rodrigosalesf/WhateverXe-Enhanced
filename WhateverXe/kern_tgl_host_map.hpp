// Bounded startup GGTT receipt lookup. No mapping ownership or PTE writes.
#pragma once
#include <stdint.h>
namespace TGLHostMap {
constexpr unsigned MaxPages=64,MaxRecords=1024;
// Lookup within one published history prefix. Newest matching record wins
// even if its attributes later fail validation; never fall back to stale data.
// Read returns nullptr for an unpublished slot; records remain immutable.
template<class Read> bool select(uint64_t gpu,unsigned pages,unsigned count,Read loadRecord,uint16_t (&selected)[MaxPages]) {
    for(auto &index:selected)index=0;
    if(!pages || pages>MaxPages || (gpu&4095) || gpu>0x100000000ULL-uint64_t(pages)*4096 || count>MaxRecords)return false;
    unsigned remaining=pages;
    unsigned lower=0,upper=pages;
    unsigned coveredFirst=0,coveredEnd=0;
    for(unsigned i=count;i && remaining;--i) {
        const auto m=loadRecord(i-1);if(!m || !m[1])continue;
        unsigned first=lower;
        const uint64_t lowAddress=gpu+uint64_t(lower)*4096;
        if(m[0]>lowAddress) {
            const uint64_t delta=m[0]-gpu;
            if(delta>uint64_t(upper-1)*4096)continue;
            first=static_cast<unsigned>((delta+4095)/4096);
        }
        // Compute the covered half-open interval once. Subtract from the
        // length rather than adding start+length (which may overflow).
        const uint64_t g=gpu+uint64_t(first)*4096;
        if(g<m[0] || g-m[0]>=m[1])continue;
        unsigned j=first;
        const uint64_t available=m[1]-(g-m[0]);
        if(available<=4096) {
            if(!selected[j]) {selected[j]=static_cast<uint16_t>(i);--remaining;}
            ++j;
        } else {
            const uint64_t span=(available-1)/4096;
            const unsigned end=span>=upper-first-1 ? upper : first+1+static_cast<unsigned>(span);
            // Every page in the last fully visited interior interval is
            // resolved permanently within this immutable history prefix.
            // Skip only contained intervals. Partial overlaps still scan.
            if(first>=coveredFirst && end<=coveredEnd)continue;
            for(;j<end;++j) {
                if(!selected[j]) {selected[j]=static_cast<uint16_t>(i);--remaining;}
            }
            if(first>lower && end<upper) {coveredFirst=first;coveredEnd=end;}
        }
        // Older records cannot replace a resolved prefix or suffix.
        // A nonzero remaining count guarantees both scans stop in bounds.
        if(remaining) {
            if(first==lower)while(selected[lower])++lower;
            if(j==upper)while(selected[upper-1])--upper;
        }
    }
    return true;
}
}
