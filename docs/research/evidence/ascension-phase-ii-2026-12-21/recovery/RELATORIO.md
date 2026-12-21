# Recuperação seletiva — Phase II (acervo: acervo)

Escopo: fontes originais reais (não apps) de WEX Motion / Motion Core / XePlayer e checkpoints GPE/NGA;
relevância para NGA 20–24, Breakthrough/Native Experience, IOSurface NV12/P010, E6. Somente leitura no acervo
(`<local-corpus>/...`) e em `work/WhateverXe-Enhanced`; escritas apenas em `work/recovery/`.

## Resposta curta

- **Árvore estável para incorporar: `gpe-52690b8/`** = commit `52690b8f3aca7f49fdbb008ffc42c05e72a7872f`
  (branch `experiment/wex-native-experience`, origem local `<local-corpus>/2026-12-19/new-chat-17/work/gpe`,
  também `.../work/wex-deep` em `108e339` só com mudanças de kext). Bundle `Manifest/native-source.bundle` verificado.
  A árvore local `WhateverXe-Enhanced-Native-Experience/` (mesma pasta) confere **108/108** em `Manifest/SHA256SUMS`.
  Prova de build é de 19/12 (Acer 46A3, macOS 26.7.3 25G342); **não foi recompilada hoje**.
- **Não incorporar diretamente o checkpoint `WEX-Breakthrough-Integrated/`**: `SHA256SUMS` falha em 13/46
  arquivos (`Documentation/WEX-OPERATION-BREAKTHROUGH.md`, `Laboratory/XePlayer`, `Manifest/motion-commit.txt`,
  `baseline-30.log`, `Validation/Boot/tools/physical/acer-boot.py`…). É pacote montado mais antigo (motion-commit
  `fba99e0`, kexts “GPE Release” `9a81370` sem git), não é a árvore mais estável/verificada.
- Tudo em `work/recovery/` foi extraído por `git archive` do store `work/WhateverXe-Enhanced` (objetos já presentes
  no repo; os bundles antigos só declaram heads). Diffs: 0 contra o git para os 3 checkpoints.

## 1. `gpe-52690b8/` — recomendado (Native Experience, pós GPE)

Commit: `52690b8f3aca7f49fdbb008ffc42c05e72a7872f` — “Record Native Experience Acer validation and boot checkpoint”
(2026-12-19 23:56:20 -0300), branch `origin/experiment/wex-native-experience`. Mesmo SHA em `.../new-chat-17/work/gpe`
e `.../wex-deep`. KeXts: `9a81370` GPE Release (candidato), mesmo par de `candidate.json`.

Conteúdo em `tools/motion/` (23 arquivos, 231 KB totais motion+player): `main.swift` (22.575 B),
`CapturePreview.swift` (33.821 B), `MotionCore.swift` (7.268 B), `BlockFlow.swift`, `FramePacer.swift`,
`SpatialScaler.swift`, `MetalFXProbe.swift`, `VideoLuma.swift`, `ColorMotionTests.swift`, `FramePacerTests.swift`,
`flow.metal`, `spatial.metal`, `fidelityfx_spatial.h`, `flow_reference.py`, `quality.py`, `test_flow_reference.py`,
`check-capture.py`, `check-player-fg.py`, `check-wxf-priority.py`, `CaptureFixture.swift`, `WEXMotion-Info.plist`,
`build-app.sh`, `build-player.sh`, `run.sh`.
`tools/player/`: `main.swift` (67.238 B; md5 cd067793), `Info.plist`, `cadence.sh`, `direct.sh`,
`direct_lab.sh`, `proxy.sh` (6 arquivos; total 30 com motion).

Evidência copiada: `Validation/Breakthrough/` (logs `motion-1080p30.log`, `p010-native.log`, `capture-appkit.log`,
`hard-cut.log`, `lookahead-*.log`, `summary.json`, `WXF1/`) e `Validation/ApplicationCompatibility/` (Chrome/AppKit/AVKit).
Docs: `WEX-OPERATION-NATIVE-EXPERIENCE.md` (tabela de medições e limites), `WEX-OPERATION-BREAKTHROUGH.md`,
`WEX-ENGINEERING-CHECKPOINT.md`, `WEX-ACER-BOOT-VALIDATION.md`, `LEIA-ME.md`.
Links externos citados: Actions run https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50572559409
(artefatos Intel 17344380388 e CPU 17343977913); Breakthrough run 50567383002.
Maturidade relatada: P010 FG opt-in SDR 155 intermediários; PQ zero; XePlayer 17,54 ms vs 51,37 ms (1080p30);
WindowServer/Liquid Glass sem alteração; boot não validado. Opera com `--p010-fg` opt-in; saída 8 bits.
Um teste externo de app/Chrome; export 10-bit SDR limitado. **GPE/kexts não fazem parte do recovery** (só app/Core/player).

## 2. `nga23-7-motion-runtime-42b23c7/` — variante mais recente de Motion (opcional)

Commit `42b23c7` (2026-12-20 15:08:51 -0300) “Batch the XePlayer Motion flow graph in one compute encoder”,
branch `origin/codex/nga23-7-motion-runtime`, derivado do checkpoint acima. Diff `52690b8..42b23c7` só em
`BlockFlow.swift` (encoding batched opt-in `WEX_MOTION_BATCHED=1`), `MotionCore.swift` (`flowEncoding`),
`main.swift`, `ColorMotionTests.swift`, `build-player.sh` e `tools/player/main.swift` (51 linhas).
Não trouxe logs novos de build/validação deste ciclo; sem evidência de regressão. Serve como patch de performance
sobre a árvore 1, não como substituição sem recompilar/testar.

