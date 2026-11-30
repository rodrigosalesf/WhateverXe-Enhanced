// Read-only ownership checks for a bounded, opt-in application queue trace.
#ifndef kern_xelp_queue_trace_hpp
#define kern_xelp_queue_trace_hpp
#include <stdint.h>
namespace XELPQueueTrace {
struct Target { uint64_t pid {}, queue {}, context {}, id {}, descriptor {}, task {}; };
template <typename Read>
bool identify(uint64_t queue,uint64_t owner,Target &t,Read loadField) {
 uint64_t pid=0,ctx=0,back=0,id=0,desc=0,task=0;
 // The nofault reader validates the resulting address, not unsigned
 // addition. Reject wrapped field addresses before asking it to read.
 if(!owner || !queue || queue>UINT64_MAX-0x6AF || !loadField(queue+0x578,pid) || !(uint32_t)pid ||
    !loadField(queue+0x6A8,ctx) || !ctx || ctx>UINT64_MAX-0x90 || !loadField(ctx+0x50,back) || back!=owner ||
    !loadField(ctx+0x7C,id) || !loadField(ctx+0x89,desc) || !(desc&1) || !loadField(ctx+0x58,task) || !task)return false;
 t={uint32_t(pid),queue,ctx,uint32_t(id),desc,task};return true;
}
template <typename Read>
bool matches(const Target &t,uint64_t context,uint64_t owner,Read loadField) {
 uint64_t back=0,id=0,desc=0,task=0;
 return owner && context && context<=UINT64_MAX-0x90 && t.pid && t.queue &&
  t.task && (t.descriptor&1) && t.context==context && loadField(context+0x50,back) && back==owner &&
  loadField(context+0x7C,id) && uint32_t(id)==t.id &&
  loadField(context+0x89,desc) && (desc&~4ULL)==(t.descriptor&~4ULL) &&
  loadField(context+0x58,task) && task==t.task;
}
}
#endif
