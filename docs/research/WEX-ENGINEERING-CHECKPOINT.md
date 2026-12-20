# Checkpoint de engenharia WEX

## Retomada e proveniência

- `experiment/gpe-acer-46a3` e `experiment/gpe-acer-46a3-r2-validation` estavam em `f9851ca61ffd9c885f33e93559d5fac3a54f52b3`. O [comparador GitHub](https://github.com/rodrigosalesf/WhateverXe-Enhanced/compare/c6a947f...f9851ca) confirma que essa linha já inclui a base comum `c6a947f`.
- `main` estava em `d0065a4` após o [PR #115](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/115). O [PR #113](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/113) é uma linha paralela de mídia com CI própria. O [PR #109](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/109) é a matriz anterior de dispositivos Metal.
- O último pacote verde recuperado na linha GPE é o Release/Debug de `4736421` no [run 50547635755](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50547635755). O [run 50552019443](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50552019443) falhou na etapa CPU; o [run 50552619431](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50552619431) registrou os três erros de fixtures detalhados abaixo.
- O [run histórico 49719390894](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49719390894) é o laboratório Metal 2.3 de `33927c2`. A baseline física complementar está no [acervo Intel Tahoe em 11d37a4](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/11d37a4/docs/acervo/macos-26-tahoe-intel).
- Os checkouts locais inspecionados tinham trabalho anterior de HDMI e mídia. O histórico desktop consultado não continha a sessão cloud interrompida. A retomada usa o estado publicado de Git e Actions.

## FG0

A branch `experiment/gpe-acer-46a3-continuation` contém a correção dos replays `host_publication`, `accelerator_resources` e `tgl_iosurface_install` em `9a81370`. A falha era de link/compilação após a introdução dos novos pontos de chamada ADL-P. As fixtures compilam o trecho de produção e agora detectam entrada indevida nas novas rotas quando a captura de startup e o boot-arg de fence estão ausentes. Os três modos passaram com os controles existentes de admissão, ownership, rollback e mutações. O funcionamento dos hooks ADL-P exige validação própria.

O build Release experimental, com Lilu `e4748cc` e MacKernelSDK `05094e5`, produziu ambas as kexts. UUID de WhateverXe `DC745998-3E54-3209-A02A-BFF1776263D0`. SHA-256 do pacote `edbfbb09b6f458b4c62a8af2b7a4d69f0d05a19bee0a3689ac808a2f32f7b3fe`.

`tools/physical/validate-acer-metal.sh build/physical` registra identidade e versões carregadas e executa sondas offscreen com timeout por processo. A execução local no Acer 46A3 com macOS 26.7.3 (25G342) verificou compute/render, readback BGRA via IOSurface e pixels NV12/P010. A pilha instalada correspondia a WhateverXe 0.9.0, UUID `60C21DD8-73B5-3E66-A588-13E560934558`. O resultado valida o caminho offscreen dessa pilha com display conectado. A qualificação do pacote recém-compilado, a operação com display indisponível e o caminho funcional de Argument Buffers Tier 2 ainda precisam de evidência separada.

## WEX Motion Engine

| Frente | Antes | Evidência atual | Maturidade |
| --- | --- | --- | --- |
| GPE e fixtures | CI falhava antes do build | Três replays direcionados, build Release empacotado | N4 para os replays |
| Metal offscreen | Baseline anterior por CI/acervo | Compute/render, IOSurface e NV12/P010 no Acer ativo | N5 na pilha carregada |
| WEX-SR | Sem pipeline nesta branch | Bilinear, Catmull–Rom, Lanczos-3, triângulos orientados por contraste, sharpening local e portas FP32 de EASU/RCAS | N5 nas fixtures e no benchmark isolado |
| WEX-OF | Sem pipeline nesta branch | Pirâmide, SAD por bloco, vetores nas duas direções, erro e confiança. Referência CPU com refinamento subpixel | N5 para vetores inteiros da fixture Metal |
| WEX-FG | Sem pipeline nesta branch | Warp inverso bidirecional de luma, consistência e fallback. Corte estimado na CPU e sinalizado ao caminho GPU | N5 para o teste sintético de translação inteira |
| FG4 | Rotas de superfície existentes no probe | Views NV12/P010 do pool Core Video via IOSurface, retenção até conclusão e validação dos bits baixos P010 | N5 para leitura de luma sem cópia de CPU |
| XePlayer | Decodificação existente e ajustes VP8 no tip recuperado | MetalFX espacial opt-in com controles nativo e P010 | N5 para reprodução SDR curta |
| Captura externa | Sem prévia nesta branch | Janela escolhida por ID, mailbox de um frame, EASU, 12 comandos no Acer | N5 para preview espacial de janela sintética |
| WEX-FP, WEX-AQ e energia | Pesquisa anterior de GPE e potência | Orçamentos ainda dependem de captura, apresentação e testes pareados | Sem qualificação Motion |

`tools/motion/run.sh build/physical 30` compila host e MSL 2.3, valida os pixels e grava CSV. O CSV mede encode, submit e espera de cada comando já com as texturas alocadas. GPU time é registrado quando disponível. Para a referência portátil, execute `python3 tools/motion/test_flow_reference.py build/flow-reference.json`. PSNR perfeito nos recortes sintéticos é representado por JSON nulo e MSE igual a zero.

## Resultados adicionais

- A primeira passagem CPU local executou 292 modos com sucesso e teve oito falhas de ambiente. Sete scripts precisavam do `defusedxml` e o replay VDEnc precisava dos diretórios de SDK/Lilu. Os oito passaram na reexecução direcionada com os headers da CI e Python 3.16 com a dependência fixada. Os modos com blobs doadores e TSan Linux permaneceram condicionais. [CI FG0](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50564422181)
- O benchmark de 30 amostras por resolução comparou reutilização de amostras em memória de threadgroup com a versão de leituras repetidas. Em 1080p, a mediana de host caiu de 21,51 para 11,93 ms. A mediana estimada pelo relógio da GPU caiu de 18,07 para 10,03 ms. O P95 de host permaneceu acima de 16,67 ms. Isso mede pirâmide, flow e warp de luma, sem captura, conversão, SR ou apresentação.
- A confiança bidirecional controla a mistura de fallback. Em 30 quadros retidos por cena, a 640×360, os resultados médios PSNR/SSIM foram **39,87 dB / 0,9767** em Bosphorus, frente a **35,65 / 0,9332** para blending, e **22,65 dB / 0,6817** em Jockey, frente a **22,60 / 0,6759**. Antes da mistura por confiança, Jockey caiu para **21,12 / 0,6434** e Bosphorus atingiu **41,54 / 0,9872**. O controle previne perda na amostra rápida e reduz ganho na amostra lenta. As duas cenas foram captadas a 120 fps. A avaliação decimou para 60 fps, removeu os índices ímpares e mediu apenas a luma. [UVG Dataset, Mercat, Viitanen e Vanne](https://ultravideo.fi/dataset.html)
- No Acer, a sonda MetalFX espacial criou o scaler e confirmou duas intensidades distintas por readback. A sonda temporal recebeu `supportsDevice=true` e falhou em `IGAccelComputeCommandEncoder::setKernel` na chamada de encode. O interpolador declarou `supportsDevice=false`. Executar as três sondas separadamente com `xcrun swiftc -O tools/motion/SpatialScaler.swift tools/motion/MetalFXProbe.swift -o build/metalfx` e os argumentos `inventory`, `spatial` e `temporal`.
- `XePlayer --metalfx-spatial arquivo.mp4` usou o scaler opt-in para o vídeo SDR 640×360 apresentado em 960×540. O smoke reportou 68 submissões MetalFX, 65 apresentações com timestamp e zero falhas de command buffer. A rota P010 permaneceu nativa e confirmou 59 apresentações. As medidas são curtas e dependem da cadência do clipe e do display. Frame Generation ainda está no laboratório.

## Decisões e fontes

- O caminho inicial usa shaders independentes em MSL. Para portar FidelityFX, a tradução automática ajuda a comparar código gerado, a tradução manual preserva melhor os contratos de sampling e precisão, e uma implementação independente reduz dependências no primeiro bring-up. A alternativa híbrida pode manter um oráculo de referência de EASU/RCAS e rotinas locais de apresentação. A etapa atual inclui filtros próprios e uma adaptação FP32 de EASU/RCAS com o aviso MIT da AMD. [FidelityFX Frame Interpolation](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/frame-interpolation/) · [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) · [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross)
- XeSS-FG integra motion vectors, profundidade, constantes do frame e XeLL com o swapchain. Esse contrato orienta a futura rota integrada ao renderizador. O fallback DP4a de XeSS-SR não estabelece suporte para XeSS-FG. [XeSS-FG Developer Guide](https://www.intel.com/content/www/us/en/developer/articles/technical/xess-fg-developer-guide.html)
- A rota de captura externa deve produzir sua própria estimativa de movimento e separar UI sempre que houver dados apropriados. A rota integrada pode receber UI, profundidade e vetores diretamente. [Lossless Scaling](https://store.steampowered.com/app/993090/Lossless_Scaling/) · [ScreenCaptureKit](https://developer.apple.com/documentation/screencapturekit) · [NVIDIA DLSS](https://developer.nvidia.com/rtx/dlss) · [MetalFX](https://developer.apple.com/documentation/metalfx)
- Repositórios consultados pelo GitHub. Licença ausente no campo de metadados precisa de verificação por arquivo antes de reutilização. Nenhum código ou binário desta tabela foi incorporado neste ciclo.

| Referência | HEAD de main | Tag listada | Licença do GitHub |
| --- | --- | --- | --- |
| [Mine2Metal](https://github.com/HoshizoraAkira/Mine2Metal) | `014690c2d9e1` | v0.0.2 | MIT |
| [XeAV1](https://github.com/AbyanDimas/XeAV1) | `4e5be600f264` | v1.0.3 | MIT |
| [XeVPx](https://github.com/AbyanDimas/XeVPx) | `ef4734cec9e0` | v1.2.0 | MIT |
| [VP8MetalDecoder](https://github.com/medkintos/VP8MetalDecoder) | `d50764f8dd96` | v1.0.1 | Sem identificação |
| [VPXFixUp](https://github.com/medkintos/VPXFixUp) | `2105a570eb33` | v1.0.1 | Sem identificação |
| [XePlus](https://github.com/tsuchinaka/XePlus) | `971e8f35225e` | v0.0.4 | BSD-3-Clause |
| [CASyncFix](https://github.com/trungkiengrxer/CASyncFix) | `187e7c5c6581` | v0.9.0 | Sem identificação |
| [SharedCacheWire](https://github.com/trungkiengrxer/SharedCacheWire) | `4fc429e8a8e3` | v0.1.1 | Sem identificação |

## Reprodução da captura externa

`xcrun swiftc -O -swift-version 5 -target x86_64-apple-macos14.0 tools/motion/SpatialScaler.swift tools/motion/CapturePreview.swift -o build/wex-capture` compila a prévia. Em uma sessão com permissão de gravação de tela, `build/wex-capture --list` enumera janelas elegíveis. `build/wex-capture ID DIRETORIO/spatial.metallib easu` abre a prévia dessa janela e usa o metallib gravado por `tools/motion/run.sh`. A janela da própria prévia fica fora da listagem do processo. O teste com `--smoke 12` contou 12 comandos Metal concluídos e 12 passagens de escala sobre a janela de um XePlayer de teste. O teste ainda não mede apresentação via timestamps nem reconstrói quadros na captura.

## Próximo incremento

O próximo arquivo é `tools/motion/flow.metal`. A primeira mudança é controlar divergência entre blocos com um teste de oclusão e acrescentar saída de erro por pixel antes de expandir o warp para chroma. Para vídeo colorido, reutilizar a retenção do Core Video antes de integrar interpolação ao XePlayer.

FG1 ainda precisa de reconstrução temporal. FG2/FG3 precisam de refinamento GPU, validação em mais cenas, oclusões, limites de qualidade e medidas com captura e apresentação. FG4 precisa validar chroma, streaming de buffers reciclados e múltiplos frames em voo. Frame Generation colorido no XePlayer e na captura externa, pacing, adaptação e energia pareada seguem abertos.

## Continuação de 5bf64db

A branch `experiment/wex-player-color-pacing` adiciona Frame Generation BGRA no XePlayer, classificação GPU de cortes, fila de um original e métricas separadas de PTS nativo e sintetizado. Ver a [validação do XePlayer](WEX-XEPLAYER-FRAME-GENERATION.md) e o [procedimento de boot com identificação por UUID](WEX-ACER-BOOT-VALIDATION.md). A validação do novo boot permanece pendente.

## Operation Breakthrough

A branch experiment/wex-motion-breakthrough parte de 6d4e9e5. A menor resolução de fluxo no caminho 1080p30 reduz o custo sem mover processamento para o kernel. O WXF1 usa FIFO para os originais no modo Motion e recua da síntese quando há originais vencidos ou apresentação acumulada. A aplicação WEX Motion usa o módulo independente e ScreenCaptureKit para BGRA com FG e EASU. A EFI de origem permanece preservada. O próximo gargalo é a fase de apresentação/antecipação da chegada de quadros a 1080p30, seguido por captura de cadência irregular e avaliação colorida de P010. [Relatório e reprodução](WEX-OPERATION-BREAKTHROUGH.md)

## Operation Native Experience

Continuação de `fba99e0` em `experiment/wex-native-experience`. A build Intel acrescenta seleção de janela, aplicativo e monitor, ajuste para fonte de 30 fps, bypass e persistência por aplicativo. Os testes físicos incluem AppKit, AVKit, Chrome, apresentação Metal e HEVC P010 SDR no XePlayer. A saída externa ainda perde originais sob carga. O próximo boot de validação depende de mídia externa para o par candidato. [Resultados, limitações e reprodução](WEX-OPERATION-NATIVE-EXPERIENCE.md)
