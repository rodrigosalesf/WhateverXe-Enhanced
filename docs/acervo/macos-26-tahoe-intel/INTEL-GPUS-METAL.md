# GPUs Intel nos Macs e Metal • da GMA à Xe-LP

**Acervo técnico do WhateverXe-Enhanced · 16/12/2026 · estudo documental**  
Acer Aspire A515-57 · i5-12450H · 8086:46A3 · Tahoe 26.7.3 (25G342) · painel eDP 1080p de 6 bits

[Índice do acervo](README.md) · [Protocolo de validação e revisão do código](INTEL-METAL-VALIDACAO.md) · [Observações da VM](RESULTADOS.md) · [Referências de drivers](../../research/INTEL-MACOS-DRIVER-REFERENCES.md)

## A decisão para o projeto

A primeira comparação que vale fazer é com um **MacBook Pro de 13″ de 2020 com quatro portas Thunderbolt 3 e Iris Plus Ice Lake**. É uma referência Intel integrada com suporte de fábrica, próxima da transição para Xe-LP. Usar um MacBook Pro 16″ de 2019 com UHD 630 e Radeon como segundo controle permite investigar a seleção entre GPUs. Em cada máquina, repetir a mesma carga e anotar a versão do sistema. Uma diferença de macOS ou driver limita a comparação.

