#!/usr/bin/env python3
"""Build the standalone x86_64 Lilu plugin and donor symbol provider."""
import argparse,hashlib,json,plistlib,re,subprocess
import fcntl
import tempfile
from pathlib import Path
from check_compat_version import check as check_compat_version, check_exports as check_compat_exports
from check_boot_stack import check_objects as check_boot_stack
ROOT=Path(__file__).resolve().parents[1]
XCRUN = "/usr/bin/xcrun"


def source_revision(root):
    """Identify clean WhateverXe sources. The build manifest identifies the binary."""
    try:
        prefix = subprocess.check_output(
            ["git", "rev-parse", "--show-prefix"], cwd=root, stderr=subprocess.DEVNULL, text=True,
        )
        if prefix.strip():
            return None
        changes = subprocess.check_output(
            ["git", "status", "--porcelain", "--untracked-files=normal", "--", "WhateverXe", "tools/build.py"],
            cwd=root, stderr=subprocess.DEVNULL, text=True,
        )
        revision = subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=root, stderr=subprocess.DEVNULL, text=True,
        ).strip()
    except (OSError, subprocess.CalledProcessError):
        return None
    return revision if not changes and re.fullmatch(r"[a-f0-9]{40}", revision) else None


def check_kext_symbols(executable):
    """Require lifecycle metadata and the kernel ABI in every packaged build."""
    symbols = subprocess.check_output([XCRUN, "nm", str(executable)], text=True)
    defined_names = set()
    for line in symbols.splitlines():
        fields = line.split()
        if len(fields) == 3 and fields[1].upper() != "U":
            defined_names.add(fields[2])
    if "_kmod_info" not in defined_names:
        raise ValueError(f"{executable.name}: missing kext lifecycle metadata")
    if executable.name == "WhateverXe":
        if not {"__realmain", "__start"} <= defined_names:
            raise ValueError("WhateverXe: missing kext entry points")
        unresolved = subprocess.check_output([XCRUN, "nm", "-u", str(executable)], text=True)
        if any(name in unresolved for name in (
            "chkstk_darwin", "___memcpy_chk", "___memmove_chk", "DispatchE5IORPC",
        )):
            raise ValueError("WhateverXe: userspace/DriverKit ABI imported into kernel plugin")
        if any(name in unresolved for name in ("__ZN2XE", "__ZN6XeHost", "__ZN11DVMTCalcFix")):
            raise ValueError("WhateverXe: unresolved local implementation")


def run(cmd): subprocess.run([str(x) for x in cmd],check=True,cwd=ROOT)


def publish_receipt(path, data):
    with tempfile.TemporaryDirectory(prefix=".build-receipt-", dir=path.parent) as directory:
        staged = Path(directory) / path.name
        staged.write_text(json.dumps(data, indent=2) + "\n")
        staged.replace(path)


