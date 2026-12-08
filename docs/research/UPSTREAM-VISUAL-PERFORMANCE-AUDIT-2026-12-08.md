# Auditoria upstream — desempenho perceptível e qualidade Xe-LP

Data 2026-12-08. Alvo Acer Aspire A515-57, i5-12450H, ADL-P 46A3, eDP 1080p60 6 bits, Tahoe 25G342. Base publicada CI486; último runtime compilado verificado CI727 (7f9059bc2ddcc1e219ac61b01bb9c8892ae5877e); telemetria f3b5d1ee785be1bd74a421f16aea82ff99ae1a64 com CI específica. Upstream default main 9092eb48c4865df1136d5f472339ae5c8c735e5c, release 0.8.7.

## Cobertura e método

Inventário paginado: [293 issues, 523 commits, 17 PRs e 15 releases](UPSTREAM-INVENTORY-2026-12-08.md), sem duplicar PRs como issues. Triagem de títulos/metadados, notas de releases/PRs, leitura dirigida dos corpos de issues prioritárias e alguns comentários. Não é revisão linha a linha de 523 diffs, de todos os comentários, anexos ou branches/forks. Companion Graphics: 10 releases e 12 PRs consultados; não inventariado integralmente em commits/issues nesta etapa. Os resultados são hipóteses e candidatos de engenharia, não implementações nem benchmarks no Acer. Complementa [ACC-01–16](UPSTREAM-ACCELERATION-RESEARCH-2026-12-08.md) sem duplicar trabalho.

## Novas frentes (continuação ACC-17–32)

| ID | Tema | Prioridade | Evidência / fonte | Próxima ação |
|---|---|---|---|---|
| ACC-17 | Latência de fence e frame pacing | P0 | #130, #280, #249 | Reproduzir atraso 100 ms; revisar sinalização e propriedade; medir p95/p99 de apresentação |
| ACC-18 | Custo de CPU no render pass | P0 | #147, #259, #280 | Perfil de WindowServer/WebKit GPU, pesquisa no companion; sem alterar binário assinado indiscriminadamente |
| ACC-19 | SafeForceWake CCS0 após reset | P0 | #298 | Comparar ABI exato, balanceamento e RC6; testes negativos |
| ACC-20 | Limite 1-PPC do scaler vs 2-PPC dos pipes | P0 | #304 | Verificar admissão do scaler separadamente da largura de banda de WM |
| ACC-21 | WebGL Safari e dependência CS | P0 | #276/#277 | Verificar pacote e política atual; admissão mínima e restrita com regressões |
| ACC-22 | Frequência efetiva e power gating | P1 | #292/#176/#269 | Leitura de fuses, PG, RPS e razões de limite, sem forçar potência |
| ACC-23 | Cadência real eDP / DPLL M/N | P1 | #274 | Medir refrescamento real; corrigir apenas discrepância demonstrada |
| ACC-24 | Fast path de superfície sem AUX | P1 | #301/#302 | Estudar semântica nativa; sem extrapolar offset TGL para 46A3 |
| ACC-25 | Integridade de scanout no desligamento | P1 | #282/#131/#189 | Layout/stride/SURF coerentes e vida útil de framebuffer |
| ACC-26 | Memória e vida útil de objetos | P1 | #47/#109 | Confirmar fix oficial do companion; não duplicar free |
| ACC-27 | Contenção do workloop e wake | P0 | #252/#102/#146/#104 | Ordem de locks e geração; integrar ACC-07 sem regressão |
| ACC-28 | WAIT_ON_SCANLINE e recuperação | P0 | #293/#267/#171/#230/#273 | Correlacionar display-off, fences e recuperação; não mascarar watchdog |
| ACC-29 | VP9 por hardware | P2 isolado | #295/#133 | Verificar legalidade/licenças, arquitetura e execução real; sem anunciar capacidade falsa |
| ACC-30 | DMC e estados DC profundos | P2 isolado | #87/#286 | Pesquisar firmware/contratos/energia; sem carregar blob de outra geração |
| ACC-31 | Qualidade fullscreen, RGB e link | P1 | #245/#290/#285/#256/#111/#310 | Investigar composição, cursor, profundidade e timing; Netflix fora do escopo |
| ACC-32 | Cobertura de render, shader, vídeo e compatibilidade | P1 | Graphics PR13/12/10, WEX PR270/198/231 | Qualificar versões e preservar ganhos existentes; Metal avançado suspenso |

