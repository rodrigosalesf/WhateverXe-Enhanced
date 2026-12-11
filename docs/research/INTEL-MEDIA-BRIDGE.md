# IntelMediaBridge — estudo e especificação de produto
11/12/2026 · Frente complementar independente da WhateverXe-Enhanced. Objetivo: dext funcional para aceleração multimídia Intel, não demonstração de DriverKit nem outro reprodutor experimental.

## Hardware alvo
Acer Aspire 5 A515-57, Core i5-12450H (Alder Lake-P, 4P+4E/12 threads), Xe-LP UHD PCI 8086:46A3, RAM 20 GB, painel 1920x1080, macOS Tahoe 26 Intel x86_64 (build informada 25G342). Preservar a EFI, aceleração gráfica, H.264/HEVC, energia, áudio e estabilidade existentes. WhateverXe-Enhanced permanece responsável pela compatibilidade da pilha gráfica Apple. Confirmar a revisão real da kext e branch AMA antes de integrar; CI verde não equivale a execução física de codecs.

## Fundamentos e limitações
Intel iHD é um driver multimídia de espaço de usuário VA-API. No Linux depende de DRM/i915 para objetos de memória, endereçamento GPU, contextos, submissão, sincronização e energia. Codec HAL/MHW, MOS e GmmLib são referência para adaptação Darwin, não um driver PCI autônomo. TGLx inclui ADL-P. Priorizar VP9 profiles 0/2 e AV1 Main 8/10 bits, 4K60; preservar AVC/HEVC. README iHD restringe VP8 decode a Tiger Lake: comprovar capacidade ADL-P antes de implementar/anunciar. AV1 encode não é meta Xe-LP. VEBox/SFC, HDR, scaling e conversão de cores são expansão posterior.
DriverKit e PCIDriverKit fornecem serviços PCI sujeitos a entitlements e provisionamento; não demonstram acesso cooperativo à iGPU já gerenciada pela Apple. Não identificamos GPUDriverKit público. Não assumir que uma segunda personalidade PCI coexistirá. Não tomar posse exclusiva da GPU, não contornar proteções, não expor acesso bruto a memória/registradores. Respeitar proprietário existente, segurança DMA e ciclo de vida. Se a interface legítima cooperativa não existir, documentar a barreira e avaliar backend integrado à WhateverXe em branch separada; não inventar sucesso nem alterar EFI.
MediaExtension/MEVideoDecoder exige entitlement, opera em sandbox e depende de opt-in do aplicativo via VTRegisterProfessionalVideoWorkflowVideoDecoders; não implica integração sistêmica com Safari, Chrome, Firefox ou substituição automática de decodificadores Apple.

## Arquitetura
- IntelMediaCore: biblioteca C++ x86_64, lógica portável de codecs, estado e abstração de recursos; fixar revisões e licenças.
- IntelMediaHAL: contrato de backend Darwin, memória, contextos, sincronização e erros; backend real condicionado à integração cooperativa.
- IntelMediaBridge.dext: componente de produção, serviços e transporte autorizados, ABI versionada, sessões, quotas, validação, isolamento e teardown; app host para instalação/desinstalação conforme Apple.
- IntelMediaSurface: CVPixelBuffer/IOSurface NV12/P010, layout/stride/offset, coerência e lifetime; zero-copy somente quando demonstrado.
- IntelMediaExtension: integração opt-in se viável, não pré-requisito do primeiro frame.
- IntelMediaBench: CLI e player existente como clientes de validação, FFmpeg como cliente/referência, não como núcleo do driver.
Pipeline: bitstream -> parser/estado -> HAL -> serviço cooperativo do proprietário da GPU -> motor de mídia -> superfície -> cliente. VA-API/DRM não se tornam automaticamente APIs Darwin. VDBox decodifica; VEBox processa; SFC realiza scaling/conversão. HuC/GuC conforme necessidade comprovada, sem alterações de firmware/energia especulativas.
4K60: tráfego bruto teórico NV12 0,746 GB/s; P010 1,493 GB/s; BGRA 1,991 GB/s, excluindo padding, referências e cópias. Medir cópias reais.