def build_in_output(args, output):
    # Serialize writers to this output tree. Keep the lock file in place so
    # competing processes always lock the same inode.
    with (output / ".build.lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as error:
            raise RuntimeError(f"build output in use: {output}") from error
        name = "analysis-summary.json" if args.analyze_only else "build-manifest.json"
        receipt = output / name
        receipt.unlink(missing_ok=True)
        build(args, output, receipt)


def compile_targets(sdk, lilu, out, release, revision=None):
 """Yield each target and the compile commands used to build it."""
 base=[XCRUN,'clang++','-arch','x86_64','-std=c++17',('-O2' if release else '-O0'),'-g','-mkernel','-fapple-kext','-fno-exceptions','-fno-rtti','-fno-stack-protector','-fno-builtin','-fno-asynchronous-unwind-tables','-mno-red-zone','-fstack-usage','-nostdinc','-DKERNEL','-DKERNEL_PRIVATE','-D__APPLE__','-D__MACH__','-I'+str(sdk/'Headers'),'-I'+str(lilu),'-I'+str(ROOT/'WhateverXe'),'-mmacosx-version-min=10.15','-Wall','-Wextra','-Wno-unused-parameter','-Wno-deprecated-declarations','-Wno-vla','-Wno-ossharedptr-misuse']
 # Keep build-machine paths out of distributed binaries and debug symbols.
 base+=['-fdebug-compilation-dir=.', '-ffile-prefix-map='+str(ROOT)+'=/WhateverXe',
        '-ffile-prefix-map='+str(sdk)+'=/MacKernelSDK', '-ffile-prefix-map='+str(lilu)+'=/Lilu']
 for name,version,sources in [('WhateverXe','0.9.0',sorted((ROOT/'WhateverXe').glob('*.cpp'))+[lilu/'Library/plugin_start.cpp']),('AppleIntelTGLCompat','0.8.1',[ROOT/'AppleIntelTGLCompat/AppleIntelTGLCompat.cpp'])]:
  commands=[]
  for source in sources:
   obj=out/name/(source.stem+'.o');cmd=base+['-DPRODUCT_NAME='+name,'-DMODULE_VERSION='+version]
   if name=='WhateverXe':
    # Preserve the known WEG/Lilu kernel C++ ABI. A modern deployment target
    # introduces DriverKit vtable slots and userspace stack/fortify imports.
    cmd=[x for x in cmd if x not in ['-mkernel','-mmacosx-version-min=10.15']]
    cmd+=['-mmacosx-version-min=10.6','-DAPPLE_KEXT_ASSERTIONS=1','-DDRIVER_PRIVATE','-DAPPLE','-DNeXT','-fno-common','-fasm-blocks','-mmmx','-msse','-msse2','-msse3','-mssse3','-mfpmath=sse','-ftree-vectorize','-fno-non-call-exceptions']
    if revision and source.name=='kern_start.cpp':cmd+=['-DWEX_GIT_REVISION="'+revision+'"']
   if not release:cmd+=['-DDEBUG=1']
   commands.append((source,obj,cmd+['-c',source,'-o',obj]))
  yield name,version,commands


def main():
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--sdk',type=Path,default=ROOT/'MacKernelSDK')
 p.add_argument('--lilu',type=Path,default=ROOT/'Lilu.kext')
 p.add_argument('--output',type=Path,default=ROOT/'build')
 p.add_argument('--release',action='store_true')
 p.add_argument('--analyze-only',action='store_true',help='Clang analyzer on scheduler and lifecycle translation units; no kext link')
 a=p.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
 build_in_output(a, out)


def build(a, out, receipt):
 sdk=a.sdk.resolve();lilu=a.lilu.resolve()/'Contents/Resources'
 manifest={}
 analysis={}
 revision=source_revision(ROOT)
 for name,version,commands in compile_targets(sdk,lilu,out,a.release,revision=revision):
  bundle=out/(name+'.kext')/'Contents';(bundle/'MacOS').mkdir(parents=True,exist_ok=True);(out/name).mkdir(exist_ok=True)
  sources=[];objects=[]
  for source,obj,command in commands:
   sources.append(source)
   if a.analyze_only:
    if name=='WhateverXe' and source.name in {'kern_xe.cpp','kern_host.cpp','kern_start.cpp'}:
     report=out/(source.stem+'.plist')
     report.unlink(missing_ok=True)
     analyzer=[x for x in command[:-4] if x!='-fstack-usage']
     run(analyzer+['--analyze','-Xanalyzer','-analyzer-output=plist-multi-file','-o',report,source])
     diagnostics=plistlib.loads(report.read_bytes()).get('diagnostics')
     if not isinstance(diagnostics,list):raise ValueError('invalid Clang analyzer report')
     analysis[source.name]=len(diagnostics)
    continue
   obj.with_suffix('.su').unlink(missing_ok=True)
   run(command);objects.append(obj)
  if a.analyze_only:continue
  if name=='WhateverXe':
   (out/'boot-stack.json').write_text(json.dumps(check_boot_stack(objects),indent=2)+'\n')
  exe=bundle/'MacOS'/name
  run([XCRUN,'ld','-arch','x86_64','-kext','-undefined','dynamic_lookup','-no_fixup_chains','-macos_version_min',('10.6' if name=='WhateverXe' else '10.15'),'-o',exe,*objects,sdk/'Library/x86_64/libkmod.a'])
  libs={x:'10.0.0' for x in ['com.apple.kpi.bsd','com.apple.kpi.dsep','com.apple.kpi.iokit','com.apple.kpi.libkern','com.apple.kpi.mach','com.apple.kpi.unsupported']};libs['com.apple.iokit.IOPCIFamily']='1.1'
  ident='org.b00t0x.'+name
  info=dict(CFBundleIdentifier=ident,CFBundleExecutable=name,CFBundleName=name,CFBundlePackageType='KEXT',CFBundleVersion=version,CFBundleShortVersionString=version,OSBundleCompatibleVersion=version,OSBundleRequired='Root',OSBundleLibraries=libs)
  if name=='WhateverXe':
   libs['as.vit9696.Lilu']='1.2.0'
   info['IOKitPersonalities']={ident:dict(CFBundleIdentifier=ident,IOClass=name,IOMatchCategory=name,IOProviderClass='IOResources',IOResourceMatch='IOKit')}
  else:
   # This is the oldest compatible provider ABI, not the release version.
   # Existing framebuffer payloads declare a dependency on 0.5.0.
   info['OSBundleCompatibleVersion']='0.5.0'
   # The parent readiness property is published only by the admitted Display13 backend.
   # Keep the native policy class, scoped to its Intel client and independent of SMBIOS.
   info['IOKitPersonalities']=plistlib.loads((ROOT/'AppleIntelTGLCompat/GraphicsPolicy.plist').read_bytes())
  (bundle/'Info.plist').write_bytes(plistlib.dumps(info))
  if name=='AppleIntelTGLCompat':
   check_compat_version(bundle/'Info.plist')
   check_compat_exports(exe)
  # Preserve DWARF before removing the linker's object-path records.
  if name=='WhateverXe':run([XCRUN,'dsymutil',exe,'-o',out/(name+'.kext.dSYM')])
  run([XCRUN,'strip','-S',exe])
  check_kext_symbols(exe)
  manifest[name]={'identifier':ident,'version':version,'configuration':'RELEASE' if a.release else 'DEBUG','sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'source_sha256':{str(s.relative_to(ROOT)) if s.is_relative_to(ROOT) else 'Lilu/'+str(s.relative_to(lilu)):hashlib.sha256(s.read_bytes()).hexdigest() for s in sources}}
  if name=='WhateverXe':manifest[name]['source_revision']=revision
  if name=='AppleIntelTGLCompat':manifest[name]['personality_sha256']=hashlib.sha256((ROOT/'AppleIntelTGLCompat/GraphicsPolicy.plist').read_bytes()).hexdigest()
 if a.analyze_only:
  if set(analysis)!={'kern_xe.cpp','kern_host.cpp','kern_start.cpp'}:raise ValueError('incomplete analyzer coverage')
  publish_receipt(receipt, analysis)
  print(json.dumps(analysis,indent=2));return
 manifest['headers']={str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for d in ['WhateverXe','AppleIntelTGLCompat'] for p in sorted((ROOT/d).iterdir()) if p.suffix in {'.hpp','.inc'}}
 publish_receipt(receipt, manifest)
 print(json.dumps({n:v['sha256'] for n,v in manifest.items() if n!='headers'},indent=2))
if __name__=='__main__':main()
