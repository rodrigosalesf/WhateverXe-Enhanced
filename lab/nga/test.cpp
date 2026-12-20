#include "nga_core.hpp"
#include <cassert>
int main(){using namespace nga;
assert(select(true,true,true)==Backend::Experimental);
assert(select(true,true,false)==Backend::Legacy);
assert(select(false,true,true)==Backend::Legacy);
assert(select(true,false,true)==Backend::Legacy);
assert(validRange(4096,0,4096,4096));
assert(!validRange(4096,UINT64_MAX,2,1));
assert(!validRange(4096,0,1,3));
assert(!admitted({"ICB",true,false,true}));
assert(!admitted({"ICB",true,true,false}));
assert(!admitted({"ICB",false,true,true}));
assert(admitted({"ICB",true,true,true}));
assert(!admitted({nullptr,true,true,true}));
}
