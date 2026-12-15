# Roadmap complementar — WhateverXe-Enhanced 0.9.0 → 1.0.0

**Proposta para revisão — 15/12/2026.** Nenhum item novo é declarado implementado. Este documento complementa o [roadmap original](TECHNICAL-GUIDE.md#roadmap-to-v100), não substitui suas metas de qualificação.

## Base e política
- Integrar o upstream 0.9.0 a partir da CI829 (commit `964ef8aa7017d3be99557d0f02ef5356c80413d6`), preservando a correção de gradientes, E6 e a configuração do painel.
- O alvo prioritário de validação é Acer Aspire A515-57 / Alder Lake-P / 8086:46A3 / macOS Tahoe 26.7.3. Outros dispositivos exigem evidência própria.
- Pesquisa avançada de Metal reaberta: Metal 2/3/4, MSL/AIR, ICB, Binary Archives, MPS e Vulkan/MoltenVK podem ser investigados. Não presumir suporte físico nem anunciar capacidades sem execução real.
- Antes de portar, inventariar o diff da candidata 0.9.0 e identificar equivalentes existentes, dependências, licenças e riscos. Não duplicar patches. Isolar experimentos por branch e, quando necessário, por configuração opt-in.
- Não interromper a compilação atual. Não alterar EFI, segurança do sistema ou componentes externos nesta atualização documental.
- O módulo 1.0.12 (qualificação final) será executado após os módulos aplicáveis, sem bloquear a estabilidade por recursos avançados não essenciais.

## Novos módulos

| ID | Prioridade | Escopo e fonte | Evidência atual | Critério de avanço |
| --- | --- | --- | --- | --- |
| 1.0.13 — Advanced Memory Coherency | Muito alta | PAT/MOCS, coerência LLC/scanout, superfícies; [#321](https://github.com/b00t0x/WhateverXe/issues/321) | Autor reporta teste físico ADL-U 46AA, painel MIPI DSI; não equivale a ADL-P/eDP | Verificar políticas por plataforma, comparar captura e fotos de painel, preservar cores/gradientes e medir corrupção sob carga |
| 1.0.14 — Advanced GPU Scheduler | Muito alta | RCS Host Scheduler 5, migração de prioridade, contabilidade de stamps, recuperação; [#319](https://github.com/b00t0x/WhateverXe/issues/319), [#335](https://github.com/b00t0x/WhateverXe/issues/335), [#337](https://github.com/b00t0x/WhateverXe/issues/337) | #319 é análise offline; #335/#337 são relatos de travamento, não correções validadas | Validar ABI e scheduler ativo, testes de ciclo de vida e falhas, workloads gráficos reais com recuperação e sem regressão |
| 1.0.15 — Metal Compute & MPS | Muito alta | Binding-table prefetch, integridade de resultados FP16/Winograd, buffers de display e compatibilidade compute; [#331](https://github.com/b00t0x/WhateverXe/issues/331) | Autor reporta resultados em configuração Raptor Lake com GuC e Graphics localmente modificado | Verificar dependências, comparar CPU/GPU com tolerâncias e saídas reais; testar Host Scheduler separadamente; separar kext e Graphics |
| 1.0.16 — Advanced Metal Compatibility | Muito alta (pesquisa) | Dynamic vertex stride, pipelines, texturas, heaps, Metal 2/3/4, MSL/AIR, ICB, Binary Archives; [#318](https://github.com/b00t0x/WhateverXe/issues/318) | #318 apresenta workaround em aplicação com resultados físicos; não prova implementação no driver; Metal 3/4 permanecem hipóteses de viabilidade | Matriz API/feature por hardware e OS; reproduzir falhas, executar render/compute real, validar pixels/resultados e registrar capacidades ausentes |
| 1.0.17 — GPU Recovery & Sleep | Muito alta | ForceWake/CSB, contadores, ownership, sleep/wake, reset e restauração de display; [#329](https://github.com/b00t0x/WhateverXe/issues/329), [#335](https://github.com/b00t0x/WhateverXe/issues/335), [#337](https://github.com/b00t0x/WhateverXe/issues/337) | Relatos e hipóteses, sem causa comum estabelecida | Reproduzir, validar invariantes, testar sleep curto/prolongado com bateria/AC, tampa, recuperação de display e ausência de novos panics |
| 1.0.18 — Kernel Stack Optimization | Alta | Armazenamento estático de tabelas imutáveis, concorrência, lifetimes; [#334](https://github.com/b00t0x/WhateverXe/issues/334) | Build e redução de frames reportadas; não mede pico total em execução | Auditar equivalência semântica, compilar DEBUG/RELEASE, medir frames e preservar reentrância |
| 1.0.19 — Display & Backlight Intelligence | Alta | VBT/EDID, PWM, AUX, backlight, eDP e conectores; [#325](https://github.com/b00t0x/WhateverXe/issues/325), [#326](https://github.com/b00t0x/WhateverXe/issues/326), [#339](https://github.com/b00t0x/WhateverXe/issues/339) | Relatos específicos por plataforma; #325/#326 Tiger Lake, #339 gráficos híbridos | Verificar se upstream já inclui correções; validar brilho físico, painel interno, hotplug, HiDPI e gradientes; não aplicar valores de outro painel |
| 1.0.20 — Advanced Media Acceleration | Muito alta | SurfacePitch, H.264/HEVC, VP8/VP9/AV1, 4K30/60, VCS/VECS e zero-copy; [#331](https://github.com/b00t0x/WhateverXe/issues/331) (menciona variantes locais do Graphics) | Não há comprovação nesta issue de novos codecs funcionais no Acer; aproveitar testes do lote 6 e CI813 | Decodificar/codificar amostras reais conforme capacidade, verificar frames, dropped frames, CPU/GPU e motores de mídia; excluir fallback software das alegações de HW |
| 1.0.21 — Vulkan & MoltenVK | Alta (pesquisa) | Compatibilidade do backend Metal, vertex stride, renderização e compute; [#318](https://github.com/b00t0x/WhateverXe/issues/318) | Workaround em aplicação, sem suporte universal demonstrado | Testes de conformidade aplicáveis e workloads reais, comparar resultados gráficos, documentar extensões indisponíveis; coordenação com Graphics |
| 1.0.22 — FairPlay & AppleGVA Research | Estudo | Diagnóstico de reprodução legítima, Apple Music, AppleGVA/VideoToolbox e falhas de inicialização; [#338](https://github.com/b00t0x/WhateverXe/issues/338) | Relato de falha, sem correção comprovada | Documentar dependências, logs e compatibilidade de reprodução autorizada; não contornar DRM nem desabilitar proteções |

## Sequência de execução
1. Finalizar candidata 0.9.0 e testar fisicamente contra CI829.
2. Auditar 1.0.13/14/18 para identificar correções mínimas e comprováveis; tratar regressões de estabilidade como bloqueantes.
3. Investigar 1.0.15/16 em laboratório Metal reaberto e 1.0.21 em paralelo, em branches separadas.
4. Desenvolver 1.0.17/19 com evidência física e manter HDMI áudio (1.0.06), energia (1.0.08) e qualidade visual (1.0.04).
5. Avançar 1.0.20 com validação real dos codecs. Manter 1.0.22 como pesquisa, sem alteração automática.
6. Executar 1.0.10/11/12 (segurança, integridade e qualificação) sobre a candidata escolhida. Recursos experimentais que não passam os critérios não entram no pacote estável.

## Evidência exigida por módulo
- Commit e versão exatos, correspondência com upstream, inventário de mudanças e testes que falham antes da correção e passam depois.
- Builds DEBUG/RELEASE, testes existentes e novos, revisão independente, identificação de checks não executados.
- Separar teste host/offline, replay, execução macOS e teste físico; registrar dispositivo, dependências, scheduler e condições de ensaio.
- Medir integridade de renderização e compute, estabilidade, consumo e qualidade visual em comparação com CI829/candidata aceita. Não confundir CI verde, flags, mocks ou propriedades IORegistry com funcionamento real.
- Manter rollback para a CI829. Não promover release estável sem qualificação aplicável. Metal 3/4, novos codecs e Vulkan não são promessa de suporte nem condição obrigatória para a primeira versão estável.

**Status:** proposta documental para avaliação. Fontes: issues upstream consultadas em 15/12/2026. Compatibilidade e presença dos patches na candidata ainda precisam ser auditadas.
