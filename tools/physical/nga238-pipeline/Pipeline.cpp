#include "Pipeline.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace wex::pipeline {
namespace {
constexpr size_t MaxBuffers = 8;
constexpr size_t MaxNodes = 32;
constexpr uint32_t MetalSlots = 31;

std::string variable(size_t index) { return "v" + std::to_string(index); }
std::string buffer(size_t index) { return "buf" + std::to_string(index); }
std::string number(uint32_t value) { return std::to_string(value) + "u"; }

void require(bool condition, const char *message) {
    if (!condition) throw std::invalid_argument(message);
}

void claim(std::array<bool, MetalSlots> &slots, uint32_t slot) {
    require(slot < slots.size() && !slots[slot], "duplicate or invalid Metal binding");
    slots[slot] = true;
}

std::string expression(const Pipeline &pipeline, const Node &node) {
    const auto [op, a, b] = node;
    switch (op) {
        case Op::load: return buffer(a) + "[i + " + number(pipeline.buffers[a].origin + b) + "]";
        case Op::index: return "i";
        case Op::constant: return number(a);
        case Op::add: return variable(a) + " + " + variable(b);
        case Op::multiply: return variable(a) + " * " + variable(b);
        case Op::bitXor: return variable(a) + " ^ " + variable(b);
    }
    throw std::invalid_argument("unsupported operation");
}
} // namespace

void validate(const Pipeline &pipeline) {
    require(!pipeline.buffers.empty() && pipeline.buffers.size() <= MaxBuffers &&
            !pipeline.nodes.empty() && pipeline.nodes.size() <= MaxNodes &&
            !pipeline.stores.empty() && pipeline.stores.size() <= pipeline.buffers.size(),
            "unsupported pipeline size");
    std::array<bool, MetalSlots> slots{};
    claim(slots, pipeline.metalCountSlot);
    for (auto binding : pipeline.buffers) {
        claim(slots, binding.metalSlot);
        require(binding.access == Access::read || binding.access == Access::write, "invalid access");
    }

    std::array<bool, MaxBuffers> bound{};
    std::array<bool, MaxNodes> live{};
    for (auto store : pipeline.stores) {
        require(store.buffer < pipeline.buffers.size() && store.value < pipeline.nodes.size() &&
                pipeline.buffers[store.buffer].access == Access::write && !bound[store.buffer],
                "invalid or repeated store");
        bound[store.buffer] = true;
        live[store.value] = true;
    }

    for (size_t i = pipeline.nodes.size(); i-- > 0;) {
        require(live[i], "dead instruction");
        const auto [op, a, b] = pipeline.nodes[i];
        switch (op) {
            case Op::load:
                require(a < pipeline.buffers.size() && pipeline.buffers[a].access == Access::read &&
                        b <= UINT32_MAX - pipeline.buffers[a].origin, "invalid load");
                bound[a] = true;
                break;
            case Op::index:
                require(a == 0 && b == 0, "invalid index operands");
                break;
            case Op::constant:
                require(b == 0, "invalid constant operands");
                break;
            case Op::add:
            case Op::multiply:
            case Op::bitXor:
                require(a < i && b < i, "nonpreceding SSA operands");
                live[a] = live[b] = true;
                break;
            default:
                throw std::invalid_argument("invalid opcode");
        }
    }
    require(std::all_of(bound.begin(), bound.begin() + pipeline.buffers.size(),
                        [](bool used) { return used; }), "unbound resource");
}

void validateExtents(const Pipeline &pipeline, uint32_t count, const std::vector<size_t> &wordCounts) {
    validate(pipeline);
    require(count > 0 && wordCounts.size() == pipeline.buffers.size(), "invalid invocation dimensions");
    std::array<uint32_t, MaxBuffers> maximumOffset{};
    for (const auto &node : pipeline.nodes) {
        if (node.operation == Op::load)
            maximumOffset[node.a] = std::max(maximumOffset[node.a], node.b);
    }
    for (size_t i = 0; i < wordCounts.size(); ++i) {
        const auto begin = pipeline.buffers[i].origin + maximumOffset[i];
        require(count - 1 <= UINT32_MAX - begin &&
                uint64_t(begin) + count <= wordCounts[i], "short buffer or overflowing index");
    }
}

std::string lower(const Pipeline &pipeline, Backend backend) {
    validate(pipeline);
    require(backend == Backend::metal || backend == Backend::openCL, "unsupported backend");
    const bool metal = backend == Backend::metal;
    std::string source = metal ? "#include <metal_stdlib>\nusing namespace metal;\nkernel"
                               : "__kernel";
    source += " void wex_pipeline(";
    for (size_t i = 0; i < pipeline.buffers.size(); ++i) {
        const auto binding = pipeline.buffers[i];
        if (binding.access == Access::read) source += "const ";
        source += metal ? "device uint *" : "__global uint *";
        source += buffer(i);
        if (metal) source += " [[buffer(" + std::to_string(binding.metalSlot) + ")]]";
        source += ", ";
    }
    if (metal)
        source += "constant uint &count [[buffer(" + std::to_string(pipeline.metalCountSlot) +
                  ")]], uint i [[thread_position_in_grid]]) {\n  if (i >= count) return;\n";
    else
        source += "uint count) {\n  const size_t gid = get_global_id(0);\n"
                  "  if (gid >= (size_t)count) return;\n  const uint i = (uint)gid;\n";
    for (size_t i = 0; i < pipeline.nodes.size(); ++i)
        source += "  const uint " + variable(i) + " = " + expression(pipeline, pipeline.nodes[i]) + ";\n";
    for (auto store : pipeline.stores)
        source += "  " + buffer(store.buffer) + "[i + " + number(pipeline.buffers[store.buffer].origin) +
                  "] = " + variable(store.value) + ";\n";
    return source + "}\n";
}

Pipeline stencilAndResidual() {
    return {{
        {9, Access::read, 4}, {3, Access::write, 6},
        {17, Access::read, 8}, {1, Access::write, 5}},
        13,
        {{Op::load, 0, 0}, {Op::load, 0, 1}, {Op::load, 0, 2}, {Op::load, 2, 0},
         {Op::add, 0, 1}, {Op::add, 4, 2}, {Op::bitXor, 5, 3},
         {Op::constant, 17}, {Op::multiply, 3, 7}, {Op::index}, {Op::add, 8, 9},
         {Op::bitXor, 5, 10}},
        {{1, 6}, {3, 11}}};
}
} // namespace wex::pipeline
