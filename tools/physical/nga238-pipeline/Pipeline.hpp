#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace wex::pipeline {

enum class Access { read, write };
enum class Op { load, index, constant, add, multiply, bitXor };
enum class Backend { metal, openCL };

struct Buffer {
    uint32_t metalSlot;
    Access access;
    uint32_t origin;
};

struct Node {
    Op operation;
    uint32_t a = 0;
    uint32_t b = 0;
};

struct Store {
    uint32_t buffer;
    uint32_t value;
};

// Logical buffer order maps to dense OpenCL arguments. Metal uses explicit slots.
// One invocation owns one index in every output. Buffers must have disjoint storage.
struct Pipeline {
    std::vector<Buffer> buffers;
    uint32_t metalCountSlot;
    std::vector<Node> nodes;
    std::vector<Store> stores;
};

void validate(const Pipeline &pipeline);
void validateExtents(const Pipeline &pipeline, uint32_t count, const std::vector<std::size_t> &wordCounts);
std::string lower(const Pipeline &pipeline, Backend backend);
Pipeline stencilAndResidual();

} // namespace wex::pipeline
