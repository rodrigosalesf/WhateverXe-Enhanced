#!/usr/bin/env python3
"""Assemble this lab's incomplete Phase II evidence, without installing anything.

This is a reproducibility archive, not a kext R.C. or distributable app release.
Include current engine commit-source + precise logs/binaries and clearly identified
baseline build artifacts for comparison only. No external downloads or running GPU.
"""
from datetime import datetime, timezone
import hashlib
import json
import platform
import shutil
import subprocess
from pathlib import Path
import zipfile

ws = Path(__file__).resolve().parents[2]
repo = ws/'work/WhateverXe-Enhanced'
out = ws/'dist'
root = out/'WhateverXe-Enhanced-0.9.0-phase2-exp1'
if root.exists():
    shutil.rmtree(root)
root.mkdir(parents=True)
out.mkdir(parents=True, exist_ok=True)

def sha(p):
    h = hashlib.sha256()
    with p.open('rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()

def cp(src, dest):
    dest = root/dest
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)
    return dest

def logcp(src, dest):
    dest = root/dest
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)
    return dest

def git(*args):
    return subprocess.check_output(['git', *args], cwd=repo, text=True).strip()

head = git('rev-parse', 'HEAD')
state = 'dirty' if git('status', '--porcelain') else 'clean'
# Entire tracked tree at the delivered integration commit, including licensed
# apps and engine; can be checked against parent references without private files.
subprocess.run(['git','archive','--format=tar.gz','-o',str(root/'SOURCE.tar.gz'),head],cwd=repo,check=True)
(root/'UPSTREAM-BASELINE.tar.gz').write_bytes((ws/'work/recovery/sources/WhateverXe-Enhanced-d0065a4.tar.gz').read_bytes())
versions = {'operation':'WhateverXe-Enhanced — Architectural Ascension Phase II',
    'version':'0.9.0-phase2-exp1','classification':'experimental, NOT release candidate',
    'deployment_kext_version_observed':'0.9.0','compiled_baseline_nominal_kext_version':'0.8.5',
    'installed_or_EFI_modified':False,'repo_head':head,'repo_worktree_for_tracked_files':state,
    'base_main':'d0065a4eeb30aa97c4c4746b271c9255458bb317',
    'recovered_pr116':'e93929f41e2f0914d3bd673a9a769d5aac62e5aa',
    'recovered_pr117':'c871952f6d4c94188a8c2303d59da1e36946088b',
    'source_basis_motion_player':'52690b8f3aca7f49fdbb008ffc42c05e72a7872f',
    'engine_commit':'d11c3577d2e0184e137420109289d97992c16d31',
    'platform':'macOS '+platform.mac_ver()[0],'machine':platform.machine(),
    'packaged_utc':datetime.now(timezone.utc).isoformat(),
    'qualification':{'base_rebuild_N3':True,'base_CPU_221_pass':True,'native_engine_compile_N3':True,
      'direct_single_quad_N4':True,'instanced_preserved_pixels_N5':False,
      'motion_AB_N5':False,'performance_N6':False,'prolonged_N7':False,'native_ICB':False,'BinaryArchives':False},
    'validation_caution':'The latest package-stage engine source contains experimental fixes; binary transcripts refer to explicitly dated moments. Use logs filenames and SOURCE history; not a qualified build.'}
(root/'RELEASE-STATUS.json').write_text(json.dumps(versions, indent=2)+'\n')

# Checked source and intermediate binaries from build sessions. Do not look like RC.
for rel in ['native', 'docs/research/ASCENSION-PHASE-II-ARCHITECTURE.md','docs/research/ASCENSION-PHASE-II-BUILD.md',
            'docs/research/ASCENSION-PHASE-II-CHANGELOG.md','docs/research/ASCENSION-PHASE-II-LIMITATIONS.md',
            'native/README.md','native/scripts/build-apps.sh','native/WEXGraphics/Package.swift','native/EngineProbe/Package.swift',
            'native/MotionCore/Sources/WEXMotionCore/MotionCore.swift']:
    p = repo/rel
    if p.is_file():
        cp(p, 'Documents'/p.relative_to(repo))
        continue
    for f in sorted(p.rglob('*')):
        if f.is_file() and not any(part in ('.build','__pycache__','.DS_Store','build') for part in f.relative_to(repo).parts):
            cp(f, 'Documents'/f.relative_to(repo))

for p in sorted((ws/'work/validation').rglob('*')):
    if p.is_file() and p.stat().st_size <= 20 << 20 and not p.is_symlink():
        cp(p, 'Evidence/validation'/p.relative_to(ws/'work/validation'))
