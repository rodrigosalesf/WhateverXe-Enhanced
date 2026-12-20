#include <metal_stdlib>
using namespace metal;

kernel void storeWords(device uint *output [[buffer(0)]],
                       uint index [[thread_position_in_grid]]) {
    output[index] = (index * 37u) ^ 0x2320u;
}

kernel void prepareGrid(device uint *args [[buffer(0)]]) {
    args[0] = 2;
    args[1] = 1;
    args[2] = 1;
}

struct OutputBinding {
    device uint *output [[id(0)]];
};

kernel void storeWordsArgument(constant OutputBinding &binding [[buffer(0)]],
                               uint index [[thread_position_in_grid]]) {
    binding.output[index] = (index * 37u) ^ 0x2320u;
}
