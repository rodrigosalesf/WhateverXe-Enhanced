# Capacidades reais — ICB / Binary Archives / compilador (frente independente)

Resumo factual do acervo já produzido; **nenhuma sonda, kext ou validação foi alterada nesta frente**.
Máquina: macOS 26.7.3 (25G342), x86_64, Xcode 26.5 (17F42); GPU Intel 46A3 (`MTLIGAccelDevice`, 0x100000605–0x100000607, reportada como "Intel(R) TGL Unknown", Metal Support: Metal 2 em `system_profiler`).

## O que existe (evidência original)

| Fato | Evidência exata |
|---|---|
| Base Metal funciona | R1 `01-system.txt` (Metal 2, IGAccel); R11 `Results/matrix.csv`: baseline/private/managed-buffer/compute-chain/gpu-indirect PASS, 4096 itens validados, 0 mismatches; `06-heap-private.txt` PASS |
| Buffer GPU-indireto funciona | R4 `10-summary.txt`: `test-gpu-dispatch` ("GPU-generated arguments: 128 1 1") e `test-gpu-draw` ("GPU-generated draw arguments: 3 1 0 0") com 0 mismatches |
| Draw comum/indexado/argument buffer funcionam | R4 `test-direct-draw.txt`, `test-indexed-draw.txt`, `test-argument-buffer.txt` — 0 mismatches |
| ICB nativo (MTLIndirectCommandBuffer) NÃO é alocável | R7 `summary.txt` (`icb-compute`, `icb-render`, `icb-compute-explicit`, `icb-compute-inherit`, `icb-render-explicit`, `icb-render-inherit`): `ICB allocation returned nil`; R8 idem nos 16 casos (render/compute × inheritPipelineState × …); R9 `ICB render allocation: FAIL`, `ICB compute allocation: FAIL` |
| Pipeline ICB falha no compilador Xe | R4 `10-summary.txt`: `Xe compiler unsupported fragment state` (render) e `Xe compiler unsupported compute state` (compute), `CompilerError Code=2`; R8 `runtime-icb` e offline 2.3/3.0/4.0 idem; R7 `pipeline-icb` |
| Descritor off-screen tipo "serialized request" também rejeitado | `new-chat/work/gamma-data/api-cases.log`: `Xe compiler unsupported serialized request` |
| Binary Archives indisponível | R7/R8 `archive`: `MTLBinaryArchiveDomain Code 4`, "This legacy driver has no target architecture for binary archives"; R9 `ARCHIVE: FAIL`; R13 `Results/08-archive.txt` |
| Heap: só privado | R11: `06-heap-private.txt` PASS; `07-heap-managed` e `08-heap-shared` falham com `SIGABRT` em `makeHeap` (R10 `heap.txt`: exit 134) |
| Metal 3 ausente | R13 `execution.txt`: `Metal3: false`; `mac1/mac2/common3` true, argument buffers ok |
| Draw/batch reutilizável e culling existem | R13 `execution.txt`: 8 modos `PASS`, `TOTAL_VALIDATED_PIXELS 15728640`, 0 mismatches; batch/gpu-batch 1 draw call, mesmos SHA-256 do caminho direto; NÃO é ICB |
| Batching é rota própria, não ICB | `new-chat/work/gamma/tools/physical/nga236-icb/README.md`: `wex-gpu-stream-v1` uses ordinary Metal pipelines to generate/interpret private commands; "cannot accept ... an Apple MTLIndirectCommandBuffer"; logs `capture-2-device.log`, `build-1-sv.log`, `runs`: `route=wex-gpu-stream-v1 native_icb=false conventional_indirect=false storage=private` |
| Driver original tem símbolos ICB (dead code/contrato de classe) | R5 `06-compiler-evidence.txt`: strings `supportsGFXIndirectCommandBuffers`, `supportsCMPIndirectCommandBuffers`, `newIndirectCommandBufferWithDescriptor:maxCommandCount:options:`, `{sIGIndirectRenderCommandHeader=…}` em `AppleIntelTGLGraphicsMTLDriver`; presença de string não prova implementação |

## Leitura do escopo / bloqueio

