#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wex::recipe {

enum class Op { left, right, index, literal, add, multiply, bitXor, shiftRight };

struct Instruction {
    Op op;
    uint32_t a = 0;
    uint32_t b = 0;
};

using Recipe = std::vector<Instruction>;

void validate(const Recipe &recipe);
std::string lowerOpenCL(const Recipe &recipe);
std::string lowerMetal(const Recipe &recipe);
uint32_t evaluate(const Recipe &recipe, uint32_t left, uint32_t right, uint32_t index);
Recipe example(unsigned variant);

} // namespace wex::recipe