## Roadmap de produto
1. Auditar código iHD, GmmLib, libva, i915 e WhateverXe; mapear dependências por arquivo/símbolo e fixar tags/SHAs/licenças. Preferir Free Kernel Build quando adequado.
2. Implementar componentes portáveis e backend cooperativo, com contrato de recursos e primeiro caminho real antes de expandir codecs. Investigar provisionamento legítimo cedo.
3. Entregar dext e host funcionais Darwin x86_64, API cliente segura, sessões e recuperação. Testes unitários são parte do produto, não substituem implementação.
4. Implementar VP9 profile 0/2 e AV1 Main 8/10 bits: referências, reordenação, EOS, flush, seek, bitstreams inválidos. VP8 somente com suporte comprovado.
5. Otimizar 4K30/4K60, filas limitadas, reutilização de buffers, IOSurface, sincronização, latência, consumo e memória.
6. Integrar FFmpeg/cliente existente; MediaExtension opt-in quando viável; matriz por aplicativo. VEBox/SFC, HDR e processamento avançado posteriormente.
7. Empacotamento, documentação PT-BR/EN, CI e release candidata claramente não validada em hardware até testes físicos. Metal fora do escopo. Não modificar main/EFI automaticamente.

## Critérios obrigatórios
- Bitstreams reais públicos rastreáveis; comparar saída/ordem com decodificador de referência (CRC ou tolerância documentada, tratar film grain).
- 1080p/4K30/4K60, NV12/P010, 10 minutos por perfil 4K60; registrar bitrate, FPS sustentado, dropped frames, latências p50/p95/p99, CPU, consumo, temperatura e memória.
- Modo hardware obrigatório falha explicitamente se indisponível. Sem fallback CPU silencioso. Declarar backend efetivo.
- Evidência independente de execução no motor de mídia correlacionada com submissão/conclusão e saída correta; propriedades VideoToolbox, símbolos e presença de dext não provam execução. Controle negativo com backend indisponível.
- Baseline H.264/HEVC, WindowServer, display interno, HDMI quando aplicável, áudio, suspensão/retomada, energia e teardown; separar limitações pré-existentes de regressões. Validar no Acer, não em runner genérico.
- Entradas inválidas, concorrência, cancelamento, timeouts, memória e recuperação; sem interfaces privilegiadas genéricas.
- CI Debug/Release x86_64 com SDK compatível, testes, análise estática, licenças, manifestos, checksums e logs. Classificar compilado, CI validado, hardware validado ou bloqueado. Não anunciar codec funcional sem evidência física.
- Se bloqueado por SDK/propriedade GPU/entitlements, entregar código portável útil e relatório preciso, não tratar a dext como concluída nem fabricar telemetria.

## Acervo de referências primárias
- https://github.com/intel/media-driver
- https://github.com/intel/media-driver/blob/master/docs/media_features.md
- https://github.com/intel/media-driver/releases
- https://github.com/intel/gmmlib
- https://github.com/intel/libva
- https://github.com/intel/vpl-gpu-rt
- https://github.com/torvalds/linux/tree/master/drivers/gpu/drm/i915
- https://github.com/intel/intel-graphics-compiler
- https://github.com/intel/media-delivery
- https://github.com/FFmpeg/FFmpeg
- https://github.com/b00t0x/WhateverXe
- https://github.com/b00t0x/WhateverXe-Graphics
- https://github.com/rodrigosalesf/WhateverXe-Enhanced
- https://developer.apple.com/documentation/driverkit
- https://developer.apple.com/documentation/pcidriverkit
- https://developer.apple.com/documentation/driverkit/requesting-entitlements-for-driverkit-development
- https://developer.apple.com/documentation/systemextensions
- https://developer.apple.com/documentation/iosurface
- https://developer.apple.com/documentation/corevideo
- https://developer.apple.com/documentation/videotoolbox
- https://developer.apple.com/documentation/mediaextension/mevideodecoder
- https://developer.apple.com/documentation/mediaextension/supporting-custom-media-formats-and-decoders
Revalidar versões, commits e licença por arquivo antes de importar código. Não presumir licença uniforme.

## Decisão de escopo e estado
Objetivo: IntelMediaBridge.dext funcional, não dext de teste. Esta documentação é estudo e especificação, não alegação de implementação. A interface cooperativa com a GPU já ocupada é o bloqueio arquitetural a resolver. Instalação da dext não demonstra acesso ao motor de mídia. Não publicar como estável sem evidência física. Manter esta frente separada da linha estável.
