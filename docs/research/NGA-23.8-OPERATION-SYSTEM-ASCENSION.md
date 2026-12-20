# NGA-23.8 — Operation System Ascension

## Entrega bare-metal

A branch `codex/nga23-8-operation-system-ascension` parte da Renaissance `5e22812963b7e53cef512f676e1af094d110b5e5`. A GPU Intel Xe‑LP 8086:46A3 do Acer respondeu pelo registro Metal `0x1000005fe` em Tahoe 26.7.3 (25G342). O caminho físico ainda usa WhateverXe NGA‑23, Lilu 1.7.3 e AppleIntelTGLCompat 0.8.1. A build desta operação é um candidato em espaço de usuário com consumidores reais e verificador de carregamento e execução. [Branch e código](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-8-operation-system-ascension)

| Frente | Mudança entregue | Evidência e maturidade |
|---|---|---|
| ICL → Gen12LP no PF | Reconhecedor de um contrato SIMD32 completo, incluindo instruções, coeficientes das duas metades, modificadores de agendamento, operações de memória e terminação. Recompila a operação recuperada via OpenCL C para o TGL físico. | Duas variantes genuínas compiladas pelo Xcode, traduzidas e recompiladas. Cada gravação e replay conferiu 1.026 palavras e 62 sentinelas. N5 para a operação recuperada. A ISA traduzida permanece N4 offline. |
| Tradução de pipelines | IR tipada de quatro recursos com duas saídas, offsets lógicos e bindings Metal e OpenCL independentes. A reflexão Metal confere tipo, acesso, nome e índice. | Metal runtime, Metal offline e OpenCL verificaram 514 palavras de saída, 56 sentinelas e 572 palavras de entrada preservadas por caminho. Dois layouts Metal passaram. Um mapeamento que trocava saídas do mesmo tipo foi rejeitado. N5. |
| Persistência | O backend físico grava e recarrega o executável OpenCL da operação recuperada pelo archive WEXCL. | Dois processos reabriram os executáveis. A variante diferente provocou miss no archive original. A integração preserva a persistência WEXCL da Renaissance. N6 neste consumidor. |
| Core Image e AVFoundation | Uma biblioteca de composição com contexto persistente é compartilhada pelo exportador MP4 e pela prévia AVPlayerView. A prévia faz composição via AVFoundation. | Prévia confirmou 12 quadros compostos por readback no Acer. Exportou 240 quadros por ensaio e manteve áudio e cadência da fonte de referência. N6. |
| Antirregressão | Verificador único com identidade, hashes, Core Image, AVFoundation, XePlayer Motion, RAII do archive e readbacks da GPU. | A regressão reproduziu as 303 aprovações distintas da Prometheus. Seis replays de doador passaram, incluindo os quatro obrigatórios. |