## Evidências e critérios específicos

### ACC-17 — latência de apresentação
https://github.com/b00t0x/WhateverXe/issues/130
https://github.com/b00t0x/WhateverXe/issues/280
https://github.com/b00t0x/WhateverXe/issues/249

#130 (RPL-HX A78B, WEX 0.8.0 custom, Graphics 0.4.1): autor relata que conclusões aguardavam timer fixo de ~100 ms em IOAccelFenceMachine, canvas Chrome 13,8 Hz em painel 120 Hz, 20–44% de frames YouTube perdidos. Experimento signalStampUpdate com rechecagem após flush-notify; build tinha outras alterações e não prova resultado na CI727. #280 relata stutter e timeouts Core Animation no Graphics 0.4.6 mesmo com offscreen p95 1,19 ms e callback display-link mediana 16,67 ms. Não confundir callback VBlank, apresentação real e FPS do aplicativo. Investigar lost wakeup/flush, sequência de stamps, liveness, races, evitar sinalizar conclusão inexistente; medir latência submission→completion→presentation quando observável, p95/p99, jank e CPU. Reaproveitar V1 frame pacing e E6 responsiveness.

### ACC-18 — custo CPU do compositor
https://github.com/b00t0x/WhateverXe/issues/147
https://github.com/b00t0x/WhateverXe/issues/259
https://github.com/b00t0x/WhateverXe/issues/280

#259 fechada como duplicata de #147, não resolvida por fechamento. Em uma página CoreAnimation com 300 camadas, ~45% das amostras dentro de renderCommandEncoderWithDescriptor envolviam dladdr; ~6% CPU do processo WebKit GPU, custo desprezível no WindowServer nessa máquina. #147 relata WindowServer elevado no idle em outro equipamento. #280 confirma chamada no impostor.dylib 0.4.6 (hash cd415a30e111d9ad48e6dd1936d848c1e809821aa3770c93ae7c759a4454567c), nexo causal com stutter não provado. Estudar busca de intervalo de imagem qualificada e API dyld sem resolução de símbolo repetida; preferir fonte/upstream assinada. Testar unload/reload, ASLR, limites, concorrência, fallback; medir CPU/memória em workload equivalente. Não enfraquecer verificação de assinatura.

### ACC-19 — balanceamento ForceWake
https://github.com/b00t0x/WhateverXe/issues/298
https://github.com/coolchenK/WhateverXe/compare/main...coolchenK:WhateverXe:fix/tgl-ccs0-forcewake-underflow

Relato: caminho CCS0 de gatherKeyRingData libera domínio sem adquirir, pode causar underflow e RC6 zero após hang. Patch be0cc02 usa qualificação de assinatura/jump table e redireciona para epílogo; 229 testes e hardware RPL-P A7A0 Sequoia relatados. Verificar donor exato Tahoe/Graphics 0.4.6, se implementação similar já existe, se caminho é executável no 46A3; exigir prova de contagem balanceada inclusive falha e concorrência. Não silenciar diagnóstico válido. Integrar ACC-01/03/05.

### ACC-20 — scaler
https://github.com/b00t0x/WhateverXe/issues/304
https://github.com/Mou7s/WhateverXe/tree/fix/display13-scaler-cdclk
https://github.com/Mou7s/WhateverXe/actions/runs/47613834954

Relato RPL-P A7A0, 120Hz, 2880x1800→2560x1600: scaler necessita ~699,79 MHz, acima de 652,8 MHz CDCLK; donor admite 2× limite. Patch 8081d61 rejeita downscale incompatível e permite fallback GPU scaling; autor relata zero flicker/faults. Não contradiz 2-PPC para orçamento dos pipes/planos da CI724; são limites de componentes distintos. Confirmar Intel PRM/i915, análise de overflow, 60Hz, up/downscale, DSI, limite exato; não alterar WM de modo indiscriminado. No Acer 60Hz pode não manifestar.

### ACC-21 — Safari WebGL
https://github.com/b00t0x/WhateverXe/issues/276
https://github.com/b00t0x/WhateverXe/issues/277
https://github.com/b00t0x/WhateverXe/issues/202

