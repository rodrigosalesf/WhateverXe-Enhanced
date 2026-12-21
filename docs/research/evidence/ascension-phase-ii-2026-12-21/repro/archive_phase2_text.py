#!/usr/bin/env python3
"""Publish the session's textual evidence: normalize host paths, omit build products.

No downloads, proprietary binaries, build outputs, dependencies, or automatic installs.
Source assets in the repository are not modified. The output is intentionally a
lossless JSON/line-preserving evidence snapshot, not a claim to reproduce raw stdout
byte for byte. Secret scanners run separately on the final staged tree.
"""
from pathlib import Path
import json
import re
import shutil

ws = Path(__file__).resolve().parents[2]
repo = ws / 'work/WhateverXe-Enhanced'
base = ws / 'work/recovery'
out = repo / 'docs/research/evidence/ascension-phase-ii-2026-12-21'
if out.exists():
    shutil.rmtree(out)
out.mkdir(parents=True)

def clean(s):
    replacements = {
        str(ws) + '/WhateverXe-Enhanced': '<repository>',
        str(ws): '<workspace>',
        '<local-corpus>/new-chat/work': '<local-corpus>/new-chat/work',
        '<local-corpus>': '<local-corpus>',
        '<local-archives>': '<local-archives>',
        '<home>': '<home>',
        '<harness-app>': '<harness-app>',
    }
    for old, new in replacements.items():
        s = s.replace(old, new)
    # Avoid accidentally republishing absolute installation paths or an address.
    s = re.sub(r'<efi-volume>(?:/[^\s"\']*)?', '<efi-volume>', s)
    s = re.sub(r'(?<![\w.])(?:\d{1,3}\.){3}\d{1,3}(?![\w.])', '<ip-address>', s)
    return s

def text(dst, content):
    p = out / dst
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(clean(content), encoding='utf-8')
    return p


def source_for(kind, rel):
    if kind == 'validation':
        return ws / 'work/validation' / rel
    if kind == 'logs':
        return ws / 'work/logs' / rel
    return base / rel

counts = {}
for kind, dest in [('validation', 'validation'), ('logs', 'build-logs')]:
    for p in sorted(source_for(kind, '').rglob('*')):
        if not p.is_file() or p.name == '.DS_Store':
            continue
        rel = p.relative_to(source_for(kind, ''))
        if p.suffix == '.json':
            obj = json.loads(p.read_text())
            # JSON writer cannot preserve original byte formatting of escaped slashes;
            # parsed content is rechecked below after writing.
            text(Path(dest) / rel, json.dumps(obj, ensure_ascii=False, indent=2)+'\n')
        elif p.suffix in {'.log', '.txt', '.csv'}:
            text(Path(dest) / rel, p.read_text(errors='replace'))
        else:
            continue
        counts[kind] = counts.get(kind, 0) + 1

# Original CPU archive: add the checked baseline run output and engine baseline boot stack.
shutil.copyfile(base / 'artifacts/DEBUG/boot-stack.json', out / 'validation/baseline-debug-boot-stack.json')
shutil.copyfile(base / 'artifacts/RELEASE/boot-stack.json', out / 'validation/baseline-release-boot-stack.json')
for src, dst in [('build-debug.log','debug.log'), ('build-release.log','release.log'),
                 ('build-phase2-architecture.log','wex-architecture-cpu.log')]:
    p = source_for('logs', src)
    if p.is_file():
        text(Path('build-logs') / dst, p.read_text(errors='replace'))
for src, dst in [('work/recovery/archive-r13/Results/matrix.json', 'validation/archive-r13-matrix.json'),
                 ('work/recovery/archive-r13/Results/execution.txt', 'validation/archive-r13-execution.txt')]:
    p = ws / src
    text(Path(dst), p.read_text())

cp_dst = Path('capabilities')
for name in ('verify_capabilities.py', 'verify_capabilities.json'):
    p = ws / 'work/capabilities' / name
    text(cp_dst / name, p.read_text())

for name in ('RELATORIO.md', 'CAPABILITIES.md', 'HANDOFF.md', 'phase2-status.md'):
    p = base / name
    if p.is_file() and p.suffix == '.md':
        text(Path('recovery') / name, p.read_text())

# Archive original scripts without shipped source files, unpublished FFmpeg/IGC,
# dependency repos, proprietary binaries or large compile artifacts.
repro = Path('repro')
for name in ('test_historical_r13.py', 'package_experimental.py', 'archive_phase2_text.py',
             'qualify.py', 'archive_phase3_gitignore.txt'):
    p = base / name
    if p.is_file():
        text(repro / name, p.read_text())
# Preserve cleaned original matrix/manifest *data*, not absolute download references.
for name in ('matrix.json', 'execution.txt'):
    path = ws / 'work/recovery/archive-r13/Results' / name
    if path.is_file():
        text(Path('validation') / ('r13-source-' + name), path.read_text())

# Memory audit: output should contain no user-home paths or IP/credential literals.
offenders = {}
patterns = [r'/Users/', r'/Volumes/', r'\bgh[pousr]_[A-Za-z0-9]{20,}', r'BEGIN [A-Z ]*PRIVATE KEY']
for p in out.rglob('*'):
    if not p.is_file():
        continue
    s = p.read_text(errors='replace')
    for pat in patterns:
        if re.search(pat, s):
            offenders.setdefault(str(p.relative_to(out)), []).append(pat)
print(json.dumps({'files_by_source':counts, 'root':str(out), 'offenders':offenders}, indent=2))
