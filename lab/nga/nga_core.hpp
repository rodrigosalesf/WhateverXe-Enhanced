#pragma once
#include <cstdint>
namespace nga {
enum class Backend { Legacy, Experimental };
constexpr Backend select(bool enabled,bool abi,bool executed) noexcept {return enabled&&abi&&executed?Backend::Experimental:Backend::Legacy;}
constexpr bool validRange(uint64_t cap,uint64_t off,uint64_t len,uint64_t align) noexcept {return align&&!(align&(align-1))&&len&&!(off&(align-1))&&off<=cap&&len<=cap-off;}
struct Contract {const char* name; bool present; bool signatureVerified; bool executionVerified;};
constexpr bool admitted(const Contract& c) noexcept {return c.name&&*c.name&&c.present&&c.signatureVerified&&c.executionVerified;}
}
