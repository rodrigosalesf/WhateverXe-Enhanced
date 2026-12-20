#include "PipelineRecipe.hpp"

#include <array>
#include <stdexcept>

namespace wex::recipe {
namespace {
constexpr size_t InstructionLimit = 32;

std::string operand(size_t index) {
    return "v" + std::to_string(index);
}

std::string expression(const Instruction &instruction) {
    switch (instruction.op) {
        case Op::left: return "left[i]";
        case Op::right: return "right[i]";
        case Op::index: return "i";
        case Op::literal: return std::to_string(instruction.a) + "u";
        case Op::add: return operand(instruction.a) + " + " + operand(instruction.b);
        case Op::multiply: return operand(instruction.a) + " * " + operand(instruction.b);
        case Op::bitXor: return operand(instruction.a) + " ^ " + operand(instruction.b);
        case Op::shiftRight: return operand(instruction.a) + " >> " + std::to_string(instruction.b) + "u";
    }
    throw std::invalid_argument("unknown recipe operation");
}

std::string lower(const Recipe &recipe, std::string source) {
    validate(recipe);
    for (size_t i = 0; i < recipe.size(); ++i)
        source += "    const uint " + operand(i) + " = " + expression(recipe[i]) + ";\n";
    return source + "    out[i] = " + operand(recipe.size() - 1) + ";\n}\n";
}
} // namespace

void validate(const Recipe &recipe) {
    if (recipe.empty() || recipe.size() > InstructionLimit)
        throw std::invalid_argument("recipe needs 1 to 32 instructions");
    std::array<bool, InstructionLimit> used{};
    used[recipe.size() - 1] = true;
    for (size_t i = recipe.size(); i-- > 0;) {
        if (!used[i])
            throw std::invalid_argument("unreachable recipe instruction");
        const auto [op, a, b] = recipe[i];
        switch (op) {
            case Op::left:
            case Op::right:
            case Op::index:
                if (a != 0 || b != 0) throw std::invalid_argument("stray operands");
                break;
            case Op::literal:
                if (b != 0) throw std::invalid_argument("stray literal operand");
                break;
            case Op::add:
            case Op::multiply:
            case Op::bitXor:
                if (a >= i || b >= i) throw std::invalid_argument("nonpreceding binary operand");
                used[a] = used[b] = true;
                break;
            case Op::shiftRight:
                if (a >= i || b >= 32) throw std::invalid_argument("invalid shift operands");
                used[a] = true;
                break;
            default:
                throw std::invalid_argument("unknown recipe operation");
        }
    }
}

std::string lowerOpenCL(const Recipe &recipe) {
    return lower(recipe, R"CLC(__kernel void wex_recipe(__global const uint *left, __global const uint *right,
                         __global uint *out, uint count) {
    const size_t globalIndex = get_global_id(0);
    if (globalIndex >= (size_t)count) return;
    const uint i = (uint)globalIndex;
)CLC");
}

std::string lowerMetal(const Recipe &recipe) {
    return lower(recipe, R"MSL(#include <metal_stdlib>
using namespace metal;
kernel void wex_recipe(const device uint *left [[buffer(0)]], const device uint *right [[buffer(1)]],
                       device uint *out [[buffer(2)]], constant uint &count [[buffer(3)]],
                       uint i [[thread_position_in_grid]]) {
    if (i >= count) return;
)MSL");
}

uint32_t evaluate(const Recipe &recipe, uint32_t left, uint32_t right, uint32_t index) {
    validate(recipe);
    std::array<uint32_t, InstructionLimit> values{};
    for (size_t i = 0; i < recipe.size(); ++i) {
        const auto [op, a, b] = recipe[i];
        switch (op) {
            case Op::left: values[i] = left; break;
            case Op::right: values[i] = right; break;
            case Op::index: values[i] = index; break;
            case Op::literal: values[i] = a; break;
            case Op::add: values[i] = values[a] + values[b]; break;
            case Op::multiply: values[i] = values[a] * values[b]; break;
            case Op::bitXor: values[i] = values[a] ^ values[b]; break;
            case Op::shiftRight: values[i] = values[a] >> b; break;
        }
    }
    return values[recipe.size() - 1];
}

Recipe example(unsigned variant) {
    if (variant == 0)
        return {{Op::left}, {Op::right}, {Op::index}, {Op::literal, 97},
                {Op::multiply, 0, 3}, {Op::shiftRight, 1, 7}, {Op::bitXor, 4, 5},
                {Op::add, 6, 2}};
    if (variant == 1)
        return {{Op::left}, {Op::right}, {Op::index}, {Op::literal, 0xf1234567},
                {Op::bitXor, 0, 2}, {Op::add, 1, 3}, {Op::multiply, 4, 5}};
    throw std::invalid_argument("unknown example recipe");
}

} // namespace wex::recipe
