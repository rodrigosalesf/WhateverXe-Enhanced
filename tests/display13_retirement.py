#!/usr/bin/env python3
"""Run the production Display13 stopped-memory/path/loop/return adapters.

The real stopped-pipe memory producer publishes refusal before the allocator
and path consumers. Optional exact c004fc1a replay preserves free/AGDC flow.
The real inspection finalizer also runs when a modeled GGTT result refuses
retirement with publish=false. MMIO, the GGTT result, DBUF release and native
allocator/path callbacks remain modeled boundaries; this does not prove
physical GPU lifetime or scheduling.
"""
from pathlib import Path
import argparse,hashlib,re,signal,subprocess,sys,tempfile
r=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(r/'tools'))
import checked_exec
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('donor',nargs='?',type=Path)
parser.add_argument('--compiler')
parser.add_argument('--sanitizer',default='address,undefined',choices=('address,undefined','undefined'))
args=parser.parse_args()
compiler=args.compiler or checked_exec.find_compiler()
s=(r/'WhateverXe/kern_xe.cpp').read_text()
names=['static IOService *display13FBUpdateScanoutProof(', 'bool XE::adlnFreeStoppedPipe(', 'uint32_t XE::releaseDisplay13Path(', 'uint32_t XE::retireDisplay13Paths(',
       'uint32_t XE::wrapDisplay13FreeResources(', 'bool XE::display13RetirementHealthy(',
       'bool XE::wrapDisplay13AllocateResources(', 'bool XE::retireDisplay13Controller(']
functions=re.search(r'enum class Display13FBScanoutProof \{[^}]*\};',s)[0]+'\n'
functions+='\n'.join(re.search(re.escape(n)+r'.*?\n\}',s,re.S).group() for n in names)
inspection=re.search(r'static Display13FBMemory::Readout display13FBInspectMemory\(.*?\n\}',s,re.S).group()
finalizer=re.search(r'\tconst auto finish=\[&\]\(\) \{.*?\n\t\};',inspection,re.S).group()
assert 'finish();return r;' in inspection
code=(r/'tests/display13_retirement_fixture.cpp').read_text().replace('// FUNCTIONS',functions)
code=code.replace('// INSPECTION_FINALIZER',finalizer)
# Keep the tested adapter connected at the real memory-return boundary and
# at both allocation entrances; declarations alone cannot satisfy this check.
assert 'return freed;' in s[s.index('bool XE::adlnFreeStoppedPipe('):s.index('uint32_t XE::releaseDisplay13Path(')]
assert 'if(!retireDisplay13Controller(controller)){blocked(3);return;}' in s
assert 'if(!display13RetirementHealthy())return false;' in s[s.index('bool XE::wrapTGLAllocatePathResources('):]
install=s[s.index('bool XE::processDisplay13Retirement('):s.index('bool XE::display13RetirementHealthy(')]
assert 'freeAll,wrapDisplay13FreeResources,orgDisplay13FreeResources' in install
assert 'allocate,wrapDisplay13AllocateResources,orgDisplay13AllocateResources' in install
assert 'processDisplay13Retirement(patcher,index,address,size)' in s
hooks=''
if args.donor:
 donor=args.donor.resolve();b=donor.read_bytes()
 assert hashlib.sha256(b).hexdigest()=='c004fc1ac9ee4157e2e12736f40fa6639bde025a279326beeb9dd48c9b445731'
 symbols={line.split()[-1]:int(line.split()[0],16) for line in subprocess.check_output(['nm','-n',str(donor)],text=True).splitlines() if len(line.split())==3 and re.fullmatch('[0-9a-fA-F]+',line.split()[0])}
 for site,target in [(0x6780b,0x67e8e),(0x6ba3a,0x67e8e)]:
  assert b[site]==0xe8 and site+5+int.from_bytes(b[site+1:site+5],'little',signed=True)==target
 # Native allocation failure still returns false after cleanup; no new success.
 assert b[0x67810:0x67816]==bytes.fromhex('4531f64489f0')
 for symbol,fn in {
 '__ZN21AppleIntelFramebuffer16StopTransactionsEv':'transactions',
 '__ZN21AppleIntelFramebuffer14disableDisplayEb':'disable',
 '__ZN21AppleIntelFramebuffer17freeScanoutMemoryEv':'post',
 '__ZN21AppleIntelFramebuffer25cleanupLogicalFramebufferEv':'post',
 '__ZN21AppleIntelFramebuffer21setPortNumberPropertyEv':'post'}.items():
  hooks+='hook(image+'+hex(symbols[symbol])+',(uintptr_t)'+fn+');\n'
 code=code.replace('// NATIVE_HOOKS',hooks)