#276 relata WebGL2 restaurado com admissão do arquivo CS da biblioteca Metal; #277 confirma dependência @loader_path/CS no Graphics 0.4.6 Tahoe, sem teste negativo no autor. Inspeção da CI727 kern_xe_data_policy.hpp confirma lista WebKitGPU contém impostor.dylib/libigdmd.dylib e não CS. Candidato concreto para investigar: confirmar dependência no pacote oficial assinado, versão e identidade, manter autorização existente estrita ao arquivo/processo e permissões previstas; não criar exceção geral de segurança. Testar nomes/paths incorretos, dependências por versão, integridade do pacote e WebGL2. Não requer novo suporte Metal.

### ACC-22 — power gating
https://github.com/b00t0x/WhateverXe/issues/292
https://github.com/b00t0x/WhateverXe/issues/176
https://github.com/b00t0x/WhateverXe/issues/269

#292 RPL-HX: frequência efetiva 1200 vs RP0 1450, PG_ENABLE não programado, relato de 1450 após alteração de PG e hysteresis; hipótese de limite OTHER/IccMax, não demonstrada no Acer. Não reproduzir constantes de Windows/desktop; verificar fuses, domínio, sequência RC6, ownership, política nativa, consumo e estabilidade de vídeo. Primeiro observação, depois candidato restrito se comprovado. Não elevar limite elétrico ou térmico.

### ACC-23/24 — timing e desempenho sem aumento de clock
https://github.com/b00t0x/WhateverXe/issues/274
https://github.com/b00t0x/WhateverXe/issues/301
https://github.com/b00t0x/WhateverXe/issues/302

#274 TGL 9A49: medição hardware 47,98655→59,983603 Hz após correção M/N de link de painel específico; aplicação continuou com transição 22→42 FPS. #302 relata FPS 22→42 com frequência/potência GT praticamente iguais; causa aberta e alternativas de cache/replay não resolveram. #301 fast path no-AUX de surface state (não AUX de painel), relato inicial ~32 vs 22 FPS, teto ~42, A/B não controlado. Investigar custo real, não prometer 45% ganho. Donor e ID exatos; preservar compressão, recursos e semântica nativa.

### ACC-25/26 — continuidade de imagem e memória
https://github.com/b00t0x/WhateverXe/issues/282
https://github.com/b00t0x/WhateverXe/issues/131
https://github.com/b00t0x/WhateverXe/issues/189
https://github.com/b00t0x/WhateverXe/issues/47
https://github.com/b00t0x/WhateverXe/issues/109

#282 relatório RPL-HX: descritor Y-tiled armado sobre superfície X-tiled/console linear no teardown; manter buffer liberável causou verde. Preservar layout, stride, tamanho e SURF no latch e propriedade até retirada; não manter framebuffer morto. Relevante ao artefato de shutdown do Acer, causalidade ainda aberta; comparar estudos V1 shutdown-color, gamma e continuidade. #47 leak POSH ~72 KiB/CB; fix oficial Graphics 0.4.4, confirmação do mantenedor e release. Patches locais de free incondicional causaram hangs em outros equipamentos; não reintroduzir. Qualificar memória ao longo do tempo com companion 0.4.6, diferenciar cache legítimo e leak, revisar #109 sem duplicar correções.

### ACC-27/28 — suspensão, deadlock e recuperação
https://github.com/b00t0x/WhateverXe/issues/252
https://github.com/Inward-dev/WhateverXe/tree/fix/display13-wake-gate
https://github.com/b00t0x/WhateverXe/issues/293
https://github.com/b00t0x/WhateverXe/issues/171
https://github.com/b00t0x/WhateverXe/issues/230
https://github.com/b00t0x/WhateverXe/issues/163

#252 ADL-P 46A6 relata 28/28 Deep Idle wakes em 21h+ com retry limitado de gate e BAR readiness; exige ordem de locks, revalidação de owner/generation e nenhuma espera sob lock incompatível. #293 ADL-P 4626: #234 melhorou nessa máquina com 0.8.7, mas WAIT_ON_SCANLINE/display-off e IOServiceTerminateThread causaram deadlock posterior. #230 i5-12450H/46A3 e 1080p60: watchdog sem sleep prévio, não atribuir tudo ao wake. #171 46A3 lentidão após recovery; ACC-01 L3CC é hipótese relevante. #163 concorrência RCS/CCS e workaround Intel; avaliar -wex-noccs existente e PRM, não desabilitar compute indiscriminadamente. Verificar #267/#273/#266/#117/#213/#262 como triagem complementar, sem declarar solução.