## 3. `wex-motion-breakthrough-fba99e0/` — predecessor (referência)

Commit `fba99e0ab63d8b513c030c0863d4e5efd21a7498`, branch `origin/experiment/wex-motion-breakthrough`
(28 arquivos; sem `FramePacer.swift`, `FramePacerTests.swift`, `p010-native`...). Base do `WEX-Breakthrough-Integrated`
(fonte/bundle antigo). Branch irmã antecessora `6d4e9e5` = XePlayer color pacing (já contido em 52690b8).

## 4. Outras árvores localizadas (NÃO extraídas — sem fonte motion/player melhor)

- `2026-12-20/new-chat-3/work/`: `WhateverXe-NGA21`, `NGA23`, `NGA231`…`NGA236`, `NGA240`, `WhateverXe-Renaissance`,
  `WhateverXe-System238`, `XePlayer-Renaissance` — **sem `.git`**, 10–11 MB cada; `tools/player/main.swift` (43.357 B,
  md5 4fe78797) é o XePlayer antigo baselino, idêntico em todas (incluindo NGA21/23/…); NÃO têm `tools/motion/`.
  EXCEÇÃO: `XePlayer-Renaissance/tools/player/main.swift` = 68.953 B (md5 865ccc96), maior que o de GPE (67.238 B) —
  mas não há motion junto; é branch `codex/nga23-7-operation-renaissance` (`d30c181`), possivelmente candidato a unir a Motion de 52690b8 (não verificado).
- `2026-12-20/new-chat-4/work/WhateverXe-NGA22` — sem git, player antigo.
- `2026-12-20/new-chat-5/work/WhateverXe-Enhanced` — git `codex/nga24-render-icb-layout @ 3a1e7d4` (20/12); player antigo;
  `2026-12-21/new-chat/work/WhateverXe-Enhanced` — `codex/nga24-beyond-barriers @ b1eaf5b` (3 mudanças locais); player antigo;
  `alpha/beta/delta/epsilon/gamma` sem `.git` e só player antigo. `tools/motion` está APENAS nos commits GPE/breakthrough/NGA23-7.
- `2026-12-19/new-chat-17/work/`: `gpe/` e `wex-deep/` (108e339, +2 commits kext) são os reais; `WEX-Breakthrough-Integrated`,
  `WhateverXe-Enhanced-Native-Experience` são pacotes montados (não repos).

## 5. Dependências (build)

- `work/wex-build/build/dependencies/Lilu` — `e4748cc081bf060302c7d3c44a643ce1d11b7e1d` (acidanthera/Lilu, “Fix address slot
  overruns causing AMDSupport panics (#102)”), clone parcial (`blob:none`), limpo.
- `work/wex-build/MacKernelSDK` — `05094e5e88cec7caedbfb35e8449ed0db94bf95b` (acidanthera/MacKernelSDK, “fix: availability
  check IOHIDDevice::setProperty”), limpo; contém `Library/{kmod,universal,x86_64}`.
- `work/wex-build/Lilu.kext` (pré-compilado, Contents/Resources) e `work/logs/build-deps-{lilu,mackernelsdk}.log`.
- **NÃO toquei/removi** `work/wex-build` nem `work/WhateverXe-Enhanced/work/wex-build` (worktree build em andamento;
  `.git/worktrees/wex-build/gitdir` aponta para `default-workspace/work/WhateverXe-Enhanced/work/wex-build/.git`).
- O Makefile do Xcode não foi inspecionado; build script local procura Lilu.kext/MacKernelSDK (ver AGENTS.md linha 74: “local ignored dependencies”).

## 6. Licenças e avisos

- `LICENSE-WhateverXe.txt` (cópia em `../LICENSE-WhateverXe.txt`): BSD-3-Clause, Copyright (c) 2018, vit9696 (base WhateverXe).
- `LICENSE-FidelityFX.txt`: MIT, Copyright (c) 2021 Advanced Micro Devices, Inc. (header de `tools/motion/fidelityfx_spatial.h`;
  port FSR/EASU). Manter avisos nos arquivos originais.
- Swift/MSL novos do projeto não têm cabeçalho de licença próprio; herdam o LICENSE.txt raiz. Lilu é BSD-3 (Lilu e MacKernelSDK
  têm LICENSE.txt próprios nos diretórios acima).
- FidelityFX exige (MIT) preservar copyright/license; `fidelityfx_spatial.h` deriva AMD FidelityFX.

## 7. Lacunas

- Builds atuais: nada foi compilado no recovery; builds/testes de 19/12 são registros (logs) do Acer, não reprodução aqui.
- P010: só luma e FG SDR com saída 8 bits; PQ com zero intermediários; sem prova de boot GPE; Chrome/AppKit só; jogos pendentes.
- IOSurface NV12/P010: XePlayer baseline 52690b8 mantém `WexPlanarSurfaces` (importa IOSurface NV12/P010 e luma R16Unorm);
  caminho de importação direta mais novo está em `codex/nga23-7-xeplayer-planar @ 6eb5031` (não extraído como árvore; diff 6eb5031..42b23c7 inclui o batching).
- NGA20/21/23.1–23.6/23.8/NGA24 existem como branches no repo local (objetos presentes, ver `git branch -r`), mas os
  workdirs `WhateverXe-NGA*` não são git e têm só o XePlayer antigo; não há Motion neles.