variants=[('production',code,None)]
if not args.donor:
 refusal='if(r.status!=Display13FBMemory::Status::Complete)'
 if finalizer.count(refusal)!=1:raise SystemExit('inspection refusal mutation must identify exactly one production expression')
 mutant=finalizer.replace(refusal,'if(publish && r.status!=Display13FBMemory::Status::Complete)',1)
 variants.append(('inspection_refusal_requires_publish',code.replace(finalizer,mutant,1),'display13FBPower.nativeScanoutBlocked==3'))
 withdrawal='__atomic_fetch_or(&c.nativeScanoutBlocked,1U<<pipe,__ATOMIC_RELEASE);'
 if functions.count(withdrawal)!=1:raise SystemExit('retirement withdrawal mutation must identify exactly one production expression')
 mutant=functions.replace(withdrawal,'static_cast<void>(pipe);',1)
 variants.append(('missing_withdrawal',code.replace(functions,mutant,1),'display13FBPower.nativeScanoutBlocked==3'))
 mutations=[
  ('stale_irq_proof','} else if(action==Display13FBScanoutProof::Withdraw) {\n  p.scanoutIRQValid=false;',
   '} else if(action==Display13FBScanoutProof::Withdraw) {\n  static_cast<void>(p);',
   '!display13FBPower.pipe[0].scanoutIRQValid'),
  ('retained_setup_owner','p.scanoutSetupOwner=0;p.scanoutSetupToken=0;\n   withdrawn=__atomic_exchange_n',
   'static_cast<void>(p);\n   withdrawn=__atomic_exchange_n',
   '!display13FBPower.pipe[0].scanoutSetupOwner'),
  ('stale_setup_end','p.scanoutSetupOwner==surface && p.scanoutSetupToken==setupToken',
   'p.scanoutSetupOwner==surface',
   'p.scanoutSetupOwner==reinterpret_cast<uintptr_t>(next) && p.scanoutSetupToken==newToken'),
 ]
 for name,before,after,expected in mutations:
  if functions.count(before)!=1:raise SystemExit(f'{name}: mutation must identify exactly one production expression')
  mutant=functions.replace(before,after,1)
  variants.append((name,code.replace(functions,mutant,1),expected))
with tempfile.TemporaryDirectory(prefix='d13-retirement-') as d:
 p=Path(d)
 for mode in ('normal','ndebug'):
  for name,implementation,expected in variants:
   (p/'test.cpp').write_text(implementation)
   cmd=[compiler,'-std=c++17','-O0','-g','-I'+str(r/'WhateverXe'),str(p/'test.cpp'),'-o',str(p/'test')]
   if mode=='ndebug':cmd+=['-DNDEBUG']
   if not args.donor:cmd+=['-fsanitize='+args.sanitizer,'-fno-sanitize-recover=all']
   subprocess.run(cmd,check=True)
   result=subprocess.run([str(p/'test'),*([str(donor)] if args.donor else [])],capture_output=True,text=True,check=False)
   if expected is None:
    if result.returncode:raise SystemExit(f'{mode}/{name}: {result.stdout}{result.stderr}')
    print(result.stdout,end='')
   elif result.returncode!=-signal.SIGABRT or expected not in result.stderr:
    raise SystemExit(f'{mode}/{name}: no semantic detection: {result.stdout}{result.stderr}')
   else:print(f'DETECTED {mode}/{name}: {expected}',flush=True)
  print(f'PASS production retirement {mode}: {compiler}, '+('exact native donor' if args.donor else args.sanitizer),flush=True)
