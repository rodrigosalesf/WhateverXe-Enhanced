# Auditoria inicial do XeGfx no Acer 46A3

Esta é a fase anterior às variantes Managed. A primeira comparação usou uma referência pública recompilada e o binário instalado. O A/B da R2 usou o ACI instalado como controle. As medições de vídeo, Vulkan e composição fora da tela abaixo não demonstram o efeito da R2.

[Matriz das 13 referências](MATRIZ.md) · [Cronologia](HISTORICO.md) · [Resultado do A/B](RESULTADOS.md)

## 1. Linha de base e preservação

| Item | Observação desta sessão |
| --- | --- |
| Hardware | i5-12450H, 20 GiB, painel interno 1920×1080 em ARGB8888. O cenário de referência é 60 Hz. |
| GPU | O PCI pai do `NMXAccel` contém `pci8086,46a3`. O relatório gráfico publica `0xffff`. ANV retorna `8086:46a3`, com rótulo “ADL GT2”; o rótulo por si só não distingue SKU ou fuses. |
| Sistema | Tahoe 26.7.3, 25G342, x86_64, alimentação AC. |
| Driver em uso | XeGfx 0.0.48, IntelFB 0.15, Accel 0.9, AGDC 0.1.1, WebKit 1.0.0. A referência da primeira etapa foi compilada a partir da base pública especificada abaixo. |
| Apresentação | `xegfx_stage=7`, `nmxaccel_headless=0`. Em uma amostra posterior, `xe_flip_ok=31389`, `xe_async_ok=31389`, `xe_flip_fallback=0`. Em outra amostra, VBL sync ativado, 30.696 hits, 0 misses e 0 late acumulados. São contadores do driver, sem medição da chegada ao painel. |
| Clock | Uma amostra com SLPC ativo mostrou `act/cur/min/max=1200 MHz` e `boost_now=1200`. O piso e o tempo de retorno ao repouso precisam de série temporal em idle estável. |
| Metal | “Metal 4” é a capacidade publicada pelo sistema. A validação desta rodada cobre os comandos de render, blit e amostragem exercitados, além do caminho de compute Vulkan em teste separado. |

