#!/usr/bin/env python3
"""Run from the packaged kit. Never install a kext or mount an EFI."""
import argparse
import csv
import json
import os
from pathlib import Path
import re
import subprocess as sp
import tempfile
import time

root = Path(__file__).resolve().parent
os.chdir(root)
parser = argparse.ArgumentParser()
parser.add_argument('--baseline', action='store_true')
parser.add_argument('--compiler', action='store_true')
parser.add_argument('--rounds', type=int, default=3, choices=range(1, 101), metavar='1..100')
args = parser.parse_args()
mode = 'baseline' if args.baseline else 'RELEASE'
out = Path(tempfile.mkdtemp(prefix='EXP1-', dir=root.parent))
print(out, flush=True)
rows = []
info = {'mode': mode, 'checks': rows}
start = time.time()


def check(name, passed, detail=''):
    rows.append(dict(check=name, status='PASS' if passed else 'FAIL', detail=detail))
    print(rows[-1], flush=True)


def run(name, cmd, limit=90):
    try:
        p = sp.run(cmd, capture_output=True, timeout=limit, text=True, errors='replace')
        (out/(name+'.log')).write_text(p.stdout+'\n'+p.stderr)
        return p.returncode == 0, p.stdout
    except (OSError, sp.TimeoutExpired) as e:
        (out/(name+'.log')).write_text(str(e))
        return False, ''


def finish():
    info['seconds'] = round(time.time()-start, 2)
    (out/'results.json').write_text(json.dumps(info, indent=2))
    with (out/'checks.csv').open('w') as f:
        writer = csv.DictWriter(f, fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)
    (out/'report.txt').write_text(mode+' | '+info.get('uuid','?')+'\n'+'\n'.join(
        f"{r['status']} {r['check']} {r['detail']}" for r in rows))
    raise SystemExit(int(any(r['status']=='FAIL' for r in rows)))


expected = json.loads((root/'identity.json').read_text())[mode]
loaded = sp.check_output(['/usr/bin/kmutil','showloaded','--list-only'], text=True)
for kext, (version, uuid) in expected.items():
    ok = re.search(re.escape(kext+' ('+version+')')+r'\s+'+re.escape(uuid)+r'\b', loaded, re.I)
    check(kext, bool(ok), version+' '+uuid if ok else 'identity mismatch')
    if ok and kext.endswith('.WhateverXe'):
        info['uuid'] = uuid
if any(r['status']=='FAIL' for r in rows):
    finish()
display = sp.check_output(['system_profiler','SPDisplaysDataType'], text=True)
check('46A3 Metal', '0x46a3' in display.lower() and 'Metal Support: Metal' in display)
accel = sp.check_output(['ioreg','-r','-c','IOAccelerator','-d','1'], text=True)
check('IntelAccelerator', any('IntelAccelerator' in line and 'active' in line for line in accel.splitlines()))
registry = sp.check_output(['ioreg','-rd1','-c','IORegistryEntry'], text=True)
flags = dict(re.findall(r'"WEXE6RPS(\w+)Enabled" = (Yes|No)', registry))
check('RPS', flags == dict(Response='Yes', Efficient='Yes', V3='Yes' if args.baseline else 'No'), str(flags))
for label in ('batt','therm'):
    run(label, ['pmset','-g',label])
for i in range(args.rounds):
    for name, cmd in [('render',['probe/EngineProbe','--verify']), ('compute',['probe/MetalContracts']),
                      ('tickets',['probe/Tickets']), ('pool',['probe/Pool']),
                      ('pipeline',['apps/PipelineIdentity']), ('pacer',['apps/FramePacerTests']),
                      ('motion',['apps/ColorMotionTests','apps/Motion.metallib'])]:
        key = name+str(i)
        ok, _ = run(key, cmd)
        check(key, ok)
ok, samples = run('adjacent', ['probe/Adjacent'], limit=180)
check('adjacent draw A/B', ok and len(samples.splitlines()) == 69)
if ok:
    (out/'adjacent.csv').write_text(samples)
for codec in ('h264','hevc','main10'):
    cmd = ['apps/XePlayer','--smoke','3','--frame-gen','apps/Motion.metallib','--wex-graphics']
    if codec == 'main10':
        cmd.append('--p010-fg')
    ok, raw = run(codec, cmd+['apps/'+codec+'.mp4'])
    try:
        r = json.loads(raw)
        fg = r['frameGeneration']
        check(codec, ok and r['smokePassed'] and fg['presentedGenerated']>0 and not fg['failures'] and not fg['fallbacks'],
              str(r['presentationIntervalMs']))
    except (ValueError, KeyError, TypeError):
        check(codec, False, 'missing player metrics')
if args.compiler:
    ok, _ = run('compiler', ['python3','native/Qualification/Compiler/run.py', info['uuid'], str(out/'compiler')], 900)
    check('ICB and archives', ok, 'see compiler/results.json')
ok, raw = run('gpu-events', ['/usr/bin/log','show','--last',str(int(time.time()-start)+1)+'s',
        '--style','ndjson','--predicate','process == "kernel" AND (eventMessage CONTAINS[c] "GPU hang" OR eventMessage CONTAINS[c] "GPU panic" OR eventMessage CONTAINS[c] "GPU restart")'])
try:
    events = [json.loads(line) for line in raw.splitlines() if line.strip()]
    clean = len(events) == 1 and events[0].get('finished') == 1 and events[0].get('count') == 0
except (ValueError, AttributeError):
    clean = False
check('GPU events during run', ok and clean, 'unified log')
panics = [p for p in Path('/Library/Logs/DiagnosticReports').glob('*panic*') if p.stat().st_mtime>=start]
check('new panic reports', not panics, str(len(panics)))
ok, raw = run('power', ['/usr/bin/sudo','-n','/usr/bin/powermetrics','--samplers','cpu_power','-i','1000','-n','3'])
if ok and raw.strip():
    check('power collection', True, 'post-test only')
else:
    rows.append(dict(check='power',status='SKIP',detail='powermetrics unavailable'))
finish()
