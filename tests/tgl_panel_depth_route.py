#!/usr/bin/env python3
"""Check the exact timing-copy boundary used by the panel depth route."""
from pathlib import Path
import re,sys,tempfile
root=Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'tools'))
import checked_exec
s=(root/'WhateverXe/kern_xe.cpp').read_text()
a=s.index('// The donor copies a complete timing')
b=s.index('// TGL/Xe-LP has no dedicated eDP transcoder',a)
install=s[a:b]
if len(sys.argv)>1:
 donor=Path(sys.argv[1]).read_bytes()
 for name,off in [('entry',0x50142),('call',0x4fa13)]:
  raw=bytes(int(v,0) for v in re.search(rf'{name}\[\]=\{{([^}}]+)',install).group(1).split(','))
  assert donor[off:off+len(raw)]==raw
 # The caller copies all 160 bytes, then maps the clamped depth at +0x8A.
 assert donor[0x4f9ff:0x4fa04]==bytes.fromhex('ba a0 00 00 00')
 assert donor[0x4fa54:0x4fa58]==bytes.fromhex('0f b7 75 82')
 assert donor[0x50179:0x50180]==bytes.fromhex('83 bb d8 3f 00 00 ff')
 assert donor[0x50190:0x50197]==bytes.fromhex('48 8d 83 08 4a 00 00')
 assert donor[0x501a0:0x501a7]==bytes.fromhex('48 8d 83 f0 49 00 00')
 assert donor[0x4fa25:0x4fa2c]==bytes.fromhex('49 8b 9f 48 36 00 00')
 print('PASS: exact donor timing-copy, depth-map and active-path ABI')
else:
 print('PASS: panel depth route source available; exact donor replay is optional')

