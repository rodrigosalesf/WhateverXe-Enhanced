# Acervo upstream — aceleração estável, recuperação e qualidade Xe-LP

Data: 2026-12-08. Alvo: Acer Aspire A515-57, i5-12450H, ADL-P 8086:46A3, Tahoe 26.7.3 (25G342), painel eDP 1080p60 de 6 bits. Base publicada CI486; candidato de runtime CI727 (7f9059bc2ddcc1e219ac61b01bb9c8892ae5877e), descendente de CI726. Telemetria posterior f3b5d1ee785be1bd74a421f16aea82ff99ae1a64 aprovada em pipeline específico, ainda sem build completa verificada nesse SHA.

## Escopo e evidência

Consolidação das notificações GitHub recebidas em 7–8/12 e discutidas com o proprietário. Links públicos de issues, comentários e código; sem dados pessoais de e-mail, EFI de terceiros ou identificadores de máquinas. Foram lidos os relatos relevantes e inspecionados os commits #309, POSH/domain restore, H.264 e confirmação GUC_STATUS; não houve auditoria integral dos forks nem teste físico nesta revisão. Evidência externa não equivale a validação no Acer. Nenhum patch de runtime é instalado por este documento.

## 1. Matriz de trabalho

| ID | Tema | Prioridade | Estado |
|---|---|---|---|
| ACC-01 | L3CC/LNCFCMOCS e CCS error mask após reset (#309) | P0 | Candidato; revisar e reproduzir |
| ACC-02 | RCS/BCS, PIPE_CONTROL, Quick Look (#234) | P0 | Investigação aberta |
| ACC-03 | POSH/POCS e reparo LRC (#294) | P0 | Candidato opt-in, dependências a verificar |
| ACC-04 | HEAD==TAIL e recuperação não convergente (#294) | P0 | Pesquisa XeGuC isolada; transferir invariantes comprovados |
| ACC-05 | ForceWake, watchdog e GuC RC6 (#294) | P1 | Laboratório de firmware, não ativar por padrão |
| ACC-06 | fastv8h, SLPC, integração XeGuC (#294) | P1 | Laboratório isolado |
| ACC-07 | S0ix/DC9, DBUF e CSB wake (#299/#197/#286) | P0 | Candidato, dependências ACPI/companion |
| ACC-08 | MBUS/HiDPI/scaler/CDCLK/WM (#297) | P1 | Implementado CI723–727; qualificar |
| ACC-09 | H.264 SurfacePitch (#235) | P1 | Implementado CI722; qualificar encoder |
| ACC-10 | Admissão 46A3/4628 (#311/#222) | P1 | Diagnóstico e compatibilidade |
| ACC-11 | HDMI SCDC, dock MST/SST, hotplug | P2 | Pesquisa, sem exigir teste HDMI agora |
| ACC-12 | Menubar Tahoe | P2 | Observação; risco de patch AppKit |
| ACC-13 | FairPlay (#48) | P3 | Observação; não integrar |
| ACC-14 | Metal 2 (#260) | Suspenso | Preservar acervo; não ampliar escopo |
| ACC-15 | Publicação TGL-H (#199) | Acompanhar | Anunciada para 13/12; não presumir disponível |
| ACC-16 | Cintilação fullscreen (#245) | Fora do escopo atual | Registro de sintomas, não objetivo Netflix |

P0 = prioridade técnica alta, não autorização de escrita em MMIO sem prova. P1 = qualificação/pesquisa relevante; P2 = secundário; P3 = observação.

## 2. ACC-01 — recuperação L3CC e CCS error mask

- https://github.com/b00t0x/WhateverXe/issues/309
- https://github.com/b00t0x/WhateverXe/issues/309#issuecomment-7514393275
- https://github.com/jkbuha/WhateverXe-contrib/commit/07cb136986911a78ecf9d6b22c857d2152ee83dd

Relato ADL-P 46A6: após reset render, LNCFCMOCS0..31 (0xB020–0xB09C) e CCS error mask (0x1A0B4) perdem configuração; compute context restore demora 100–600 ms. O commit de 30 linhas registra valores no engine ativo e restaura no reset CSB RCS/CCS. Testes/compilação relatados como aprovados; a forma isolada ainda não foi testada em hardware. A restauração equivalente em outra pilha de recuperação foi relatada como funcional no Dell 9720.

Revisão inicial: candidato não deve ser cherry-picked cegamente. Verificar BAR completo e limites, ForceWake/ACK e domínio correto, captura coerente sem UINT32_MAX ou dados inválidos, proprietário/generation/vida útil, concorrência da publicação do snapshot, ordenação após reset efetivo e antes de replay, posting read, readback, falhas parciais e ausência de acesso em BCS/VCS. Comparar com ACC-03 domain restore para evitar dois escritores do mesmo estado. Testar modelos de troca de owner, reset repetido, mapa inválido, snapshot incompleto, readback divergente. Não restaurar tabelas genéricas de outra plataforma. Medir distribuição de latência de restore antes/depois de um reset observável; não provocar reset destrutivo automaticamente.

## 3. ACC-02 a ACC-06 — scheduler, POSH/POCS e XeGuC

Fontes:
- https://github.com/b00t0x/WhateverXe/issues/234
- https://github.com/b00t0x/WhateverXe/issues/234#issuecomment-7509381083
- https://github.com/b00t0x/WhateverXe/issues/294
- https://github.com/b00t0x/WhateverXe/issues/294#issuecomment-7508935908
- https://github.com/b00t0x/WhateverXe/issues/294#issuecomment-7521877988
- https://github.com/b00t0x/WhateverXe/issues/294#issuecomment-7522119510
- https://github.com/b00t0x/WhateverXe/issues/294#issuecomment-7522899164
- https://github.com/b00t0x/WhateverXe/issues/294#issuecomment-7525474719
- https://github.com/moliyu/WhateverXe/blob/local/0.8.7-xeguc/LOCAL_PATCHES.md
- https://github.com/moliyu/XeGuC/blob/local/0.1.0-sync-a560cc9/LOCAL_PATCHES.md
- https://github.com/b00t0x/WhateverXe/compare/9092eb4...moliyu:WhateverXe:local/0.8.7-xeguc
- https://github.com/rodgod-rr/XeGuC/compare/a560cc9...moliyu:XeGuC:local/0.1.0-sync-a560cc9
- https://github.com/moliyu/WhateverXe/commit/320ae85be8370bc7fc06ca0739189deac83612e8
- https://github.com/moliyu/XeGuC/commit/cf94f61
- https://github.com/moliyu/XeGuC/commit/8874e52
- https://github.com/moliyu/XeGuC/commit/302988b86362e35f19754c646053490b6b43af35
- https://github.com/moliyu/WhateverXe/commit/0c8a626
- https://github.com/rodgod-rr/XeGuC/commit/365bf00

### ACC-02: congelamentos
#234: HEIC/Quick Look/Preview/CoreImage e VisionKit, ADL-P e TGL-H 9A60; RCS PIPE_CONTROL ou BCS, podendo congelar a máquina sem panic/gpuRestart. Não atribuir tudo a POSH, firmware ou encoder. A variante TGL-H relatou -wex-skip-gputicks para um problema distinto de GPU_TICKS no boot; não adicionar ao 46A3 sem evidência. Investigar liveness, locks, waitForStamp, BCS/RCS, propriedade CSB, timeout, traces e limites de replay.

### ACC-03: POSH/POCS
Fork moliyu: -wex-tgl-no-posh desabilita pairing em contextos RCS de runtime, preserva golden/startup e repara campos LRC em init/beginReset. Em ADL-S 4680 + Tahoe 25G342 + Graphics 0.4.6 + XeGuC GuC 70.49.5, autor relata 8h11m55s/7.690.053 submissões, zero CAT_ERROR, CONTEXT_RESET, ENGINE_FAILURE, waitForStamp timeout e gpuRestart antes de um falso panic de watchdog. Não é A/B controlado nem prova de 46A3. RPL-HX reporta primeiro boot e 56 contextos novos sem POSH; teste prolongado pendente.
Verificar compatibilidade de donor/PCI/assinaturas, golden preservado, init/reset, impacto em desempenho, LRC, trampolines Lilu (pool 4 KB), orçamento de stack e dependências gpurec/hangwake do -wex-tgl-domain-restore. Regressões de contexto inválido, reset e coexistência com recuperação L3CC. Separar patch POSH de integração GuC.

### ACC-04: recuperação HEAD==TAIL
Relato CAT_ERROR e 32 recuperações sem convergência; HEAD==TAIL não prova engine ocioso. Fork 8874e52 adiciona atribuição condicionada ao estado de engine/reset, descarte de culpados já banidos e ordenação de rebase/re-registro. Portar invariantes somente após comparar com scheduler nativo existente; não fabricar conclusão de fence, não descartar trabalho válido, não banir processos inocentes, manter limite de recuperação, distinguir contexto culpado e idle saudável.

### ACC-05: ForceWake/watchdog
Relato GUC_STATUS 0xC000 transient non-READY (0x800301ec; outro caso 0x800101ec), seguido de READY 0x8005f0ec. Patch 302988b confirma sob FORCEWAKE_GT dedicado e prazo limitado, preserva fast path de RC6 e opt-out, evita reload em amostra inacessível sem ACK e distingue falha persistente. Não copiar bit/offset sem verificar domínio e proprietário; testar ACK ausente, all-ones/zero, transição, wake real, cancelamento, release em todos os caminhos. Há relato posterior de panic no deep sleep em Tahoe 26.7.1, sem confirmação de mesmo patch. Não declarar resolvido.

### ACC-06: fastv8h/GuC/SLPC
cf94f61 e cooperação 0c8a626: revisar wake IRQ/timer, self-bypass, stamp e concorrência; preservar scheduler nativo como padrão. Comparar SLPC/RPS/RC6 com workload e consumo equivalentes. Pesquisa XeGuC/GuC 70 em branch isolada, condicionada a firmware, licença, ABI e hardware. Não exigir nova kext nem flags de firmware para build principal. Não confundir laboratório de scheduler com retomada do Metal avançado.

## 4. ACC-07 — suspensão e eDP

- https://github.com/b00t0x/WhateverXe/issues/299
- https://github.com/b00t0x/WhateverXe/issues/299#issuecomment-7492156885
- https://github.com/b00t0x/WhateverXe/issues/197
- https://github.com/b00t0x/WhateverXe/issues/197#issuecomment-7492160123
- https://github.com/b00t0x/WhateverXe/issues/286
- https://github.com/ann0see/WhateverXe/tree/test/s0ix-csb-087-clean

RPL-U A7A1: 0.8.7 + 8fa3a7b (sleep wells, DC9, 2-slice planar DBUF) + e94a055 (CSB12 S0ix wake ordering/HWSP reset); b533c4c apenas dock MST/SST, 6370d0d ajuste sintático de cherry-pick. S0ixStandby 0.6.26, SSDTs PE PFWD/DEEPIDLE (SSDT-PEPFWD.aml, SSDT-DEEPIDLE.aml), spoof Ice Lake, flags externas específicas. Relato de 231 testes, 4m20s sleep, wake por botão em 1,291 s, CC7/PC10 99%, S0i2.0 254,187/260s (~97,8%), DC9→DC0. S0i3.0 zero. USB/XDCI wake ainda associado a tela preta/artefatos. Não combinar patch antigo -wex-s0-csb-resync com o novo wake ordering (wakeRefs underflow relatado). Modeset replay foi removido do caminho funcional. Não copiar ACPI/EFI de outro notebook. Avaliar primeiro o contrato do driver e seus recursos, separar suspensão da tela, sistema e fonte de wake. Testes de geração wake, duplicatas, EL-null, HWSP, DBUF, ownership, rollback e ciclos repetidos; sem exigir testes físicos repetitivos sem necessidade.

## 5. ACC-08 e ACC-09 — display e vídeo

- https://github.com/b00t0x/WhateverXe/issues/297
- https://github.com/b00t0x/WhateverXe/issues/297#issuecomment-7493058703
- https://github.com/b00t0x/WhateverXe/issues/235
- https://github.com/b00t0x/WhateverXe/issues/235#issuecomment-7506029912
- https://github.com/moliyu/WhateverXe/commit/a3cd32f5cc8ad35e06fcf50f6e8e3e2e049927ca

#297: MBUS 2x2/1x4, superfícies HiDPI, pipe-scaler, CDCLK 2-PPC, WM_LINETIME, latch. Implementados CI723–727. RPL-U A7A1 confirmou somente MBUS 0f0f0a6 em stack com S0ix/dock; listras de 64 px desapareceram após wake e reconexão. Não atribuir a todos os patches. Integrar testes de wake/power quando ACC-07 amadurecer.

#235: SurfacePitch duplicado MEDIA_SURFACE_STATE, encoder H.264. Port próprio já presente CI722, -wex-h264-pitch-fix, TGLH264SurfacePitchReady, donor Graphics 0.4.6 VA SHA-256 3eb19591d8b00c84771f3055f33c4765c33916bf56ea203283de9e6fe2a1cffd. Fork moliyu usa outra flag (-wex-tglva-pitch-fix); não duplicar hooks. Relato externo em ADL-S 4680: redução drástica do bitrate e flicker de encoder; não comprova decodificação/Netflix. Validar encoder com VideoToolbox, PSNR/bitrate/flicker, decode H.264/HEVC separadamente, preservar composição 4K. Proprietário relatou melhora YouTube 4K, causalidade não isolada.

## 6. ACC-10 a ACC-16 — compatibilidade, pesquisas complementares e limites

- #311 https://github.com/b00t0x/WhateverXe/issues/311 : Lenovo 14IAH8 46A3/i5-12450H em 7 MB, outro Lenovo semelhante com aceleração, display sleep (não system sleep) relatado sem edp-keep. Investigar admissão, donor e compatibilidade; não baixar/instalar EFI de terceiro ou alterar segurança sem necessidade.
- #222 https://github.com/b00t0x/WhateverXe/issues/222 : 4628 load-only, sem solução confirmada nas mensagens lidas.
- HDMI SCDC d6da34b https://github.com/moliyu/WhateverXe/commit/d6da34b : revisar como referência de link/hotplug; nenhuma validação física HDMI exigida agora. Dock MST/SST específico de #299 não é aplicável automaticamente ao Acer.
- Menubar d5dfcf7 https://github.com/moliyu/WhateverXe/commit/d5dfcf7 ; https://github.com/b00t0x/WhateverXe/issues/294#issuecomment-7523176562 : relato de ícones escuros/invisíveis em monitor secundário; patch AppKit em memória via validação de página, dependente de 25G342. Registrar sem integrar; preferir solução upstream ou segura de composição.
- #48 https://github.com/b00t0x/WhateverXe/issues/48 ; https://github.com/iqsanfm/Dell-Latitude-7430-Hackintosh/blob/main/patches/WhateverXe-fairplay.patch : ME não carregado/GuC e DRM; experimento local relatado Apple Music OK, Apple TV+/Netflix Safari não, Chrome cintilação e possível regressão YouTube 4K. Não integrar nem contornar validação de assinatura; observação técnica.
- #260 https://github.com/b00t0x/WhateverXe/issues/260 : relato breve de boot Metal 2 com glitch inicial; não valida execução Metal 2. Laboratório avançado permanece suspenso.
- #199 https://github.com/b00t0x/WhateverXe/issues/199 : build/EFI prometida para 13/12, microfone, gráficos, Music, fingerprint limitado, sensor hub; verificar quando publicada, sem antecipar.
- #245 https://github.com/b00t0x/WhateverXe/issues/245 : referência histórica a cintilação/composição fullscreen; não expandir escopo Netflix.

## 7. Integração e critérios de aceitação

Basear trabalho em descendente verificado do candidato CI727 + telemetria quando qualificada. Não reverter correções CI720–727. Prioridade: ACC-01/03 (comparar propriedade de domínio), ACC-02/04 (recuperação sem corrupção), ACC-07 (wake), ACC-05/06 (pesquisa isolada), qualificação ACC-08/09. Separar commits e testar regressão antes de cada alteração. Avançar somente quando há mecanismo, ABI e evidência compatíveis. Fixar revisões e hashes de donors, preservar licenças/créditos, usar fontes primárias e comparar com Linux Intel Display/i915/PRM, sem portar driver Linux diretamente.

CI DEBUG/RELEASE, CPU, donor replay, Clang, Cppcheck, sanitizers, CodeQL, benchmarks, segurança e ABI. PVS-Studio/OpenSSF Scorecard foram ignorados nos últimos pipelines: verificar disponibilidade, não declarar aprovação. SonarQube/DeepSource/Qodana quando configurados; não reativar Codacy. Medir FPS/frametime, latência, RC6, consumo e memória em condições comparáveis quando houver oportunidade física. Distinguir telemetria de melhoria de runtime e CI host de GPU real. Não alterar EFI, flags de boot ou release publicada sem qualificação. Não retomar Metal avançado, FairPlay ou Netflix como objetivo.

## 8. Índices de pesquisa relacionados

- [Acervo Intel/macOS](INTEL-MACOS-DRIVER-REFERENCES.md)
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/9333694955601a28289cd9b961a9822bbcdb65f0/docs
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e6/block1/consolidation
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e5.1/scheduler-stability
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e5/forcewake-rc6
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v1/scheduler-qualification
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v1/wake-generation-guard
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v1/display-power-ownership
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v1/power-efficient-rps
- https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/lab/telemetry-evidence
- https://docs.kernel.org/gpu/i915.html
- https://github.com/torvalds/linux
- https://www.intel.com/content/www/us/en/docs/graphics-for-linux/developer-reference/1-0/overview.html

Este documento é o registro de pesquisa e backlog, não uma declaração de que os patches foram implementados no runtime. Atualizar o estado de cada ACC com commits e evidências ao longo do desenvolvimento.
