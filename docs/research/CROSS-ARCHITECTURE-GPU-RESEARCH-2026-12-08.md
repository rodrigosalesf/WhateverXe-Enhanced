# Pesquisa multiarquitetura de aceleração gráfica — 2026-12-08

## Escopo
Acervo de triagem para WhateverXe-Enhanced, alvo físico Acer Aspire A515-57, Alder Lake-P Xe-LP 8086:46A3, eDP 1920x1080 6 bits, Tahoe. Base integrada CI739 (8f19810e8137f101ca24c17134bc2acc2b1bd74d); CI741 (605bd44fe8ff0ec36f725b8a3a33fd4066899faf) é candidata experimental ACC-19. Não reabrir Metal avançado, portar integralmente driver Linux, alterar EFI ou integrar firmware de outra geração. Não instalar kexts de outras arquiteturas. Pesquisa documental inicial, não auditoria integral nem prova física. Links consultados em 2026-12-08; fixar revisões e verificar licenças antes de extrair código.

## Referências e evidências
- [NootedRed, documentação oficial](https://chefkiss.dev/applehax/nootedred/) e [changelog histórico](https://github.com/ChefKissInc/NootedRed/blob/master/CHANGELOG.md); [novo repositório](https://git.chefkiss.dev/AppleHax/NootedRed). Compatibilidade AMD Vega Raven/Renoir, limitações de artefatos e aceleração. Changelog v0.8.4–0.8.10 menciona temporização do display, watermarks específicos de geração, timeout e tamanho de framebuffer truncados, diagnóstico específico de ASIC, formatos de superfície. Novo repositório não foi integralmente inspecionado.
- [NootRX](https://chefkiss.dev/applehax/nootrx/) e [código](https://git.chefkiss.dev/AppleHax/NootRX): compatibilidade Navi 21/22/23 e limitações documentadas; não presumir suporte Navi 24.
- [WhateverGreen](https://github.com/acidanthera/WhateverGreen): referência de patches, não instalar em paralelo com WEX.
- [AMDGPU](https://docs.kernel.org/gpu/amdgpu/index.html), [Display Manager](https://www.kernel.org/doc/html/latest/gpu/amdgpu/display/display-manager.html): referências de display, memória e sincronização, não equivalência de registradores DCN/Intel.
- [NullMoth](https://github.com/nullmoth/nvidia-macos-driver), [arquitetura](https://github.com/nullmoth/nvidia-macos-driver/blob/main/docs/HOW-IT-WORKS.md), [telemetria](https://github.com/nullmoth/nvidia-macos-driver/blob/main/docs/GPU-UTILIZATION.md), [auditoria de paridade](https://github.com/nullmoth/nvidia-macos-driver/blob/main/docs/MAC-PARITY.md), [changelog](https://github.com/nullmoth/nvidia-macos-driver/blob/main/CHANGELOG.md). Documenta amostragem de utilização em workloop independente, proteção por power gate e drenagem na desmontagem; firmware pode retornar contadores inconsistentes. Changelog relata correções de concorrência bind/map/close. Evidência de projeto, não validação independente. NVIDIA GSP não é GuC.
- [NVIDIA Open GPU Kernel Modules](https://github.com/NVIDIA/open-gpu-kernel-modules), [Nouveau](https://nouveau.freedesktop.org/), [NVK](https://docs.mesa3d.org/drivers/nvk.html), [OCLP](https://github.com/dortania/OpenCore-Legacy-Patcher): referências de memória, filas, compatibilidade e empacotamento, sem portar binários proprietários.
- [Intel GPU macOS Driver](https://github.com/yusufklncc/intel-gpu-macos-driver), [kernel](https://github.com/yusufklncc/intel-gpu-macos-driver/blob/main/kernel/README.md), [probe mode](https://github.com/yusufklncc/intel-gpu-macos-driver/blob/main/docs/PROBE-MODE.md): IOKit independente, Arc B580, Mesa ANV e integração Metal/Vulkan; separar cobertura reportada de caminhos não testados. Não inferir suporte 46A3.
- [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx), [WTLNvidiaGfx](https://github.com/watchthelight-labs/WTLNvidiaGfx): projetos experimentais de aceleração. WTLIntelGfx utiliza i915/DRM via FreeBSD e Mesa ANV; relato de Arrow Lake/Tahoe e Meteor Lake/Sequoia. Não equivale à pilha Apple Graphics 0.4.6.
- [Intel i915](https://docs.kernel.org/6.13/gpu/i915.html), [FBC](https://docs.kernel.org/gpu/intel-display/fbc.html), [Xe execution queues](https://docs.kernel.org/7.1/gpu/xe/xe_exec_queue.html), [Xe migration](https://docs.kernel.org/gpu/xe/xe_migrate.html): fontes de invariantes, ownership, fences, memória, frontbuffer e invalidation. Priorizar PRM e i915 da geração física correta.
- [Intel Media Driver](https://github.com/intel/media-driver), [media features](https://github.com/intel/media-driver/blob/master/docs/media_features.md), [Intel Graphics Compiler](https://github.com/intel/intel-graphics-compiler), [Mesa](https://docs.mesa3d.org/), [DRM](https://docs.kernel.org/gpu/): referência para codec, compilação, layouts e contratos; não prova exposição no VideoToolbox.
- [Asahi Linux GPU](https://asahilinux.org/): referência adicional a investigar, não revisada em detalhe nesta rodada.

## Matriz de hipóteses XGPU (não novos compromissos de implementação)
| ID | Hipótese | Vincular ACC | Critério de investigação |
|---|---|---|---|
| XGPU-01 | Propriedade e vida útil de buffers, redução de cópias | 26/24 | Contagem de cópias e bytes; nunca free antes da última fence |
| XGPU-02 | Fences e dependências de filas | 17/02/04 | p95/p99, progresso real, sem simular conclusão |
| XGPU-03 | Recuperação seletiva de engines e contextos | 01/03/19/28 | replay exato, estado coerente, fallback e rollback |
| XGPU-04 | Telemetria com workloop separado e power gate | 22/27/17 | amostragem limitada, drenagem no teardown, custo CPU e RC6 |
| XGPU-05 | FBC e frontbuffer invalidation | 08/24/31 | confirmar formato/layout/alinhamento, ownership, suporte físico, sem corrupção |
| XGPU-06 | Precisão temporal, timeout e largura de tipos | 08/17/23 | overflow, timestamps inválidos, refrescamento fracionário, testes negativos |
| XGPU-07 | Cache e reutilização de superfícies | 18/26 | hit rate, latência, pressão e invalidação por geração |
| XGPU-08 | Formatos, dithering, scanout e coerência de cores | 25/31/E6 | padrões controlados e captura óptica, painel 6 bits, sem alegar HDR/FRC |
| XGPU-09 | Qualificação de codecs VP9/AV1 | 09/29/32 | bitstreams locais, saída correta, execução física, compatibilidade VT; laboratório isolado |
| XGPU-10 | Inventário de capacidade e admissão por estágio | 10/32 | PCI/revisão, ABI, hash, leitura segura, falha fechada |
| XGPU-11 | Concorrência de bind/map/close e troca de owner | 26/27/04 | testes concorrentes e sanitizers, generation e refcount |
| XGPU-12 | Separação entre kernel/companion/API | 18/32 | pesquisa arquitetural; Metal avançado permanece suspenso |

## Ordem e regras de aceitação
Prioridade imediata: concluir ACC-19 e estabilidade ACC-01/02/03/04/28. XGPU-04, 06 e 11 são referências de baixo escopo para auditoria; XGPU-02 e 03 apoiam as frentes existentes. Depois medir XGPU-01/07 e investigar XGPU-05/08 somente se a geração física e o dono do estado forem comprovados. Não duplicar ACC ou criar doze patches automaticamente.

Reproduzir antes de modificar; guardas PCI/OS/ABI/donor; limites de MMIO, ForceWake balanceado, lock ordering, ownership/generation, timeouts e rollback. Sem spoof de capacidades, sem bypass de assinatura ou DRM, sem firmware estrangeiro, sem forçar frequências, sem copiar código de licença incompatível. Separar referência conceitual de código licenciado; manter atribuição e não publicar donors Apple.

Medir no mesmo Acer e condições equivalentes: CI739 versus candidata e upstream, p50/p95/p99 de apresentação real, latência de callback, CPU do compositor, memória, RC6, consumo, gradientes e falhas. Capturas incompletas (como apresentações sem timestamp confirmado) não contam como sucesso integral nem automaticamente como frames perdidos. CI e replay não provam desempenho físico. PVS-Studio e OpenSSF Scorecard ainda necessitam execução efetiva conforme configuração e licenças.

## Limitações
Pesquisa inicial de documentação, README, changelog e resultados de busca; não revisão de todos os commits, issues ou código dos projetos. Nenhuma alteração de runtime realizada. Os mecanismos sugeridos são hipóteses para verificar na Xe-LP e na pilha atual. Não inferir ganho de FPS, autonomia, suporte AV1/VP9 em macOS, HDR, VRR ou Metal avançado.