A operação preserva os 12 kernels traduzidos da Renaissance. O NootedYellow continua como referência para ISA, relocação e distinção de execução PF/VF. A ponte física entrega semântica limitada pelo layout admitido e usa o compilador já exercitado na máquina. O formato de cache é do projeto e os executáveis ficam válidos no mesmo boot. A reutilização do alvo Ice Lake pelo NootedYellow depende da sua pilha VF. O primeiro experimento bare-metal não introduz submissão arbitrária de comandos. [NootedYellow](https://github.com/umeow0716/NootedYellow) · [Intel Graphics Compiler](https://github.com/intel/intel-graphics-compiler) · [Execução de binários OpenCL](https://registry.khronos.org/OpenCL/specs/unified/refpages/man/html/clCreateProgramWithBinary.html)

## A/B no caminho de exportação

Três pares alternados, mesmo executável, conteúdo H.264 SDR de 640×360 a 30 fps, 240 quadros, filtro monocromático, preset AVFoundation e máquina. O caminho em software serve como referência. Medição de ponta a ponta, incluindo composição e exportação. O kext permaneceu igual nas duas condições. A regressão local de CPU já havia terminado, e os instantâneos térmicos antes e depois não apresentaram alertas. P95 e P99 correspondem à maior das três amostras em cada modo.

| Caminho | Mediana | P95 e P99 descritivos |
|---|---:|---:|
| Core Image Metal na Xe‑LP | 1.455 ms | 1.977 ms |
| Core Image software | 3.926 ms | 3.973 ms |

O arquivo reproduzido manteve 240 quadros, a cadência, dimensões e presença do áudio do teste. A MAE das amostras RGB decodificadas foi 0,054 em 255 nos três pares. O teste adicional recebeu HEVC Main10 SDR e entregou 240 quadros H.264 de 8 bits pelo preset. A entrada P010 da Renaissance e a reprodução híbrida seguem disponíveis no XePlayer. Não há medição de aceleração dedicada de codecs neste ensaio. [Composição via AVFoundation](https://developer.apple.com/documentation/avfoundation/avmutablevideocomposition/videocomposition%28with%3Aapplyingcifilterswithhandler%3Acompletionhandler%3A%29)

## Kernel e composição do sistema

As kexts foram compiladas em RELEASE Intel com UUIDs novos, sem mudança no código de kernel deste marco. A compilação fica disponível como evidência de desenvolvimento e não integra o pacote instalável. Nenhuma troca de EFI, de kext, de assinatura de sistema ou de driver foi necessária. O pacote se instala por cópia em espaço de usuário. O rollback consiste em encerrar os consumidores e remover suas cópias experimentais.

A correção de ownership do POSH descrita na issue 47 já estava presente na imagem Metal instalada. O controle limitado com 1.200 command buffers não reproduziu o crescimento acumulado. O companion instalado ainda chama `dladdr` em `_renderPass`. A revisão do repositório gráfico publicado não encontrou a fonte desse companion correspondente ao executável ativo e a versão assinada mais recente examinada continua sendo 0.4.6. A operação evita substituir o binário assinado do driver. O efeito sobre desempenho global do WindowServer, Safari, Mission Control e Liquid Glass permanece sem qualificação. [Issue 47](https://github.com/b00t0x/WhateverXe/issues/47) · [Issue 147](https://github.com/b00t0x/WhateverXe/issues/147) · [Proveniência dos companions](https://github.com/b00t0x/WhateverXe-Graphics/blob/main/docs/SOURCES.md)

A comparação arquitetural usa o inventário anterior de WTLIntelGfx, intel-gpu-macos-driver, IrisXe-macos-driver, reims-vgpu e WhateverXe-Patched. As fontes Intel, Mesa, Linux e XNU orientam a separação entre identidade de recursos, submissão e compilação. Os componentes abertos Intel Compute Runtime, Level Zero e Media Driver foram tratados conforme seus contratos de plataforma. O tradutor preserva os controles AIR, AIRP, CTNI e o estado privado de 216 bytes já inventariado com as contribuições anteriores. A implementação atual não atribui significados a campos desconhecidos. [Mesa ANV](https://docs.mesa3d.org/drivers/anv.html) · [Intel Compute Runtime](https://github.com/intel/compute-runtime) · [Intel Media Driver](https://github.com/intel/media-driver) · [Level Zero](https://github.com/oneapi-src/level-zero) · [LLVM](https://github.com/llvm/llvm-project) · [Linux](https://github.com/torvalds/linux) · [XNU](https://github.com/apple-oss-distributions/xnu)

## Limites e evidência

ICB nativo, `MTLBinaryArchive` nativo, execução direta da ISA Gen12LP traduzida e reconstrução semântica do estado privado de 216 bytes continuam pendentes. A primeira rodada da regressão de host obteve 296 aprovações e seis falhas de dependência com o Python do sistema. O ambiente Python com as dependências declaradas recuperou as seis e preservou controles anteriores. O conjunto final confirmou as 303 aprovações históricas por nome de job, além de seis aprovações de doadores.

A extração do pacote final passou pelo verificador no Acer. O XePlayer apresentou 303 quadros, dos quais 150 foram gerados pelo Motion em lote. Render direto/indireto, profundidade, heap, mipmaps, argumento de compute e IOSurface NV12/P010 também passaram nos controles de Ascension e Prometheus.

A revisão de código publicada passou na CI macOS 26 Intel e ARM64. O verificador exporta relatório JSON, resultados Metal/OpenCL, replays WEXCL, identidade de hardware, inventário de carregamento e readbacks de mídia. As evidências não equivalem à adoção da build pelo WindowServer. [CI da revisão final](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50663851314)