for p in sorted((ws/'work/logs').glob('*')):
    if p.is_file() and p.name.startswith(('build-', 'lead-', 'engine-', 'archive-r13-')):
        cp(p, Path('Evidence/build-logs')/p.name)
for p in [ws/'work/build/lead-fix/libWEXGraphics.dylib', ws/'work/build/lead-fix/WEXGraphics.swiftmodule',
          ws/'work/build/lead-fix/WEXGraphics.abi.json', ws/'work/build/lead-fix/WEXGraphics.swiftdoc']:
    if p.is_file(): cp(p, Path('Lab/Last-Attempt-Engine')/p.name)
for p in [ws/'work/build/apps/wex/XePlayer', ws/'work/build/apps/wex/ABHost', ws/'work/build/apps/wex/libWEXGraphics.dylib',
          ws/'work/build/apps/baseline/XePlayer', ws/'work/build/baseline-motion/ColorMotionTests',
          ws/'work/build/baseline-motion/Motion.metallib']:
    if p.is_file(): cp(p, Path('Lab/Apps-and-Shader-Hosts')/p.name)
for p in [ws/'work/build/lead-probe/EngineProbe', ws/'work/build/lead-probe/libWEXGraphics.dylib']:
    if p.is_file(): cp(p, Path('Lab/Lead-Probe')/p.name)
for p in sorted((ws/'work/build/lead-probe').glob('*.swift')):
    cp(p, Path('Lab/Differential-Sources')/p.name)
for p in sorted((ws/'work/recovery/artifacts').rglob('*')):
    if p.is_file() and p.is_relative_to(ws/'work/recovery/artifacts'):
        cp(p, 'Lab/Baseline-Build'/p.relative_to(ws/'work/recovery/artifacts'))
for p in sorted((ws/'work/recovery/archive-r13/Images').glob('*.rgba')):
    cp(p, Path('Evidence/R13-raw-readback')/p.name)
for name in ('CAPABILITIES.md','RELATORIO.md'):
    cp(ws/'work/recovery'/name, Path('Documents/Recovery')/name)

# Explicit caveat about misaligned pool build vs current shipped engine experiment.
readme = [
 '# Experimental Phase II lab snapshot — 0.9.0-phase2-exp1',
 '',
 '**NÃO É RC. NÃO INSTALAR NO SISTEMA.** O snapshot contém trabalho incompleto de implementação, logs negativos e artefatos de laboratório.',
 'O setup experimenta Draw direct simples; instanced falha em matrix obrigatório de pixels. A A/B de Motion não passou.',
 'A kext recompilada de main é baseline reproduzível nominal 0.8.5/Compat 0.8.1, não substitui a instalação 0.9.0/Compat 0.8.1.',
 '',
 '- SOURCE.tar.gz: árvore rastreada do commit integrado (inclui fontes nativas e experimentos de shader, não build outputs).',
 '- UPSTREAM-BASELINE.tar.gz: main d0065a4, apenas código rastreado.',
 '- Documents/: documentação de estado, arquitetura, mudanças e limitações + fontes de aplicações para auditar.',
 '- Lab/Baseline-Build/: binários Debug/RELEASE reproduzíveis, NÃO um novo kext para o sistema.',
 '- Lab/Lead-Probe/: snapshot de uma execução que passou direct smoke e falhou verify. A API do shader claro dos logs pode diferir do último engine source.',
 '- Lab/Apps-and-Shader-Hosts/: hosts e apps opt-in que executam/ligam; NÃO promovidos como reprodução de vídeo funcional (MotionCore está inexistente na pasta; ver SOURCE).',
 '- Lab/Last-Attempt-Engine/: biblioteca sem assinatura após tentativas seguintes, dylib/diff; NÃO promovida.',
 '- Evidence/: logs, JSON, CSV e imagens originais da auditoria R13; ver matriz abaixo.',
 '',
 'Os executáveis podem depender de bibliotecas dinâmicas, arquivos de shader e entitlements. Recompilar na matriz indicada; não executar captura/desktop ou instalar kext ao abrir este pacote.',
 'Lista SHA256SUMS cobre todo arquivo do pacote menos ela mesma. As linhas success e failures não foram agregadas como se todas fossem aprovação.',
]
(root/'LEIA-PRIMEIRO.md').write_text('\n'.join(readme)+'\n')

