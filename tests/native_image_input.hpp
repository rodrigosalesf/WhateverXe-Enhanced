#pragma once
#include <cstddef>
#include <fstream>
#include <vector>

namespace NativeImageInput {
constexpr std::size_t MappingBytes=0x400000;
inline bool load(const char *path,std::size_t minimum,std::vector<char> &bytes) {
    bytes.clear();
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input)return false;
    const std::streamoff size=input.tellg();
    if(size<0 || static_cast<std::size_t>(size)<minimum ||
       static_cast<std::size_t>(size)>MappingBytes)return false;
    input.seekg(0);
    bytes.resize(static_cast<std::size_t>(size));
    if(!input.read(bytes.data(),static_cast<std::streamsize>(size)) ||
       input.peek()!=std::char_traits<char>::eof() || input.bad()) {
        bytes.clear();
        return false;
    }
    return true;
}
}