A [Intel identifica 0x46A3 no i5-12450H](https://www.intel.com/content/www/us/en/products/sku/132222/intel-core-i512450h-processor-12m-cache-up-to-4-40-ghz/specifications.html). A designação UHD também aparece em Macs mais antigos. O [guia Xe-LP](https://www.intel.com/content/www/us/en/developer/articles/guide/lp-api-developer-optimization-guide.html) situa Alder Lake em outra arquitetura. **UHD 630 e UHD 46A3 não são intercambiáveis.** Nenhuma ficha de Mac abaixo certifica a 46A3 no macOS.

O melhor uso dos Macs reais é construir referências de comportamento por API. Para registradores, interrupções e memória da Xe-LP, usar a documentação da geração Intel correta e o código correspondente. Não transplantar identificadores, tabelas de conectores, firmware ou valores de registradores entre gerações.

## 1. O que cada família ensina

A tabela usa exemplos de modelos, não uma lista exaustiva. As fichas da Apple identificam a configuração. As gerações são uma classificação arquitetural para orientar a investigação. O nome comercial sozinho não determina suporte.

| Família e amostra Apple | Geração ou contexto | Pergunta útil para o projeto |
|---|---|---|
| [GMA 950 e X3100](https://support.apple.com/fr-afri/112595) | Antes de Metal. A fonte é um inventário histórico de requisitos do Aperture | Como separar imagem na tela, composição e aceleração 3D? Preservar como referência histórica. Não procurar um driver Metal nessas GPUs. |
| [HD 3000, MBP 13″ início de 2011](https://support.apple.com/pt-br/112600) | Sandy Bridge, Gen6, anterior ao corte oficial de Metal para esse portátil | Um desktop acelerado por APIs anteriores não garante que exista um MTLDevice utilizável. |
| [HD 4000, Retina 13″ fim de 2012](https://support.apple.com/pt-br/118463) | Ivy Bridge, Gen7. Primeira geração integrada Intel dos MacBook Pro cobertos pela lista Metal da Apple | Distinguir suporte histórico, componentes presentes no sistema e funcionamento no macOS instalado. |
| [Iris, Retina 13″ fim de 2013](https://support.apple.com/pt-br/111946) | Haswell, Gen7.5. Iris Pro é outra configuração da família, com eDRAM em modelos como 5200 | Repetir o mesmo shader com diferentes tamanhos de conjunto de trabalho. Não inferir banda ou cache pelo nome Iris. |
| [Iris 6100, Retina 13″ início de 2015](https://support.apple.com/pt-br/111959) | Broadwell, Gen8 | Controle legado para buffers, texturas, formatos e leitura de resultados. Conferir disponibilidade da API no SO de origem. |
| [Iris 550, 13″ quatro portas de 2016](https://support.apple.com/pt-br/112003) | Skylake, Gen9 | Separar renderização Metal de suporte de mídia por perfil e profundidade. |
| [Iris Plus 650, 13″ quatro portas de 2017](https://support.apple.com/pt-br/111972) | Kaby Lake, Gen9.5 | Comparar H.264 com HEVC Main e Main10, registrando o decodificador efetivamente selecionado. |
| [UHD 630, 16″ de 2019](https://support.apple.com/pt-br/111932) | Coffee Lake, Gen9.5, com Radeon dedicada | Provar quais GPUs renderizam, decodificam e dirigem a tela. Repetir sem monitor externo. |
| [Iris Plus, 13″ quatro portas de 2020](https://support.apple.com/pt-br/111339) | Ice Lake, Gen11. Não confundir com o modelo de duas portas | Referência prioritária para Core Video, memória compartilhada e Metal Intel de fábrica. |
| [UHD 46A3, Acer](https://www.intel.com/content/www/us/en/products/sku/132222/intel-core-i512450h-processor-12m-cache-up-to-4-40-ghz/specifications.html) | Alder Lake-H, Xe-LP, Gen12. Alvo experimental | Verificar no equipamento a combinação exata de kext, pacote gráfico, firmware, sistema e aplicação. |

A [lista oficial da Apple](https://support.apple.com/pt-br/102894) classifica **modelos e versões do sistema**. O corte de 2012 para MacBook Pro não prova todos os recursos posteriores em toda GPU instalada. A [investigação do OCLP sobre Ventura](https://github.com/dortania/OpenCore-Legacy-Patcher/issues/998) documenta a retirada de componentes gráficos de Haswell, Broadwell e Skylake. O [debate sobre Monterey](https://forums.macrumors.com/edit-history/5018436/view) registra a perda de aceleração Ivy Bridge. Isso explica por que um teste de 2015 não estabelece o suporte no Tahoe.

## 2. Como o macOS chega à GPU

| Camada | Responsabilidade e evidência | O que continua em aberto |
|---|---|---|
| Aplicativo, MetalKit, Core Image | Selecionam dispositivo, recursos e trabalho. Enumerar com [MTLCopyAllDevices](https://developer.apple.com/documentation/metal/finding-multiple-gpus-on-an-intel-based-mac) | O aplicativo pode selecionar uma GPU diferente da sonda. |
| Metal e compilador | Fonte MSL → biblioteca → função → estado de pipeline → comandos → fila → conclusão. Registrar erro em cada fronteira | Um arquivo AIR compilado offline não executa trabalho. A criação do pipeline também não garante pixels corretos. |
| Driver gráfico e serviços de aceleração | O runtime usa a implementação associada ao dispositivo. Correlacionar registryID, IORegistry, versões dos componentes e execução | A interface interna da Apple não é um contrato público para portar drivers. Bundle instalado não demonstra serviço ativo. |
| Kext, mapeamentos e engines | O projeto intervém em caminhos de memória, display e interrupções. Relacionar falhas a progresso e conclusão | Integridade da GGTT não prova execução de shader nem coerência completa de caches. |
| Compositor e display | CAMetalLayer, composição pelo WindowServer quando aplicável, framebuffer e saída física | Um resultado offscreen correto ainda pode sofrer erro de apresentação, cor, sincronismo ou scanout. |
| VideoToolbox e Core Video | Fluxo comprimido → sessão → CVPixelBuffer → planos acessíveis por Metal | A escolha do decoder é independente da escolha do shader. Um decoder por CPU também pode alimentar Metal. |

Descrição funcional das interfaces públicas e do projeto. A ordem interna exata do driver proprietário varia. Consultar [WhateverXe](https://github.com/b00t0x/WhateverXe), [WhateverXe-Graphics](https://github.com/b00t0x/WhateverXe-Graphics) e [FAQ Intel do WhateverGreen](https://github.com/acidanthera/WhateverGreen/blob/master/Manual/FAQ.IntelHD.en.md). Este último descreve inclusive iGPU sem conectores usada para mídia. É uma referência de arquitetura e diagnóstico, sem recomendação de instalar duas soluções de patches juntas.

## 3. Metal 2, MSL 2.3 e Mac2 são perguntas diferentes

- **Metal 2 ou 3** identifica uma geração de tecnologias da plataforma. Registrar sistema, SDK e cobertura oficial do Mac.
- **MSL 2.3** é a linguagem solicitada no compilador. A [opção languageVersion](https://developer.apple.com/documentation/metal/mtlcompileoptions/languageversion) usa por padrão a versão mais recente aplicável. Fixar [.version2_3](https://developer.apple.com/documentation/metal/mtllanguageversion/version2_3) torna a comparação repetível. Isso não habilita uma capacidade física ausente.
- **Mac2** é uma [família de recursos](https://developer.apple.com/documentation/metal/mtlgpufamily/mac2). Consultar [supportsFamily](https://developer.apple.com/documentation/metal/mtldevice/supportsfamily%28_%3A%29), limites e propriedades como argumentBuffersSupport. Cruzar com as [tabelas Apple](https://developer.apple.com/metal/Metal-Feature-Set-Tables.pdf) e testar o recurso específico. Não traduzir Gen9, Gen11 ou Xe-LP em um número de família Metal.
- **Suporte funcional** requer resultado correto, repetível e atribuído à GPU certa. O [observatório](RESULTADOS.md) já registrou compute simples e leitura com nove versões de MSL na GPU virtual, mesmo com Mac2, Metal3 e Metal4 falsos. Portanto, o valor adicional do PR #106 é ampliar os caminhos testados e a atribuição de falhas. A execução de um kernel simples já existia.

### Memória e leitura de pixels

Verificar [modos de armazenamento para Intel e AMD](https://developer.apple.com/documentation/metal/choosing-a-resource-storage-mode-for-intel-and-amd-gpus) e [sincronização de recursos managed](https://developer.apple.com/documentation/metal/synchronizing-a-managed-resource-in-macos). Consultar hasUnifiedMemory e validar separadamente cada tipo de recurso. Um buffer compartilhado disponível não garante textura compartilhada em qualquer formato.

1. **Shared** permite acesso de CPU e GPU quando suportado. Esperar a conclusão da escrita antes da leitura e impedir reutilização prematura.
2. **Managed** exige disciplina explícita de sincronização. Para buffers alterados pela CPU, informar a faixa modificada com didModifyRange. Para leitura pela CPU após a GPU, codificar synchronize e aguardar conclusão quando exigido.
3. **Private** fica sob controle da GPU. Copiar por blit para um buffer compatível com leitura de CPU, conferir alinhamento, bytesPerRow e conclusão. Nunca usar ausência de leitura direta como prova de falha do shader.

No [histórico da VM](RESULTADOS.md), texturas convencionais tiveram leitura direta zerada, enquanto cópia intermediária e IOSurface deram dados corretos. Repetir com padrão conhecido, mesmo formato, mesmo armazenamento permitido e mesma fila. Separar erro na leitura de defeito no display antes de investigar a kext.

## 4. Vídeo na Xe-LP e prioridade dos codecs

A [ficha de decodificação da 12ª geração](https://edc.intel.com/content/www/us/en/design/ipla/software-development-platforms/client/platforms/alder-lake-desktop/12th-generation-intel-core-processors-datasheet-volume-1-of-2/001/hardware-accelerated-video-decode/) inclui AVC, HEVC, VP9, JPEG e AV1. Conferir o [catálogo de mídia Intel](https://www.intel.com/content/www/us/en/docs/onevpl/developer-reference-media-intel-hardware/1-1/overview.html) e a [matriz iHD fixada na revisão 520dc026](https://github.com/intel/media-driver/blob/520dc02679739232c17c1fa4c6a6a760a96b23b6/README.md). Na tabela iHD, TGLx inclui ADL-P, mas há exceções por codec e pela compilação do driver. Decodificação e codificação são colunas de capacidade distintas.

| Ordem proposta | Experimento | Como interpretar |
|---|---|---|
| 1 · H.264 8 bits e HEVC Main/Main10 | Comparar sessões obrigatórias por hardware e controles por software. Validar NV12 e P010, inclusive stride não trivial | Controle positivo no Acer segundo o histórico do projeto. Requalificar por build, perfil e sequência. |
| 2 · VP9 perfis 0 e 2 | Começar com 8 bits, depois 10 bits. Confirmar amostras comprimidas válidas antes de abrir VT | Uma falha no contêiner ou demux não diz se o engine é capaz. Se o decoder abre em hardware e produz quadros, avançar para Metal. |
| 3 · AV1 Main 8 e 10 bits | Verificar no Ubuntu o perfil VA-API exposto, o tipo de build iHD e a decodificação real. Repetir no macOS com o mesmo conteúdo | A matriz Linux distingue Full-Feature e Free-Kernel. Não deduzir codificação AV1 nem exposição no VideoToolbox a partir de decode físico. |
| 4 · VP8 | Exigir evidência local antes de dedicar um backend a esse codec | A nota de VP8 na coluna TGLx restringe esse caminho a Tiger Lake. O agrupamento de Alder Lake em TGLx não basta. Isso limita a inferência sobre iHD, sem provar impossibilidade física universal. |

No Ubuntu, guardar versão de kernel, iHD, saída de [vainfo](https://github.com/intel/libva-utils) e execução sobre o mesmo arquivo. Perfil listado é apenas capacidade declarada. Usar [FFmpeg e seu contexto VT](https://ffmpeg.org/doxygen/trunk/hwcontext__videotoolbox_8c.html) para estudar a tradução de formatos. O backend Linux usa VA-API e DRM, sem equivalência direta com VideoToolbox, IOKit ou DriverKit. O registro de uma extensão por si só não torna um codec acessível ao Safari.

### Cor e limites de zero-copy

Usar [CVMetalTextureCacheCreateTextureFromImage](https://developer.apple.com/documentation/corevideo/cvmetaltexturecachecreatetexturefromimage%28_%3A_%3A_%3A_%3A_%3A_%3A_%3A_%3A_%3A%29) para criar vistas por plano. Em NV12 4:2:0 testar R8Unorm para Y e RG8Unorm para CbCr. Em P010 testar R16Unorm e RG16Unorm se aceitos, considerando os dez bits significativos na parte alta. Obter dimensões e stride reais por plano. Reter CVPixelBuffer e CVMetalTexture até conclusão do trabalho que os consome.

Registrar matriz YCbCr, primárias, função de transferência, faixa e posição da crominância. Comparar preto, branco, cinzas, cores saturadas e bordas. Para faixa de vídeo, Y nominal é 16–235 em 8 bits e 64–940 em 10 bits. Não tratar todo P010 como HDR ou toda matriz BT.2020 como PQ. Uma saída RGBA8 pode ocultar perda de precisão. Validar em alta precisão antes da conversão final para o painel.

O compartilhamento de uma IOSurface indica uma oportunidade de evitar cópia nessa fronteira. Contabilizar blits, alocações, retenção de referências, conversões e pool do decoder. Em 3840×2160 RGBA8, um buffer compacto ocupa 31,64 MiB. Passar de três para dois poupa esse valor de **payload de saída**, antes de padding. Medir memória residente e filas para saber o efeito total.

## 5. Evidências externas que merecem reprodução

| Fonte e natureza | Pista | Experimento discriminante |
|---|---|---|
| [WhateverXe #76](https://github.com/b00t0x/WhateverXe/issues/76) · relato 46A3 | Perfil GT, máscara de vídeo e travamento ao iniciar aceleração | Registrar revisão PCI, topologia e último estágio atingido. Preservar verificações de compatibilidade. Não generalizar máscara entre revisões. |
| [WhateverXe #114](https://github.com/b00t0x/WhateverXe/issues/114) · relato 46A3 no Sequoia | Framebuffer visível e acelerador incompleto em uma combinação de versões | Comparar a pilha completa que inicia com a que falha. Exigir comando concluído e resultado correto antes de avaliar FPS. |
| [WhateverXe #126](https://github.com/b00t0x/WhateverXe/issues/126) · outros equipamentos | RCS, reinicializações e congelamento do WindowServer | Separar render isolado, vídeo isolado e ambos. Correlacionar primeiro timeout com engine e fila. Não presumir mesma causa em 46A3. |
| [WhateverXe #23](https://github.com/b00t0x/WhateverXe/issues/23) · Tiger Lake | Falhas envolvendo AppleGVACore e transferência de imagem | Comparar decode sem Metal, Metal sem decode, composição em janela e tela cheia. Investigar DRM em estudo separado. |
| [MacRumors · MBP 16″](https://forums.macrumors.com/threads/16-mbp-gpu-panics.2221004/) · observação anedótica | Relato de falha em filtro Sobel com a GPU Intel selecionada | Usar o mesmo filtro, dimensões e bordas em cada GPU explicitamente escolhida. Os relatos não medem prevalência. |

As fontes comunitárias levantam hipóteses. Os critérios de aceitação vêm das APIs e da repetição no equipamento. O próximo passo está no [protocolo de validação](INTEL-METAL-VALIDACAO.md). Nenhum ensaio físico foi executado nesta pesquisa.
