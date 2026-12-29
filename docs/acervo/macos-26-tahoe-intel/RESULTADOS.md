# Resultados consolidados
## Ambiente
Primeira execução: Tahoe 26.6.1 (25G76), x86_64, Intel i7-8700B reportado, Xcode 26.6 (17F113), Macmini6,2 reportado em VM; Apple Paravirtualized Graphics Device 64 MB, display 1920x1080 30 Hz em testes posteriores. Builds/versões podem variar entre imagens: consultar JSON por execução. WindowServer presente.
## Metadados e topologia
Run 5: 17 bundles catalogados: AppleGFXHDA 550.1; AppleGraphicsControl 8.1.12; AGPM 137; AppleIntelCFLGraphicsFramebuffer, AppleIntelICLGraphics, AppleIntelICLLPGraphicsFramebuffer, AppleIntelKBLGraphics e AppleIntelKBLGraphicsFramebuffer 24.0.5; AppleParavirtGPU, AppleParavirtGPUIOGPUFamily e AppleParavirtIOSurface 15.0.0; IOAcceleratorFamily2 487.4.4; IOAudio2Family 1.0; IOAudioFamily 740.1; IOGraphicsFamily 600; IOReportFamily 47; IOSurface 393.5.11. Metadados/dependências não comprovam execução de driver Intel.
Topologia observada: AppleParavirtFramebuffer -> AppleMCCSControlModule, AppleUpstreamUserClientDriver, AGPM, IODisplayConnect -> AppleDisplay, IOFramebufferUserClient e IOFramebufferSharedUserClient. AppleParavirtAccelerator -> AppleParavirt2DContext, IOAccelDisplayPipeUserClient2, IOAccelDevice2, AppleParavirtSharedUserClient, AppleParavirtCommandQueue. IOSurfaceRoot -> IOSurfaceRootUserClient. IOReportHub presente.
## Metal
MSL 2.0–2.4, 3.0–3.2 e 4.0: 9/9 compilação/link offline (run 4/5); 9/9 runtime simples de compute e readback (run 3/5). Common1/2 true; Common3, Mac2, Metal3 e Metal4 false. MSL 4 não equivale à API nativa Metal 4; fila convencional. Não comprova Xe-LP.
## Memória, renderização e CoreVideo
Run 5: shared buffers 4 KiB/64 KiB/1 MiB íntegros, tempos CPU 4.349/1.927/7.565 ms, GPU 2.455/1.226/3.750 ms; amostra única, não benchmark. Textura IOSurface criada. Functional: BGRA e RGBA convencionais retornam zeros via getBytes; IOSurface direto correto, stride 256; CVMetalTextureCache mapeou BGRA e NV12 dois planos; eventos sequenciais entre duas filas passaram. Regression: sete casos de renderização staged passaram, incluindo textura 1080x1080, dimensões 67x67 e storage private/shared. Leitura direta convencional permanece zero; staging e IOSurface corretos. Não é prova de defeito do scanout. CoreVideo mapeamento não prova processamento GPU.
## Imagem e cores
CoreGraphics: RGB 3 componentes, conversão sRGB→P3 observada, cinza preservado. CoreImage CPU e Metal context 1080p/4K, HEIC roundtrip com dimensões corretas; fidelidade visual e performance não qualificadas. Referência matemática 6 bits=64 níveis, 8 bits=256, sem medição de painel. Maçã vermelha: hipóteses de formato/stride, LUT/gamma, transição de modos, scanout/tiling; nenhuma confirmada no Acer.
## Mídia e DRM
VTIsHardwareDecodeSupported H264/HEVC/VP9/AV1 false na VM; sessão encoder obrigatório H264/HEVC falhou -12908. Chrome run 5 EME secure context: Widevine e ClearKey configuração aceita, com.apple.fps rejeitada. AVFoundation FairPlay sessão criada; não houve licenças/reprodução. Safari WebDriver timeout na conexão RWIApplication. WKWebView EME e WebKitMediaKeys disponíveis, seis consultas timeout; H264/HEVC/AAC probably e HLS maybe para mídia clara. Não há confirmação de reprodução protegida/HDCP, nem bypass.
## WebKit
Canvas 2D pixels corretos; WebGL 1/2 erro 37442 CONTEXT_LOST_WEBGL, não conclui causa física.
## HDMI/energia
CoreAudio apenas Null Audio Device virtual, 44.1 kHz, 2 canais, 1 stream entrada/saída, sem transporte HDMI/DP. AppleGFXHDA presente não comprova áudio HDMI. Run 5 reportou 4 cores/threads, 14 GiB memória, 3.19 GHz; pmset sem sleep/display sleep em AC; telemetria física CPU/GPU indisponível. Logs de eventos não identificaram causa de desligamento; sem reboot físico.

## [Acer físico · kit CI894 sobre kext CI885 · 16/12/2026](evidencias/acer-ci894/README.md)

CPU total caiu 13,72% no transporte integrado, com 219 pulos contra 195. A leitura indexada NV12 divergiu no Acer. H.264 e HEVC passaram em 16/16 sessões com hardware obrigatório.

## [Acer físico · XeGfx Managed R2 · 29/12/2026](evidencias/acer-xegfx-46a3/RESULTADOS.md)

A R2 corrigiu a textura dinâmica de 1180 × 1180 na bancada. No WindowServer, o recurso ficou estático em 22 verificações. A janela de ensaio apresentou 11 de 12 pares A/B idênticos e diferença máxima de um nível RGB no outro par. Nas aberturas dos Ajustes, a R2 registrou 48,07 flips/s entre controles de 49,28 e 46,67. Sem ganho consistente. ACI restaurado. Suspensão completa sem validação.