- **Bloqueio real no limite do driver/compilador legado TGL (16.0.32), não no kext WhateverXe**: pedir `newIndirectCommandBuffer` → `nil`; pedir PSO ICB → `CompilerError 2 "unsupported … state"`; pedir BinaryArchive → `Code 4`. As três rotas nativas falham antes de qualquer decode/dispatch e sem relação com o baseline do driver. Fase atual do harness: research (limitações de API real documentadas acima; o limite de 429 aux hrs mencionado pelo lead não é um achado deste acervo).
- Sem modificação de kext, sem API-validation desligada: todos os logs R7–R13 foram com validação Metal ligada; `capture-2-sv.log` mostra `Metal GPU Validation Enabled`.
- Rota compatível comprovada é **emulação própria por buffers GPU-indiretos + shaders comuns + replay privado** (`TranslatedICB`/`wex-gpu-stream-v1`): tests PASS 7 slots, 3 fases, range/binding por GPU, alias recusado, geração mista recusada, reset/replay/segunda fila, render RGBA8/depth32 `less`, 3584 amostras por alvo — `gamma-data/capture-2-device.log`, `four-first.log`, `retake-2.log`.
- Limitação a declarar ao core/relatório: `TranslatedICB`/WexMetalContracts é **API privada/adotada pelo cliente** (biblioteca estática + shader `TranslatedICB.metallib`, header `WexICBProgram.h`), aceita subconjunto tipado (compute 2 entradas+1 saída, triângulos, depth `less`), exige 1–1024 slots, arena `uint32` acompanhada, pipeline herdado no submit; **não** substitui `MTLIndirectCommandBuffer` da Apple para apps arbitrárias; não acelera geração completa nem apps externos; não garante cache nativo de binary archive.
- Veredito: ICB nativo e Binary Archives = **pendência real de plataforma** (driver Xe legado), não destravável por configuração de kext sem alterar validação; rota pública atual = `wex-gpu-stream-v1` validado.

## Próximo experimento discriminante (único que ainda faria sentido)

1. Comparar `objc_method_list`/`IMP` de `MTLIGAccelDevice -newIndirectCommandBufferWithDescriptor:…` no bundle carregado vs `MTLIGAccelCommandQueue` (passo 1: só leitura estática do binário já extraído em R5 `Static/`, sem executar no driver). Predição: método presente e retornando `nil` (ou não respondido), não apenas stub ausente.
2. Se e somente se houver stub inerte, um teste de **dseguinte** com uma instância mínima de PSO ICB criada por descritor serializado (`unsupported serialized request` já observado) para separar "alocador não implementado" de "contrato do objeto não suportado".
   Critério de sucesso: alocação não nula e `executeCommandsInBuffer` com pixels corretos; sem isso, permanece bloqueado.

## Fontes públicas relevantes

- Apple, MTLIndirectCommandBuffer — https://developer.apple.com/documentation/metal/mtlindirectcommandbuffer/ (contrato público consultado pelo próprio `README.md` do WexICB)
- Apple, MTLBinaryArchive — https://developer.apple.com/documentation/metal/mtlbinaryarchive/ (mesmo motivo: falha `MTLBinaryArchiveDomain 4` do driver legado)
- Apple, MTLGPUFamily — https://developer.apple.com/documentation/metal/mtlgpufamily/ (supportsGFXIndirectCommandBuffers define o gate de família)
- README local: `new-chat/work/gamma/tools/physical/nga236-icb/README.md` (rota WexICB) e `E5-FINALIZATION.md` (deferimento Metal 3)

## Caminhos

- R4 `10-summary.txt`, `01-environment.txt`: `<local-archives>/WEX-ICB-Bridge-R4-20261221-130308/`
- R5 strings/API: `<local-archives>/WEX-ICB-Bridge-R5-20261221-130636/`
- R7/R8 `summary.txt`, R9 `summary.txt`, R11 `Results/`, R13 `Results/execution.txt` e `08-archive.txt`
- WexICB: `<local-corpus>/new-chat/work/gamma/tools/physical/nga236-icb/` e `…/gamma-data/{build-1-sv.log,candidate-device.log,capture-2-*.log,api-cases.log}`
- Verificação estática reproduzível: `work/capabilities/verify_capabilities.py` (somente leitura, sem GPU; o JSON gerado em `verify_capabilities.json` pode conter ajustes de regex pendentes — a evidência fonte são os arquivos originais acima).