# Execute the production owner/port guards, including the donor's unused RDI.
start=s.index('struct TGLPanelDepthCache {')
end=s.index('uint32_t XE::wrapTGLPortDDC(',start)
code=r'''
#include "kern_tgl_panel_depth.hpp"
#include "kern_e6_display_quality.hpp"
#include "kern_alderlake_s.hpp"
#include "kern_display13_fb_topology.hpp"
#include <cassert>
#include <cstring>
#include <cstdio>
using mach_vm_address_t=uintptr_t;

unsigned calls=0,published=0;uint64_t record[5];
uint32_t spatialRecord[6];
unsigned spatialPlans=0;
bool spatialEnabled=false;
bool checkKernelArgument(const char *arg){return spatialEnabled && !strcmp(arg,"-wex-e6-spatial");}
struct Root {
 void setProperty(const char *name,void *p,size_t n){
  if(!strcmp(name,"WEXE6SpatialPlan")){
   assert(n==sizeof(spatialRecord));memcpy(spatialRecord,p,n);++spatialPlans;
  } else {
   assert(!strcmp(name,"TGLPanelDepthLast") && n==sizeof(record));memcpy(record,p,n);++published;
  }
 }
} root;
struct IORegistryEntry {static Root *getRegistryRoot(){return &root;}};
void *tglAUXLock=&root;
void IOSimpleLockLock(void *){} void IOSimpleLockUnlock(void *){}
struct Ports {
 struct Port {bool internalPanel=true,displayPort=true;
  bool internal(){return internalPanel;}bool dp(){return displayPort;}
 } port[2];
 unsigned present=1;bool valid(){return true;}
};
struct XE {
 unsigned tglDeviceId=0x46a3;
 static void resetPanelDepth();
 bool e6SpatialDither(void*,unsigned,unsigned,uint32_t&,bool,bool*,unsigned*);
 bool display13FramebufferRequested=false;
 Display13OutputWiring adlnOutputWiring;void *adlnPlatform=nullptr;
 static void cachePanelDepth(void*,uint32_t,const uint8_t*,uint32_t);

 bool tglActive=true,tglPanelDepthReady=true,adlsDisplaySelected=false;
 AlderLakeS::Wiring adlsWiring;alignas(8) uint8_t tglPlatformCopy[0x1c0]{};
 void *tglObservationController=nullptr;
 struct {XELP::Family family=XELP::Family::TigerLake;} xeProfile;
 Ports firmwarePorts;mach_vm_address_t orgTGLModeTiming;
 static uint32_t tglPanelDepthPort(void *);
 static void wrapTGLModeTiming(void *,void *,void *);
} state,*callbackXE=&state;

#define FunctionCast(f,p) reinterpret_cast<decltype(&f)>(p)
PRODUCTION
void native(void *,void *,void *){++calls;}
template<class T> void put(uint8_t *p,unsigned off,T v){memcpy(p+off,&v,sizeof(v));}
int main(){
 alignas(8) uint8_t fb[0x4A20]{},ctl[0xC48]{},path[0x3660]{},port[0x600]{},timing[160]{};
 uint32_t cfg[4]{};void *access=ctl+8;
 state.tglObservationController=ctl;state.orgTGLModeTiming=reinterpret_cast<uintptr_t>(native);
 put(fb,0x1D0,static_cast<void *>(ctl));put(fb,0x3FD8,int32_t(-1));put(fb,0x49F0,static_cast<void *>(path));
 put(path,0x3648,static_cast<void *>(port));put(port,0x548,static_cast<void *>(cfg));
 put(port,0x578,access);put(ctl,0xC40,access);tglPanelDepthCache[0]={port,6};
 put(timing,0x88,uint16_t(1));put(timing,0x8A,uint16_t(2));
 // A stale/unspecified RDI is expected, not a reason to reject the valid FB.
 XE::wrapTGLModeTiming(nullptr,fb,timing);
 assert(calls==1 && published==1 && record[1]==6 && record[3]==2 && record[4]==1);
 for(unsigned test=0;test<7;++test){
  put(timing,0x8A,uint16_t(2));unsigned before=published;
  state.tglActive=test!=0;state.tglPanelDepthReady=test!=1;
  state.xeProfile.family=test==2?XELP::Family::Unknown:XELP::Family::TigerLake;
  cfg[2]=test==3?2:0;cfg[0]=test==4?2:0;port[0x117]=test==5;
  put(port,0x578,test==6?nullptr:access);
  XE::wrapTGLModeTiming(ctl,fb,timing);
  assert(published==before && *reinterpret_cast<uint16_t *>(timing+0x8A)==2);
 }
 // Same depth contract on qualified ADL-S panel; retained record is required.
 state.tglActive=state.tglPanelDepthReady=true;state.adlsDisplaySelected=true;
 state.xeProfile.family=XELP::Family::AlderLakeS;port[0x117]=0;put(port,0x578,access);
 state.adlsWiring.valid=true;state.adlsWiring.panel=1;
 const uint32_t panelRecord[]={0,0,0,0,2,0x18};memcpy(state.tglPlatformCopy+0x20,panelRecord,sizeof(panelRecord));
 put(port,0x548,static_cast<void*>(state.tglPlatformCopy+0x20));
 put(timing,0x8A,uint16_t(2));auto before=published;
 XE::wrapTGLModeTiming(nullptr,fb,timing);assert(published==before+1 && *reinterpret_cast<uint16_t*>(timing+0x8A)==1);
 state.adlsWiring.panel=0;put(timing,0x8A,uint16_t(2));before=published;
 XE::wrapTGLModeTiming(nullptr,fb,timing);assert(published==before && *reinterpret_cast<uint16_t*>(timing+0x8A)==2);
 // Feed the real EDID cache before requesting a spatial RGB plan on the
 // same bound port. Other trials stay disabled at the boot-argument boundary.
 state.adlsDisplaySelected=false;
 state.xeProfile.family=XELP::Family::AlderLakeP;
 state.display13FramebufferRequested=true;
 state.adlnPlatform=state.tglPlatformCopy;
 state.adlnOutputWiring.valid=true;
 state.adlnOutputWiring.panel=1;
 uint8_t edid[128]={0,255,255,255,255,255,255,0,0x0d,0xae,0xf5,0x15};
 edid[18]=1;edid[19]=4;edid[20]=0x95;edid[75]=0xfe;
 memcpy(edid+77,"N156HGA-EA3\n ",13);
 const auto checksum=[&]{
  unsigned sum=0;for(unsigned i=0;i<127;++i)sum+=edid[i];
  edid[127]=static_cast<uint8_t>(0U-sum);
 };
 checksum();
 constexpr uint32_t original=0x0180014c,expected=0x01800150;
 const auto request=[&](void *owner,unsigned ddi,unsigned stream,bool accepted){
  auto plan=original;
  bool truncation=true;unsigned experiment=9;
  const auto previous=spatialPlans;
  assert(state.e6SpatialDither(owner,ddi,stream,plan,true,&truncation,&experiment)==accepted);
  assert(!truncation && !experiment);
  assert(plan==(accepted?expected:original));
  assert(spatialPlans==previous+unsigned(accepted));
  if(accepted){
   const uint32_t receipt[]={1,ddi,6,2,original,expected};
   assert(!memcmp(spatialRecord,receipt,sizeof(receipt)));
  }
 };
 XE::resetPanelDepth();
 XE::cachePanelDepth(port,1,edid,0);
 request(port,0,2,false); // default off
 spatialEnabled=true;
 request(port,0,2,true);
 request(port,1,2,false);
 request(port,0,0,false); // 8-bpc stream
 state.tglDeviceId=0x46a2;request(port,0,2,false);state.tglDeviceId=0x46a3;
 alignas(8) uint8_t replacement[sizeof(port)];
 memcpy(replacement,port,sizeof(port));
 request(replacement,0,2,false); // same connector, different owner
 XE::cachePanelDepth(replacement,1,edid,0);
 request(replacement,0,2,true);request(port,0,2,false);
 XE::cachePanelDepth(replacement,2,nullptr,1);request(replacement,0,2,true);
 XE::cachePanelDepth(replacement,1,nullptr,1);request(replacement,0,2,false);
 edid[77]='X';checksum(); // valid 6-bpc EDID, different model
 XE::cachePanelDepth(port,1,edid,0);request(port,0,2,false);
 edid[77]='N';checksum();
 XE::cachePanelDepth(port,1,edid,0);request(port,0,2,true);
 // DSI has the same native panel record shape; the cached eDP identity
 // cannot authorize spatial dithering after the selected transport changes.
 state.adlnOutputWiring.panel=0;state.adlnOutputWiring.dsi=1;request(port,0,2,false);
 state.adlnOutputWiring.dsi=0;state.adlnOutputWiring.panel=1;
 request(port,0,2,true);
 uint32_t retained=0x01800050;
 assert(state.e6SpatialDither(port,0,2,retained,true,nullptr,nullptr));
 assert(retained==0x01800050 && spatialRecord[4]==retained && spatialRecord[5]==retained);
 XE::resetPanelDepth();request(port,0,2,false);
 // Exercise both physical Combo A/B arrangements with real topology
 // records. The native timing call must still run once on either output.
 state.firmwarePorts.present=3;
 auto &w=state.adlnOutputWiring;
 for(unsigned panelDDI=0;panelDDI<2;++panelDDI){
  const unsigned hdmiDDI=1-panelDDI;
  w.panel=1U<<panelDDI;w.hdmi=1U<<hdmiDDI;
  w.ddc[panelDDI]=0;w.ddc[hdmiDDI]=hdmiDDI+1;
  const uint32_t edpConfig[]={panelDDI,0,0,0,2,0x18};
  const uint32_t hdmiConfig[]={hdmiDDI,hdmiDDI+1,2,0,0x800,0x202};
  auto panelSlot=state.tglPlatformCopy+0x20+24*panelDDI;
  auto hdmiSlot=state.tglPlatformCopy+0x20+24*hdmiDDI;
  memcpy(panelSlot,edpConfig,sizeof(edpConfig));
  memcpy(hdmiSlot,hdmiConfig,sizeof(hdmiConfig));
  state.firmwarePorts.port[panelDDI]={true,true};
  state.firmwarePorts.port[hdmiDDI]={false,false};
  put(port,0x548,reinterpret_cast<uint32_t *>(panelSlot));
  put(replacement,0x548,reinterpret_cast<uint32_t *>(hdmiSlot));
  assert(w.described());
  assert(Display13FBTopology::selected(state.adlnPlatform,panelSlot,w));
  assert(Display13FBTopology::selected(state.adlnPlatform,hdmiSlot,w));
  XE::resetPanelDepth();
  XE::cachePanelDepth(port,1,edid,0);
  // A matching EDID on HDMI is still not an internal panel.
  XE::cachePanelDepth(replacement,1,edid,0);
  assert(tglPanelDepthCache[hdmiDDI].port==nullptr);
  request(port,panelDDI,2,true);
  request(replacement,hdmiDDI,2,false);
  request(port,hdmiDDI,2,false);
  const auto timingFor=[&](void *owner,bool internal){
   put(path,0x3648,owner);
   put(timing,0x8A,uint16_t(2));
   const auto beforeCalls=calls,beforeReceipts=published;
   XE::wrapTGLModeTiming(nullptr,fb,timing);
   assert(calls==beforeCalls+1);
   assert(published==beforeReceipts+unsigned(internal));
   assert(*reinterpret_cast<uint16_t *>(timing+0x8A)==(internal?1:2));
   if(internal)assert(record[0]==panelDDI && record[1]==6);
  };
  timingFor(port,true);timingFor(replacement,false);
  // Even a misleading internal firmware classification and a panel-shaped
  // connector record cannot override the selected HDMI transport.
  state.firmwarePorts.port[hdmiDDI]={true,true};
  const uint32_t wrongConfig[]={hdmiDDI,0,0,0,2,0x18};
  memcpy(hdmiSlot,wrongConfig,sizeof(wrongConfig));
  XE::cachePanelDepth(replacement,1,edid,0);
  assert(tglPanelDepthCache[hdmiDDI].port==nullptr);
  request(replacement,hdmiDDI,2,false);timingFor(replacement,false);
  memcpy(hdmiSlot,hdmiConfig,sizeof(hdmiConfig));
  state.firmwarePorts.port[hdmiDDI]={false,false};
  // An external failed read leaves the valid internal cache untouched.
  XE::cachePanelDepth(replacement,1,nullptr,1);
  request(port,panelDDI,2,true);timingFor(port,true);
 }
 XE::resetPanelDepth();
 puts("PASS: production owner/port guards, dual-output isolation and unused-controller argument");
}
'''.replace('PRODUCTION',s[start:end])
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.cpp').write_text(code)
 checked_exec.compile_host_fixture(p, ['-std=c++17','-fsanitize=address,undefined','-I'+str(root/'WhateverXe'),str(p/'test.cpp')])
 checked_exec.run_host_fixture(p)