matrix = [
 {'layer':'repository baseline main','operation':'build DEBUG/RELEASE','result':'PASS','maturity':'N3','evidence':'Evidence/validation/baseline-*-build-manifest.json'},
 {'layer':'repository baseline CPU','operation':'tools/test.py','result':'221 PASS / 0 FAIL / 74 optional omitted','maturity':'N4 CPU only','evidence':'Evidence/validation/baseline-cpu-results.json'},
 {'layer':'WEXGraphics','operation':'SwiftPM compile + clang compile + link','result':'PASS','maturity':'N3','evidence':'Evidence/build-logs/build-*'},
 {'layer':'WEXGraphics','operation':'direct one quad red + readback','result':'PASS','maturity':'N4','evidence':'Evidence/validation/lead-shader-smoke.log'},
 {'layer':'WEXGraphics','operation':'direct + instanced required colored quad matrix','result':'FAIL: 2 instances not correctly drawn; red clear remains','maturity':'below N5','evidence':'Evidence/validation/lead-shader-verify3.log, lead-reverify.log'},
 {'layer':'WEXGraphics','operation':'CPU indirect / GPU args / compaction / adaptive benchmark','result':'NOT QUALIFIED; no valid family benchmark','maturity':'N2 at most','evidence':'Evidence/validation/lead-debug-verify.log; no valid CSV'},
 {'layer':'MotionCore GPE baseline','operation':'BGRA midpoint, hard cut, unchanged / P010 half-float / pacer','result':'PASS fixture / no long capture','maturity':'N4-N5 (fixture, shader layer)','evidence':'Evidence/validation/baseline-motion.log; apps/baseline-motion-host-final.log'},
 {'layer':'MotionCore pooled / XePlayer linkage','operation':'build both opt-in apps against real WEXGraphics, codesign, architecture','result':'PASS build/link','maturity':'N3; no playback qual','evidence':'Evidence/validation/apps/verification.txt'},
 {'layer':'MotionCore pooled','operation':'ABHost 8 fixtures direct vs pool, readback/cut','result':'FAIL BGRA pair1 mismatch; direct repeated hashes varied','maturity':'below N5; FAIL','evidence':'Evidence/validation/apps/wex-ab-unqualified.log'},
 {'layer':'driver installed/EFI','operation':'physical boot, suspend, HDMI, brightness, Apple apps','result':'NOT RUN / NOT MODIFIED','maturity':'N0 for new change','evidence':'Evidence/validation/baseline-kexts-loaded.txt'},
 {'layer':'native ICB / Binary Archives','operation':'historical probes and audit','result':'BLOCKED / unqualified','maturity':'research only','evidence':'Documents/Recovery/CAPABILITIES.md'},
 {'layer':'R13 raw readback audit','operation':'archive images, matrix, sample hashes; no new GPU run','result':'4 rounds x 8 runs; rows 240; raw pixels 524288 / no RGBA diff; limitations','maturity':'archive only; not system N6','evidence':'Evidence/validation/r13-revalidation.json, archive-r13-verification.log'},
]
(root/'Matriz-antirregressao.csv').write_text('camada,operacao,resultado,maturidade,evidencia\n' + '\n'.join(','.join('"'+str(v).replace('"','""')+'"' for v in row.values()) for row in matrix) + '\n')

# Ensure evidence transcripts are at the names claimed by docs. The docs cite path names
# relative to the workspace, not to the extracted bundle.
for src,dst in [('baseline-kexts-loaded.txt', None)]:
    if not (root/'Evidence/validation'/src).exists():
        fallback = ws/'work/logs/baseline'/src
        if fallback.is_file(): cp(fallback, 'Evidence/validation'/src)

all_hashes = {}
for p in sorted(root.rglob('*')):
    if p.is_file() and p.name != 'SHA256SUMS':
        all_hashes[str(p.relative_to(root))] = sha(p)
(root/'SHA256SUMS').write_text(''.join(f'{v}  {k}\n' for k,v in sorted(all_hashes.items())))
archive = out/'WhateverXe-Enhanced-0.9.0-phase2-exp1.zip'
if archive.exists():
    raise SystemExit('Refusing to overwrite previous experimental archive; pick another version')
with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    for p in sorted(root.rglob('*')):
        if p.is_file():
            z.write(p, str(Path('WhateverXe-Enhanced-0.9.0-phase2-exp1')/p.relative_to(root)))
with zipfile.ZipFile(archive) as z:
    assert z.testzip() is None
archive.with_name(archive.name+'.sha256').write_text(f'{sha(archive)}  {archive.name}\n')
print(json.dumps({'archive':str(archive),'bytes':archive.stat().st_size,'files':len(all_hashes),
                  'sha256':sha(archive),'head':head,'source_state':state},indent=2))
