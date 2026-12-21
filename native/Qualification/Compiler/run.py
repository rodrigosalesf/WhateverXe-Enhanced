"""Run on a booted target with Xcode and the Metal toolchain. Use a fresh output path."""
import json
import os
from pathlib import Path
import subprocess as sp
import sys

here = Path(__file__).resolve().parent
root = here.parents[2]
if len(sys.argv) != 3:
    sys.exit("usage: python3 run.py EXPECTED-WEX-UUID NEW-DIRECTORY")
expected = sys.argv[1].upper()
out = Path(sys.argv[2]).resolve()
out.mkdir(mode=0o700, parents=True, exist_ok=False)
for name, source in [('nga', root/'tools/physical/nga23_compiler.swift'),
                     ('metal', root/'tools/metal_features.swift'), ('probe', here/'Probe.swift')]:
    sp.run(['xcrun', 'swiftc', source, '-o', out/name], check=True)
devices = sp.check_output([out/'metal', '--list-devices'], text=True).splitlines()
if len(devices) != 1:
    sys.exit("expected exactly one Metal device")
gpu = devices[0].split('=')[-1]
batch = out/'batch'
result = sp.run(['bash', root/'tools/physical/nga23_post_boot.sh', expected, out/'nga',
                 out/'metal', gpu, batch], timeout=600)
if not (batch/'native-status.tsv').exists():
    sys.exit("UUID or indirect/negative controls failed. See local logs")
report = dict(uuid=expected, macOS=sp.check_output(['sw_vers', '-productVersion'], text=True).strip(),
              library_sha256=(batch/'library.sha256').read_text().split()[0],
              batch_exit=result.returncode, batch={}, experiments={})
for log in sorted(batch.glob('*.txt')):
    # Do not export paths, process identifiers, registry IDs or raw diagnostic dumps.
    lines = log.read_text(errors='replace').splitlines()
    report['batch'][log.stem] = [s for s in lines if s.startswith(('PASS ', 'phase='))]
    for reason in ('unsupported compute state', 'unsupported fragment state',
                   'no target architecture for binary archives', 'MTLLibraryErrorDomain'):
        if any(reason in s for s in lines):
            report['batch'][log.stem].append(reason)
status = result.returncode != 0
for debug in ('0', '1'):
    env = dict(os.environ, MTL_DEBUG_LAYER=debug)
    for mode in ('2.3', '3.0', '4.0', 'draw', 'dispatch', 'compute', 'color', 'depth'):
        cmd = ([out/'nga', gpu, batch/'batch.metallib', mode, '3']
               if mode in ('compute', 'color', 'depth') else [out/'probe', gpu, mode])
        key = f'debug-{debug}-{mode}'
        log = out/(key+'.txt')
        with log.open('w') as stream:
            try:
                code = sp.run(cmd, env=env, stdout=stream, stderr=sp.STDOUT, timeout=90).returncode
            except sp.TimeoutExpired:
                code = 124
        lines = log.read_text(errors='replace').splitlines()
        report['experiments'][key] = dict(exit=code, observations=[
            s for s in lines if s.startswith(('verified factor=', 'allocated commands=', 'PASS ',
                                             'library ok', 'allocation nil', 'mismatch at '))])
        for marker in ('Metal API Validation Enabled', 'Xe compiler unsupported serialized request'):
            if any(marker in line for line in lines):
                report['experiments'][key]['observations'].append(marker)
        status |= code != 0
(out/'results.json').write_text(json.dumps(report, indent=2) + '\n')
sys.exit(int(status))