### ACC-29/30 — mídia e energia avançadas
https://github.com/b00t0x/WhateverXe/issues/295
https://github.com/rodgod-rr/XeVP9
https://github.com/b00t0x/WhateverXe/issues/133
https://github.com/b00t0x/WhateverXe/issues/87
https://github.com/b00t0x/WhateverXe/issues/286

#295 relata VP9 profile 0 (8 bits) por hardware 4K60, uma máquina A78B, biblioteca V9 e VA modificado. Profile 2 10 bits não implementado. Pesquisar arquitetura de vídeo, comandos HCP, segurança de buffers, direitos/licenças, assinatura e testes de vetores; sem burlar assinatura, anunciar codec não implementado ou integrar automaticamente ao main. Separar do H264 e do Metal avançado. #87 DMC ADL/RPL/DC5/DC6 como hipótese para estados profundos de pacote; verificar firmware apropriado, direitos de distribuição e handoff; não ativar por tentativa. ACC-07 já trata DC9.

### ACC-31/32 — qualidade visual e regressões do companion
https://github.com/b00t0x/WhateverXe/issues/245
https://github.com/b00t0x/WhateverXe/issues/290
https://github.com/b00t0x/WhateverXe/issues/310
https://github.com/b00t0x/WhateverXe-Graphics/releases
https://github.com/b00t0x/WhateverXe-Graphics/pull/13
https://github.com/b00t0x/WhateverXe-Graphics/pull/12
https://github.com/b00t0x/WhateverXe-Graphics/pull/10

#245 flicker em fullscreen também em jogos e app Metal, desaparece com overlay, mesma sequência de flips em trace curto; causa não estabelecida. Estudar apresentação/composição genérica sem tratar Netflix como objetivo. #310 painel substituído RPL-HX, VBT 0xFF, power-cycle e PWM; não aplicar fallback genérico sem qualificação; pesquisa de panel timing. #285 luminance band, #256/#111 cursor, #290 vídeo fullscreen: sintomas para triagem, não solução confirmada. Companion 0.4.6 corrige stencil, MPS/compilador, lifetime de counter metadata, conversão fullscreen; 0.4.5 corrige RGB 8/10 bits e scaling; 0.4.4 traz leak fix e recuperação de H264. Verificar versões e dependências no pacote real, preservar ganhos oficiais e não reabrir Metal avançado. WEX PR270 inclui VDEnc nativo TGL (ADL-H ainda falha), no-eDP específico TGL; não portar cegamente. PR231/198/205: depth RGB, wake, VCS físico, CMTG, dependências Safari. Conferir se já herdados da CI486.

## Critérios para superar upstream no alvo (não promessa)

Comparar release oficial 0.8.7 + Graphics 0.4.6 versus candidato Enhanced, no mesmo Acer e condições de energia/resolução/workload. Medidas: p50/p95/p99 de frametime de apresentação quando disponível, frames atrasados, FPS por workload, CPU WindowServer/WebKit, memória ao longo do tempo, GT efetiva/RC6 e consumo, latência de recovery e estabilidade em idle/carga, ciclos wake, qualidade dos gradientes/cores e ausência de artefatos. Separar indicadores subjetivos de medições. Preferir comparação A/B com uma alteração por vez e reaproveitar evidências anteriores. Sem prometer superar upstream antes de dados. Não exigir testes físicos redundantes; quando houver bloqueio por hardware, documentar e prosseguir em outra frente. Não alterar EFI nem publicar sem qualificação. Testes de regressão, donor replay, CI DEBUG/RELEASE, sanitizers, análise estática e auditoria de segurança. Preservar PVS-Studio/OpenSSF como pendências se skipped. Sem Codacy. Sem ampliar escopo Metal/FairPlay/Netflix.

## Fontes e rastreabilidade

- [Inventário integral de metadados upstream](UPSTREAM-INVENTORY-2026-12-08.md)
- [Acervo ACC-01–16](UPSTREAM-ACCELERATION-RESEARCH-2026-12-08.md)
- [Intel/macOS](INTEL-MACOS-DRIVER-REFERENCES.md)
- https://github.com/b00t0x/WhateverXe/pulls
- https://github.com/b00t0x/WhateverXe/commits/main/
- https://github.com/b00t0x/WhateverXe/releases
- https://github.com/b00t0x/WhateverXe-Graphics/pulls
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e6/block1/consolidation
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/lab/telemetry-evidence

Registro de pesquisa/backlog, não alterações de runtime. Prioridades definidas por relevância para o Acer, potencial visual e evidência disponível; não garantem ganho.
