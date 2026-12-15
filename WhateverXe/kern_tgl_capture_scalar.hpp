#ifndef KERN_TGL_CAPTURE_SCALAR_HPP
#define KERN_TGL_CAPTURE_SCALAR_HPP
#include <stdint.h>

namespace TGLCapture {
// Read only native byte, dword or qword fields into bounded temporary storage.
template<class Read>
bool readScalar(Read &readBytes,uint64_t p,unsigned off,uint64_t &v,unsigned n) {
 v=0;
 if((n!=1 && n!=4 && n!=sizeof(v)) || !p || p>UINT64_MAX-off-n)return false;
 uint64_t candidate=0;
 if(readBytes(p+off,&candidate,n)!=n)return false;
 v=candidate;
 return true;
}
}
#endif
