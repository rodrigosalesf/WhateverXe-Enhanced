# Catálogo de fontes • GPUs Intel, Metal e vídeo no macOS

[Acervo Tahoe Intel](README.md) · [Estudo das famílias](INTEL-GPUS-METAL.md) · [Protocolo para a 46A3](INTEL-METAL-VALIDACAO.md)

**16/12/2026 · WhateverXe-Enhanced · Acer A515-57.** As 67 citações dos dois documentos correspondem a 66 destinos distintos. A ficha do i5-12450H aparecia duas vezes. Os links para linhas diferentes de um mesmo arquivo foram mantidos para localizar cada verificação.

Para investigar a aceleração no Acer, comece pela seção 1, identifique a GPU na seção 2 e confirme o decoder na seção 3. As seções 4 e 5 ajudam a localizar o código responsável. Reserve os relatos da seção 6 para formular hipóteses.

## 1. Identificação e referências de fábrica

| Pergunta de engenharia | Fontes e trechos | Como usar |
|---|---|---|
| Qual é a arquitetura do Acer? | [Intel identifica 0x46A3 no i5-12450H](https://www.intel.com/content/www/us/en/products/sku/132222/intel-core-i512450h-processor-12m-cache-up-to-4-40-ghz/specifications.html) · [guia Xe-LP](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html) | Cruzar o ID PCI com a geração. Não escolher um driver pela marca UHD. |
| Onde começa o suporte oficial? | [lista oficial da Apple](https://support.apple.com/pt-br/102894) · [GMA 950 e X3100](https://support.apple.com/fr-afri/112595) · [HD 3000, MBP 13″ início de 2011](https://support.apple.com/pt-br/112600) · [HD 4000, Retina 13″ fim de 2012](https://support.apple.com/pt-br/118463) | Comparar Macs anteriores ao Metal com Ivy Bridge. A ficha do Aperture é apenas histórica. |
| Como variam as Iris? | [Iris, Retina 13″ fim de 2013](https://support.apple.com/pt-br/111946) · [Iris 6100, Retina 13″ início de 2015](https://support.apple.com/pt-br/111959) · [Iris 550, 13″ quatro portas de 2016](https://support.apple.com/pt-br/112003) · [Iris Plus 650, 13″ quatro portas de 2017](https://support.apple.com/pt-br/111972) | Separar Haswell, Broadwell, Skylake e Kaby Lake por modelo antes de comparar APIs. |
| Quais Macs usar como controles? | [Iris Plus, 13″ quatro portas de 2020](https://support.apple.com/pt-br/111339) · [UHD 630, 16″ de 2019](https://support.apple.com/pt-br/111932) | Ice Lake para a integrada e UHD 630 com Radeon para detectar troca de GPU. |

## 2. APIs Apple e execução Metal

| Pergunta de engenharia | Fontes e trechos | Como usar |
|---|---|---|
| A GPU selecionada é a pretendida? | [MTLCopyAllDevices](https://developer.apple.com/documentation/metal/finding-multiple-gpus-on-an-intel-based-mac) · [supportsFamily](https://developer.apple.com/documentation/metal/mtldevice/supportsfamily%28_%3A%29) · [família de recursos](https://developer.apple.com/documentation/metal/mtlgpufamily/mac2) · [tabelas Apple](https://developer.apple.com/metal/Metal-Feature-Set-Tables.pdf) | Enumerar dispositivos, registrar registryID e consultar capacidades por família. |
| O shader usa MSL 2.3? | [opção languageVersion](https://developer.apple.com/documentation/metal/mtlcompileoptions/languageversion) · [.version2_3](https://developer.apple.com/documentation/metal/mtllanguageversion/version2_3) · [MSL explícito na sonda](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_probe.swift#L70) · [nos recursos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L46) | Comparar a compilação padrão com a explícita no mesmo dispositivo e verificar a saída. |
| Por que a leitura voltou zerada? | [modos de armazenamento para Intel e AMD](https://developer.apple.com/documentation/metal/choosing-a-resource-storage-mode-for-intel-and-amd-gpus) · [sincronização de recursos managed](https://developer.apple.com/documentation/metal/synchronizing-a-managed-resource-in-macos) · [CVMetalTextureCacheCreateTextureFromImage](https://developer.apple.com/documentation/corevideo/cvmetaltexturecachecreatetexturefromimage%28_%3A_%3A_%3A_%3A_%3A_%3A_%3A_%3A_%3A%29) | Conferir armazenamento, sincronização, plano e stride antes de atribuir a falha ao display. |
| O arquivo binário persiste? | [Arquivo binário](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L54-L60) · [fluxo da Apple](https://developer.apple.com/documentation/metal/creating-binary-archives-from-device-built-pipeline-state-objects) · [failOnBinaryArchiveMiss](https://developer.apple.com/documentation/metal/mtlpipelineoption/failonbinaryarchivemiss) | Reabrir em outro processo e exigir falha em caso de ausência. Comparar com um pipeline diferente. |
| O comando chegou à GPU? | [Comandos indiretos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L102-L110) · [ferramentas Metal do Xcode](https://developer.apple.com/documentation/xcode/monitoring-your-metal-apps-graphics-performance) | Comparar despacho direto e indireto. Separar tempo de CPU, tempo da GPU e apresentação. |

## 3. Vídeo e codecs

| Pergunta de engenharia | Fontes e trechos | Como usar |
|---|---|---|
| O que a Intel documenta? | [ficha de decodificação da 12ª geração](https://edc.intel.com/content/www/us/en/design/ipla/software-development-platforms/client/platforms/alder-lake-desktop/12th-generation-intel-core-processors-datasheet-volume-1-of-2/001/hardware-accelerated-video-decode/) · [catálogo de mídia Intel](https://www.intel.com/content/www/us/en/docs/onevpl/developer-reference-media-intel-hardware/1-1/overview.html) · [matriz iHD fixada na revisão 520dc026](https://github.com/intel/media-driver/blob/520dc02679739232c17c1fa4c6a6a760a96b23b6/README.md) | Conferir perfil, profundidade e notas da plataforma. A ressalva de VP8 em TGLx impede extrapolar suporte a Alder Lake. |
| O decoder usa hardware? | [RequireHardwareAcceleratedVideoDecoder](https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requirehardwareacceleratedvideodecoder) · [UsingHardwareAcceleratedVideoDecoder](https://developer.apple.com/documentation/videotoolbox/kvtdecompressionpropertykey_usinghardwareacceleratedvideodecoder) · [metal_probe.swift](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_probe.swift#L965-L991) | Exigir hardware e consultar a sessão depois do primeiro quadro válido. Registrar o erro se a abertura falhar. |
| O decoder e o Metal usam a mesma GPU? | [UsingGPURegistryID](https://developer.apple.com/documentation/videotoolbox/kvtdecompressionpropertykey_usinggpuregistryid) · [RequiredDecoderGPURegistryID](https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requireddecodergpuregistryid) · [launcher](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_lab.sh#L5-L16) · [teste de recursos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L200) · [teste de vídeo](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_probe.swift#L1115) | Comparar IDs no mesmo boot. Se a propriedade estiver ausente, marcar atribuição desconhecida. |
| Como confrontar Linux e macOS? | [vainfo](https://github.com/intel/libva-utils) · [Intel Media Driver](https://github.com/intel/media-driver) · [libva](https://github.com/intel/libva) · [oneVPL](https://github.com/intel/libvpl) · [FFmpeg e seu contexto VT](https://ffmpeg.org/doxygen/trunk/hwcontext__videotoolbox_8c.html) | Comparar o mesmo arquivo nas duas pilhas. Registrar versões e execução efetiva além do perfil anunciado. |

## 4. Driver e gerenciamento de memória

| Pergunta de engenharia | Fontes e trechos | Como usar |
|---|---|---|
| Qual componente mudou? | [WhateverXe](https://github.com/b00t0x/WhateverXe) · [WhateverXe-Graphics](https://github.com/b00t0x/WhateverXe-Graphics) · [FAQ Intel do WhateverGreen](https://github.com/acidanthera/WhateverGreen/blob/master/Manual/FAQ.IntelHD.en.md) | Registrar versões da kext e do pacote gráfico. Usar WhateverGreen como referência histórica de framebuffer. |
| Quando liberar o mapeamento? | [i915, documentação do kernel](https://docs.kernel.org/gpu/i915.html) · [GGTT no Linux 6.12](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_ggtt.c) · [Isolamento GGTT](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/WhateverXe/kern_display13_fb_sysmem.hpp#L67) · [ao remover](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/WhateverXe/kern_display13_fb_sysmem.hpp#L124) | Comparar publicação e remoção de páginas, retenção em caso de divergência e custo de leitura. |
| Onde procurar atrasos de vídeo? | [Interrupções GT](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_gt_irq.c) · [Máscaras VCS/VECS](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/WhateverXe/kern_xelp_video_irq.hpp#L105) | Conferir máscaras, reconhecimento e progresso de cada engine separadamente. |

## 5. Reprodutibilidade no projeto

| Pergunta de engenharia | Fontes e trechos | Como usar |
|---|---|---|
| Qual é a base da pesquisa? | [CI880](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49711988209) · [PR #106](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/106) · [33927c2](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/33927c25659cf0fc8407b97443309dbc5756840d) | A CI documenta a base anterior. Os trechos do PR estão presos à revisão estudada. |
| O que passou individualmente? | [Nove modos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_lab.sh#L9-L20) · [Vídeo opcional](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_lab.sh#L21-L40) · [WhateverXe-Enhanced, testes de mídia](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_compare.py) | Inspecionar os logs por recurso e codec. Separar casos opcionais indisponíveis de testes aprovados. |

## 6. Issues e fóruns • hipóteses para reproduzir

| Pergunta de engenharia | Fontes e trechos | Como usar |
|---|---|---|
| A 46A3 iniciou com aceleração? | [WhateverXe #76](https://github.com/b00t0x/WhateverXe/issues/76) · [WhateverXe #114](https://github.com/b00t0x/WhateverXe/issues/114) | Comparar perfil GT e serviços ativos. Confirmar um comando concluído com saída válida. |
| O travamento ocorre em qual etapa? | [WhateverXe #126](https://github.com/b00t0x/WhateverXe/issues/126) · [WhateverXe #23](https://github.com/b00t0x/WhateverXe/issues/23) · [MacRumors · MBP 16″](https://forums.macrumors.com/threads/16-mbp-gpu-panics.2221004/) | Separar render, decode, composição e tela cheia. Os equipamentos dos relatos variam. |
| Uma atualização retirou componentes? | [investigação do OCLP sobre Ventura](https://github.com/dortania/OpenCore-Legacy-Patcher/issues/998) · [debate sobre Monterey](https://forums.macrumors.com/edit-history/5018436/view) | Verificar a versão exata do sistema e os drivers presentes antes de concluir que a GPU perdeu capacidade física. |

