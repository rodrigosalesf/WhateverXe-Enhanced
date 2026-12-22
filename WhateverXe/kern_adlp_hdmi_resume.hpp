// Opt-in native reprobe policy for an HDMI route owned before system sleep.
// The owner lock serializes all Epoch accesses. No MMIO or IOKit calls here.
#ifndef KERN_ADLP_HDMI_RESUME_HPP
#define KERN_ADLP_HDMI_RESUME_HPP
#include <stdint.h>

namespace ADLPHDMIResume {
struct Epoch {
    uint32_t armed {}, before[3] {}, requested {};
    bool arm(unsigned slot,uint32_t generation,bool activeHDMI) {
        if(slot>=3)return false;
        if(!activeHDMI){armed&=~(1U<<slot);return false;}
        armed|=1U<<slot;before[slot]=generation;return true;
    }
    bool eligible(unsigned slot,uint32_t generation,bool ready) const {
        return ready && slot<3 && (armed&(1U<<slot)) && generation &&
            before[slot]!=generation && requested!=generation;
    }
    void consume(uint32_t generation) {
        requested=generation;armed=0;
    }
    bool current(uint32_t generation,bool ready) const {
        return ready && generation && requested==generation && !armed;
    }
};
// Use only the digital HDMI codec on the admitted external connector.
// A native property with no codec must not be converted into an audio endpoint.
inline bool pinPublication(uint32_t connector,uint8_t address,bool mmioEnabled) {
    return mmioEnabled && connector==0x800U && address==2;
}
} // namespace ADLPHDMIResume
#endif