A base de código pública examinada foi `2adf648579efb06c8811afbbd92fc505f92bc977`, posterior à tag 0.3.1. O comparativo usa dois controles distintos, o binário instalado e o plugin recompilado dessa revisão. Os testes comparam o candidato ao segundo controle com o mesmo tradutor, Mesa, libdrm e kexts instalados. A identificação do arquivo em disco, por si só, não determina qual imagem o WindowServer carregou. [XeGfx na revisão examinada](https://github.com/rodgod-rr/XeGfx-intel-drivers/tree/2adf648579efb06c8811afbbd92fc505f92bc977).

| Parâmetro | Perfil de referência | Valor lido |
| --- | ---: | ---: |
| `debug.xegfx_vm_pool` | 128 | 256 MB |
| `debug.xeaccel_boost` | 1 | 1 |
| `debug.xeaccel_boost_us` | 3000 | 2000 µs |
| `debug.xeaccel_boost_hold_ms` | 300 | 500 ms |
| `debug.xeaccel_boost_mhz` | 1000 | 0, que solicita o teto da GPU no código |
| `debug.xeaccel_boost_max_ms` | — | 10000 ms |

O código usa o limiar de atraso para boost, mantém o piso durante a janela de hold e limita a duração da carga sustentada. O pool de páginas limpas reduz o custo de alocações novas. O fork oferece dimensionamento pelo desktop e contadores de pressão. A configuração local de 256 MB deve ser comparada em ensaios pareados antes de qualquer ajuste. A captura do contador registrou cerca de 2,4 GB no campo `mem` do driver naquele instante. Esse campo, o pool e os 15.360 MB dinâmicos publicados têm escopos diferentes. [Sysctls do acelerador](https://github.com/rodgod-rr/XeGfx-intel-drivers/blob/2adf648579efb06c8811afbbd92fc505f92bc977/kexts/XeGfxAccel/accel/nvrm-accel.cpp) · [Alocação e boost no changelog](https://github.com/rodgod-rr/XeGfx-intel-drivers/blob/2adf648579efb06c8811afbbd92fc505f92bc977/CHANGELOG.md).

### Frentes anteriores examinadas

- **Visual Fidelity R1.** A auditoria localizou o snapshot com base `b95786f` e série até `5e5e1db`, a validação histórica e a integração posterior VFE. O ramo público tem caminho de CSC/LUT, RGB10 condicional e recuperação de display. Os testes de coeficientes, planejamento RGB10 e modelo de sleep passaram. Dithering, banding, profundidade e cor do painel instalado ainda exigem avaliação óptica com a mesma EDID, perfil e brilho.
- **Velocity R4.1.** A auditoria localizou a configuração e o patch histórico sob Fluidity, além de `fluid_velocity.h` e testes nos builds UGE. O mecanismo de boost estava ativo na captura. O perfil de referência diverge do observado, portanto a atribuição de efeito ao R4.1 exigiria restabelecer uma linha de base daquela versão em ambiente de ensaio.
- **Performance Ascension R1/R1.1.** A auditoria localizou o código e o pacote Q1. O upstream já contém famílias de otimização semelhantes em cache de lowering, shader/pipeline, BLORP, descritores e alocação. A sobreposição deve ser julgada por chave de cache, formato do pipeline e vida útil. A presença dos patches privados no Mach-O instalado não ficou demonstrada.
- **MPEH-R1 e evolução UGE.** O material local UGE R2 registra compute e render offscreen com display apagado em 26/12, com a iGPU ainda ligada ao painel no modelo lógico, e concorrência de produtores em software. A auditoria não identificou um artefato independente inequivocamente identificado como MPEH-R1 nesta sessão. A prova anterior de display-off pertence ao build anterior. O Acer de hoje enumerou um acelerador. Compute e apresentação usam a mesma iGPU.
- **UI, cache e estabilidade da base pública.** O fork já contém `nvmtlBarrierRefreshSnap`, correção de mipmaps half-float/10-bit, cache de lowering por conteúdo, espera do leitor em `xg_readerwait.h`, envio segmentado e prioridade, VBL pelo kext, preparação de páginas, SLPC e retomada de DC9/S3. O patch desta rodada altera dois arquivos do plugin em uma árvore isolada. O sistema e os pacotes anteriores seguiram como estavam durante os ensaios. [Plugin](https://github.com/rodgod-rr/XeGfx-intel-drivers/tree/2adf648579efb06c8811afbbd92fc505f92bc977/plugin) · [Correções conhecidas](https://github.com/rodgod-rr/XeGfx-intel-drivers/blob/2adf648579efb06c8811afbbd92fc505f92bc977/KNOWN-ISSUES.md).

## 2. Arquitetura e comparação de código

1. **Metal → AIR → SPIR-V.** `NVMTLDevice.m` cria o dispositivo e associa o provedor. `NVMTLLibraryLoad.m` carrega AIR/MetalLib. A tradução constrói SPIR-V e layouts; `NVMTLObjects.m` monta pipelines, views, encoders e barreiras; `NVMTLEventSync.m` recolhe recursos e resolve submits e completions. WTLIntelGfx confirma a linhagem e o papel de cada camada. [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx/tree/ae3cc3e12f421e47b1c6edc77875bbd8aadf2b0f) · [XeGfx tradutor](https://github.com/rodgod-rr/XeGfx-intel-drivers/tree/2adf648579efb06c8811afbbd92fc505f92bc977/translator).
2. **Vulkan, ANV, libdrm e i915.** O plugin emite comandos Vulkan. ANV implementa Vulkan e programa pipelines e lotes Intel. O libdrm adaptado transporta operações DRM para o kernel XeGfx. A análise cobriu alocação em `anv_allocator.c`, escolha de layouts e auxiliares em `anv_image.c`, queue em `anv_queue.c`, cache e BLORP. Antes de trocar uma barreira de domínio, é necessário comparar render writes, caches de dados e render target, compressão e layout final. A seleção Tile4/Flat CCS só faz sentido quando render engine, memória importada e display engine aceitam o mesmo modifier físico. [ANV na revisão examinada](https://gitlab.freedesktop.org/mesa/mesa/-/tree/44a9ebbe9aaeace0453740a28a2db275d8d0604d/src/intel/vulkan).
3. **Linux i915 e Xe.** `INTEL_ADLP_IDS` inclui 46A3 e 46A8 e o i915 escolhe a mesma família `adl_p_info`. O SKU, os motores disponíveis, os limites de clock e o painel continuam individuais. `intel_ggtt.c` limita mapeamentos conforme o hardware, `intel_vblank.c` associa contador e scanline ao timing e `intel_guc_slpc.c` controla frequência por política GuC. `intel_guc_submission.c` fornece o paralelo arquitetural para fila, prioridades e conclusão. No Xe, `xe_guc_submit.c` fornece outra implementação de submit e reset, com protocolo e ownership próprios. O port no XNU mantém suas interfaces de mapping, wiring, retenção e chamada assíncrona. [IDs do Linux](https://github.com/torvalds/linux/blob/ec4bfec84a86f7dc056c3d44d7bf27e394e2c2d7/include/drm/intel/pciids.h) · [i915](https://github.com/torvalds/linux/tree/ec4bfec84a86f7dc056c3d44d7bf27e394e2c2d7/drivers/gpu/drm/i915) · [Xe GuC submit](https://github.com/torvalds/linux/blob/ec4bfec84a86f7dc056c3d44d7bf27e394e2c2d7/drivers/gpu/drm/xe/xe_guc_submit.c).
4. **Apresentação.** A ordem a preservar é render completo → publicação/mark da superfície → validação, pin e GGTT → escrita em PLANE_SURF → latch observado → retirada do mapeamento antigo. A latência do semáforo do produtor, do submit, do latch e o intervalo real de scanout são observações distintas. O caminho atual já contabiliza flips rápidos. Um port pode acrescentar atraso ou reutilizar uma página cedo, mesmo quando o número de cópias parece diminuir. [VBL no port](https://github.com/rodgod-rr/XeGfx-intel-drivers/blob/2adf648579efb06c8811afbbd92fc505f92bc977/xkpi/src/i915/xg_vblank.c).
5. **WhateverXe Enhanced.** O código usa o framebuffer Intel doador e integração via Lilu, com módulos de cor, transcoder, clock, cursor e retirada para display 13. Serve como referência para uma comparação de cores, animações e comportamento do painel no mesmo notebook. Nesta sessão, não houve troca de driver para um A/B visual com WhateverXe. [Módulos de display do WhateverXe Enhanced](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/d0065a4eeb30aa97c4c4746b271c9255458bb317/WhateverXe).

## 3. Primeiro patch de bancada

[Diferenças sobre a revisão pública](codigo/preliminar.diff) · [Evolução até a Managed R2](codigo/README.md)

**C — Compatibilidade experimental de stride BGRA8.** A origem é o `renderfix-plugin.patch` do ThinkBook 14+ MTL, introduzido no commit `21b7564e79fdcb6720118404a536e6fab7c6f736`. O patch de origem abriga duas correções distintas. A primeira, cortar o render pass para atualizar o snapshot, foi dispensada porque o fork atual já resolve a visibilidade por leitura do alvo vivo após a barreira. O caminho de laboratório reproduziu a falha da segunda. XeGfx aceita os caminhos em que o backend consegue construir a alias linear e, no caso de 144/148 bytes por linha, o backend Intel rejeitou o pitch incompatível. A API pública exige alinhamento conforme o dispositivo, e a base anuncia pelo menos 256 B. Assim, a extensão para esses clientes é um modo de compatibilidade de escopo explícito. [Patch do ThinkBook](https://github.com/samwu07/xegfx-thinkbook14plus-mtl/blob/21b7564e79fdcb6720118404a536e6fab7c6f736/metal-stack/xeflip/renderfix-plugin.patch) · [Contrato Metal para texturas lineares](https://developer.apple.com/documentation/metal/mtlbuffer/maketexture%28descriptor%3Aoffset%3Abytesperrow%3A%29?language=objc).

| Arquivo alterado | Mudança |
| --- | --- |
| `plugin/NVMTLObjects.h` | O buffer de staging retém a origem e sua geometria de linhas. |
| `plugin/NVMTLObjects.m` | Seleciona o fallback Intel depois da recusa do alias, sob `NVMTL_XE_READONLY_ROW_PITCH=1`. Valida intervalo lógico da origem, quatro bytes por pixel e limite de 4 MiB. Realinha as linhas, registra a cópia no fluxo de sync-in existente e restitui origem, offset e stride pelos getters Metal. |

O staging custa CPU e memória por textura. A GPU executa a amostragem e os draws, e o staging reenfileira dados da CPU quando o comando é submetido. A via serve para origem CPU-visível e textura somente de leitura. O patch não tenta implementar semântica geral de alias para produtor GPU, render target, múltiplas filas com atualizações concorrentes ou escrita reversa. Esses casos e a latência sob pressão permanecem sem qualificação. O gate é por processo e vem desligado, inclusive no binário compilado. O commit local é `0295a74`, com patch reaplicável à revisão pública.

## 4. Compilação e testes

O plugin de referência e o candidato foram compilados para x86_64 com Apple Clang 21, SDK 26.5 e Vulkan-Headers 1.4.328. O XeGfxIntelFB da mesma revisão compilou com SDK 15.4, para verificar o componente adjacente. O log das duas compilações do plugin tem o mesmo aviso de tipo de ponteiro em `AllocateCommandBuffers`. O script original tenta imprimir a revisão com `git rev-parse`; a árvore de build veio de um tarball fixado, daí a mensagem de metadados Git ausentes após a linkedição. O binário x86_64 do candidato, passou em `codesign --verify --strict`. O teste derivado do ThinkBook valida com `dladdr` a imagem que definiu o método e casa o ID de registro Metal com o acelerador cujo pai PCI contém 46A3.

| Ensaio | Instalado ou referência | Candidato ativado |
| --- | --- | --- |
| 4 variantes de barreira ThinkBook | 0/1.024 pixels errados por variante, ambas as imagens | Idêntico |
| 7 cenas de render, clipping, alpha simples/pré-multiplicado, sRGB, máscara | 0/7.168 divergências, ambas as imagens | Idêntico |
| `icones.m` do XeGfx | Instalado: 0/35 erros de mips e 0/144 de barreira | Ensaio desta matriz realizado na linha instalada |
| BGRA8 36×21, stride 144 B, blit, três atualizações | Criação recusada, inclusive no candidato desligado | 0/2.268 pixels errados, metadados corretos |
| BGRA8 36×21, stride 148 B, offset 16 B, leitura em fragment shader | Criação recusada, inclusive no candidato desligado | 0/13.440 pixels errados em 32 submits. O plugin reportou 32 tempos GPU, somando 0,570 ms nessa execução |
| Limites e vida útil | Sem textura experimental | 50 pares buffer/view liberados. Buffer curto, offset fora do buffer e pedido ShaderWrite recusados no cenário exercitado |
| Cor, VBL e memória no host | Coeficientes CSC/LUT, RGB10, modelo de perda de registradores, política de atraso do leitor e pool de páginas | Exercitam código de base em testes unitários/simulação. Sem instalação da kext recompilada |
| Vulkan ANV no Acer | Compute pipeline, desenho offscreen com pixels esperados, coerência e importação IOSurface com 1.048.576 valores corretos | Biblioteca ANV instalada, testada independentemente do patch Metal |

O contador global de render avançou entre as amostras da suíte de fragment shader. A associação ao dispositivo veio da checagem do PCI e do provedor no processo. Contadores globais incluem a atividade do desktop; o tempo por comando é a medida do plugin. Os pixels esperados foram comparados em CPU após a leitura do resultado produzido pela GPU.

**Composição e fluidez.** O teste de `CARenderer` renderizou em 1920×1080 para texturas privadas, com janelas sintéticas, sombras, gradiente e grupos translúcidos. Rodada quente, quatro processos B–C–C–B, 200 quadros de aquecimento por processo e 2 s de medição por bloco. B = referência e C = candidato ativo. A referência obteve 111,0 e 112,4 quadros offscreen/s, p95 de 9,93 e 9,84 ms. O candidato obteve 113,7 e 116,1 quadros offscreen/s, p95 de 9,77 e 9,76 ms. Tempo GPU por quadro de 5,84–5,86 ms na referência e 5,83–5,84 ms no candidato. A primeira execução fria apresentou p95 de 35,06 ms na referência e motivou a repetição aquecida. A cena não verificou se acionou o repacking. O ensaio curto não sustenta atribuição de ganho ao patch nem inferência sobre o pacing do painel.

**Vídeo.** Com o XeGfx instalado, 12 entradas e 12 saídas por codec em H.264 e HEVC, 1080p 8-bit. O VideoToolbox usou `org.xegfx.videoencoder.avc` e `org.xegfx.videoencoder.hevc`; o decoder registrou hardware ativo e 12/12 quadros bit-exact por codec contra o decoder de referência. Os logs do backend registram tempos de engine por quadro e o contador global de vídeo avançou durante encode AVC e decode dos dois codecs. A amostra global do encode HEVC ficou em 0%, apesar do provedor, do tempo interno e do bitstream válido. Portanto, a evidência de encoder HEVC é a execução pelo provedor e seus logs, sem confirmação independente pelo contador naquele intervalo. Para VP9 e AV1, 12 quadros sintéticos 640×360, 8-bit por codec, decodificados pelo provedor XeGfx em hardware. Os 12 hashes NV12 de cada codec coincidiram com FFmpeg em CPU e o contador de engine de vídeo avançou em ambos os ensaios. O modo de referência do VideoToolbox não criou sessão para os dois clipes, então a referência foi feita com FFmpeg. A invocação exploratória omitiu o caminho de saída exigido por `xevtmovtest … ours` e abortou na gravação, depois do decode. Os resultados finais vieram da invocação completa. HDR, low-copy e sustentação com composição concorrente seguem pendentes.

**Regressões e lacunas.** Nenhuma divergência nova nas cenas offscreen aferidas. O ensaio preliminar com um shader de teste recém-escrito falhou na tradução AIR. A versão final usou o shader já exercitado pelo teste do ThinkBook, com entradas novas e verificação pixel a pixel. Transferência de política do desktop, reboot, recuperação de contexto, repouso do sistema, display-off, Safari, Chromium e Electron não foram ensaiados com o candidato. Metal completo, uso simultâneo de engines, dual GPU lógico, HDR, estabilidade na bateria e melhora visual frente ao WhateverXe continuam sem evidência para esta versão.

## 5. O que a auditoria permitiu aproveitar

- **Reutilizável** — cenas sintéticas, comparação de pixels, verificações de limites, identidade da origem, concorrência e confirmação do arquivo mapeado.
- **Dependente de adaptação** — cache de descritores, vida útil dos buffers, barreiras, sincronização do produtor com a apresentação, BLORP e memória. A transferência entre GPUs depende da arquitetura e do formato.
- **Experimental** — cópia auxiliar de linhas BGRA8. A evolução Managed e o tratamento de blit ficaram arquivados para estudo.
- **Fora da evidência** — equivalência visual com WhateverXe, HDR, execução sem painel e suspensão completa. Não houve troca para o driver WhateverXe durante esta comparação.

[Resultado da investigação](README.md)
