#include <cassert>
#include <initializer_list>
#include "kern_xelp_forcewake_irq.hpp"
int main() {
 for(unsigned f=0;f<4;++f)for(unsigned d=0;d<8;++d) {
  const uint64_t flags=uint64_t(f)<<11;
  assert(XELPForceWakeIRQ::required(flags,d)==(f==1 && d!=0));
 }
 for(bool prior:{false,true}) {
  bool irq=prior;unsigned calls=0,sets=0;
  auto set=[&](bool value){bool old=irq;irq=value;++sets;return old;};
  const auto saved=XELPForceWakeIRQ::protect(set,[&]{assert(!irq);++calls;
   auto nested=XELPForceWakeIRQ::protect(set,[&]{assert(!irq);++calls;});
   assert(!nested && !irq);
  });
  assert(saved==prior && irq==prior && calls==2 && sets==4);
  // Model an IRQ arriving during a counted operation. Deferred work must
  // observe the native lock released, and prior-disabled callers stay masked.
  bool held=false,pending=false;unsigned dispatched=0;
  auto dispatch=[&]{assert(!held);++dispatched;pending=false;};
  auto setDeferred=[&](bool value){bool old=irq;irq=value;
   if(value && pending)dispatch();
   return old;};
  XELPForceWakeIRQ::protect(setDeferred,[&]{
   assert(!irq);held=true;pending=true;assert(!dispatched);held=false;
  });
  assert(irq==prior && dispatched==unsigned(prior) && pending==!prior);
  if(!prior){setDeferred(true);assert(dispatched==1 && !pending);}
  // Production split: post-accounting may be preempted, never runs before
  // the native critical section is complete; preserve initially masked IF.
  irq=prior;held=false;pending=false;dispatched=0;unsigned accounted=0;
  XELPForceWakeIRQ::protectThen(setDeferred,[&]{
   assert(!irq);held=true;pending=true;held=false;
  },[&](bool saved){
   assert(saved==prior && irq==prior && !held);
   assert(dispatched==unsigned(prior));++accounted;
  });
  assert(accounted==1 && irq==prior);
  if(!prior){setDeferred(true);assert(dispatched==1 && !pending);}
 }
}
