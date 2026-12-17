# Intel Xe-LP · seleção e execução de decodificadores em Tahoe

O primeiro alvo é um keyframe VP9 Profile 0 com saída NV12 íntegra e execução
atribuída ao dispositivo `8086:46A3`. O XeMediaLab testa seleção, admissão,
execução e integridade com o mesmo fluxo comprimido. O ensaio não usa o
apresentador nem o caminho híbrido do XePlayer. [PR experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/113)

## Base e evidência física

O laboratório parte do head `9adfa29e3328467299a94574f0245769c96b34c1` da
CI896 e reutiliza a sonda de vídeo e o demux IVF do player. O Acer de
referência usa Tahoe 26.7.3 (25G342) e a kext CI885 RELEASE, UUID
`607C9161-003F-39C8-8A2C-248ECD2F7004`. O acervo CI894 contém 236 execuções
de reprodução, 12 linhas de transporte, 28 de Metal, 64 de VideoToolbox, 5
agregados de potência e 300 amostras brutas de potência. Na tabela VT,
`required` passou 16/16 para H.264/HEVC, com 2.520 quadros e 483.840
códigos amostrados. O seletor `builtin` passou 7/16. Por isso o laboratório
mantém hardware obrigatório com seleção padrão e com seleção integrada em
comparações separadas. [CI896](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49965508425) · [Acervo físico](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/11d37a4feaf4058ba36079b58fb61d7ac4172620/docs/acervo/macos-26-tahoe-intel/evidencias/acer-ci894)

As pontas posteriores `c8e2a599` e `6cafbf1f` tratam do alocador de
AV1/VP9 no player, da integridade e de indexação dos planos Metal. A PR 110
já tinha a solicitação suplementar em processos separados usando MP4, acoplada
à sonda Metal. O ensaio atual conserva a ideia e acrescenta carga direta por
IVF, descrição retirada do MP4, hash integral por plano, keyframe seguido de
referências, superframes e inventário tipado. A preparação Intel existente
continua a referência para uma futura rota iHD. [PR 110](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/110) · [IntelMediaBridge](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/df49661/IntelMediaBridge)

## Portabilidade do VCN Video Decoders

Referência congelada em `79432116c978fef783aa1676dfb81d0acff68d82`,
tag `v1.2.2` e versão interna dos decodificadores `0.4.1`. O projeto usa uma
fábrica privada de VideoToolbox, prepara parâmetros a partir do bitstream,
executa pelo proprietário AMD e devolve CVPixelBuffers ao VideoToolbox.
O registro global depende da infraestrutura do instalador e do carregador
descritos pelo projeto. A publicação original redireciona para o tópico
`1xqsdej`, cujo corpo ficou indisponível na consulta HTTP, enquanto o código e
a discussão técnica da issue estavam acessíveis. [Código e licença MIT](https://github.com/wh0ami7/vcn-video-decoders/tree/79432116c978fef783aa1676dfb81d0acff68d82) · [Publicação](https://www.reddit.com/r/hackintosh/comments/1xqsdej/enable_hardware_av1vp9_decoding_on_rx_6000_gpus/) · [Issue #5](https://github.com/wh0ami7/vcn-video-decoders/issues/5)

| Responsabilidade | Referência original | Aplicação Intel |
| --- | --- | --- |
| Registro, FourCC e classificação | `vtvp9/Info.plist`, `vtav1/Info.plist`; `CMClassImplementations`, `CMMatchingInfo`, `CMFactoryFunction` | Inventariar registros existentes. Usar registro suplementar público por processo no cliente. A classificação 400 é uma observação da referência. |
| Ciclo VideoToolbox | `VP9VCNDecoder.c` e `AV1VCNDecoder.c`: `start_session`, `dec_decode_frame`, `on_output`, `dec_finish_delayed_frames`, `base_invalidate`, `decode_status` | Reutilizar o desenho de etapas e callbacks. A sonda usa a API pública do cliente, enquanto a fábrica AMD depende de interfaces privadas. Ligação às APIs de extensão pública depende de executor e autorização próprios. |
| Cabeçalho e referências VP9 | `vcnvp9/vp9parse.c`: `parse_header`, `vp9_parse_frame_header`, `vp9_parse_chunk`, estado de segmentação e validação de tiles | O parser de sintaxe é portável sob MIT. O IntelMediaCore existente prepara inclusive o cabeçalho comprimido e as probabilidades no layout iHD. O VCN é uma referência diferencial para rollback, keyframe e superframe. |
| AV1 | `vcnav1/av1parse.c`: `parse_sequence_header`, `parse_obus`, `av1_parse_temporal_unit`, `av1_parse_config_obus`, `tile_group`, `set_frame_refs` | Sintaxe, ordem das operações e metadados podem informar testes portáveis. CDF, buffers temporais, film grain e superfície de referência exigem execução e estado Intel reais. |
| Cor, fila e saída | `vcncommon/vcncolor.h`, `vtcolor.h`, `vtattach.h`, `vtglobal.h`; `copy_vpcC` e `on_output` | Separar configuração do contêiner, metadados do fluxo e formato de saída. Validar códigos ativos NV12/P010 por plano; a partilha de IOSurface entre processos é um contrato diferente. |
| Antes e depois do repouso | `vcncommon/vcndriver.c`, `vcnsession.c`: `vcn_sleep_mark`, `vcn_session_drop_later`, `vcn_teardown` | O princípio de invalidar referências e voltar por keyframe é portável. O ciclo de energia, a geração do contexto e a retenção após timeout pertencem ao driver Intel ativo. |
| Execução física | `avd.h`, `vcndriver.c`, `vcnsession.c`, `vcnav1/vcnav1.c`, `vcnvp9/vcnvp9.c`, `vp9msg.h` e suas tabelas | O AV1 usa trabalhos via AMDRadeonVADriver2. VP9 monta mensagens VCN com layout de Mesa. Os pontos de criação de contexto, alocação, envio e consulta têm equivalentes conceituais no MOS/iHD. Mensagens, seletores, pitches, filas e firmware são específicos da AMD. |
| Testes e integração | `tests/{vp9state,av1state,sessiontest,plugintest,waittest}.c`, `tools/diag`, `webtest`, `vcnresolve`, `vcnvtkext`, `installer` | Portar estratégias de testes e comparar quadros. O workaround do Resolve refere-se à escolha do aplicativo, e o carregador/instalador AMD está fora do caminho do XeMediaLab. |
| Módulos adjacentes | `vcnlegacy`, `vcnmpeg2`, `vcnmpeg4`, `vcnvc1`, `vcnjpeg`, `vcnjpegkext`, `vcnencodefix` | Confirmam que blocos, admissão e testes são específicos por codec. Não fazem parte da execução VP9/AV1/VP8 da Xe-LP. |

O projeto VCN usa MIT e preserva o aviso MIT da tabela AMD originária de Mesa.
O laboratório reutiliza código deste repositório e implementa o corpus e a
comparação com APIs públicas, sem importar código do VCN ou blobs proprietários.
[Mapa anterior do IntelMediaBridge](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/df49661/IntelMediaBridge/Documentation/VCN-REFERENCE-STUDY.md) · [Módulos VCN](https://github.com/wh0ami7/vcn-video-decoders/tree/79432116c978fef783aa1676dfb81d0acff68d82)

## AppleGVAVPXDecoder e IOGVAXDecode

A issue #5 fornece log do componente `AppleGVAVPXDecoder` em 26.7.3,
com UHD 630 e RX 6800 XT. O log mostra configuração VP9 de 8 bits e
`Decoded: 1` com AppleGVA. Os autores vinculam a elegibilidade a
`IOGVAXDecode` quando a iGPU está ativa e indicam Kaby Lake/Coffee Lake
(UHD 630 observada) e Ice Lake como famílias relevantes. A inspeção dos
autores cobre a ordenação no Tahoe 26.7.x e no Sequoia 15.8.2. O log
histórico de Macs Intel de 2017 e do Ventura apoia a existência de uma rota
AppleGVA para VP9, com falhas diferentes. Uma lista exaustiva de versões,
o ABI por família e a aceitação do Profile 2 pelo componente da Apple
permanecem em aberto. O sucesso do Profile 2 no componente AMD não responde
a essa pergunta. [Log UHD 630](https://github.com/wh0ami7/vcn-video-decoders/issues/5#issuecomment-7081763178) · [Notas de seleção](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/README.md#decoders-034) · [FFmpeg #9599](https://trac.ffmpeg.org/ticket/9599)

A função observada de `IOGVAXDecode` é servir de pista de elegibilidade,
segundo a referência. O tipo, os bytes, o significado detalhado e o serviço
publicador precisam de uma amostra física, de preferência também de uma
iGPU reconhecida. O acervo disponível do Acer não registra a propriedade.
A busca nos caminhos WhateverXe/AppleIntelTGLCompat das branches analisadas
não encontrou publicação explícita de `IOGVAXDecode`. O laboratório percorre
o plano IOService, registra classe, caminho, ID e tipo CF observado e procura
plists de candidatos. Um bundle em cache ou um serviço privado pode não
aparecer na listagem de arquivos. A presença do bundle ou do valor CF por si
só resolve somente presença. [Probe de inventário](../../../tools/xe-media-lab/ProbeSupport.swift)

### Matriz de seleção e falhas

| Observação com formato e política idênticos | Estado conhecido | Experimento seguinte |
| --- | --- | --- |
| AVAssetReader rejeita WebM/MKV ou não oferece uma amostra | Contêiner ou demux | Repetir carga comprimida igual via IVF configurado. |
| `off=-12906`, `request=0`, mesmo arquivo e seletor | Registro participa da elegibilidade no sistema medido | Enviar keyframe, validar callback, hardware e planos. |
| `off=-12906`, `request=-12906` | Nenhum candidato admitido pelo VideoToolbox nessa combinação | Cruzar `vpcC`, seletor e a presença do componente/propriedade em IORegistry e logs. Presença e inelegibilidade seguem distinguíveis. |
| Cria só no seletor padrão | Restrição de GPU afeta o resultado observado | Identificar o dispositivo selecionado; `builtin=0` na especificação exclui GPUs removíveis. |
| Log identifica o componente e há `-12907` ou erro de criação de contexto | Candidato alcançado, inicialização falhou | Comparar o mesmo teste numa iGPU reconhecida e no Acer. A tabela não identifica qual contexto faltou. |
| Criação OK, envio ou callback falha | Execução iniciada até a última etapa efetivamente observada | Separar keyframe, primeiro pacote interdependente, sequência de referência e superframe. |
| Callback 1 OK e o próximo envio, `finish` ou `wait` trava | Primeiro quadro observável, problema no caminho de sequência/drenagem | Cruzar interframe simples, alt-ref agrupado e modo assíncrono. A etapa indica onde observar, sem provar a causa de sincronização. |
| Callback válido, hardware obrigatório e Y/U/V exatos | Candidato forte a quadro físico | Cruzar ID da sessão e do acelerador alvo, UUID carregado, e telemetria correlacionada no driver proprietário. |
| Um perfil passa e o outro falha | Admissão dependente de perfil, profundidade ou formato de saída nas condições ensaiadas | Repetir com descrição correta e comparar NV12/P010 no mesmo sistema. |

No VCN, `VTRating=400` está em `CMMatchingInfo` de `vtvp9`.
Os mantenedores inspecionaram preferência de GPU, flag interna da Apple,
rating e flag de hardware na ordenação. Relatam empate entre candidatos
com codec, hardware e versão iguais e reproduziram a mudança de ordem com
componentes de teste. O relatório histórico da issue observa outro caso
quando uma preferência AMD foi usada: o componente Apple chegou a falhar
ao criar contexto e o VP9VCNDecoder assumiu depois. A existência de um
candidato AMD naquele sistema distingue esse caso da iGPU isolada do Acer.
[Info.plist AMD](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/vtvp9/Info.plist) · [Log de troca de candidato](https://github.com/wh0ami7/vcn-video-decoders/issues/5#issuecomment-7084270811)

O `-12906` histórico do Acer é na seleção/criação; não existe callback
naquela sessão. A primeira explicação testável para VP9 vem do caminho
documentado pelo VCN em 15.8.2: registro suplementar omitido, ausência da
habilitação por processo e rejeição antes da seleção. A PR 110 já cobre
uma versão do teste. A inferência precisa ser ligada à execução exata que
produziu o erro. Para AV1 a referência não identificou a mesma barreira;
`av1C` e disponibilidade do decoder precisam de controles próprios.
[Checagem de suporte no VCN](https://github.com/wh0ami7/vcn-video-decoders/blob/79432116c978fef783aa1676dfb81d0acff68d82/README.md#checking-support)

O ticket FFmpeg #9599 iniciou com VP9 P0 decodificando um quadro num
iMac18,3. Depois, a eGPU produziu `-12907` e um erro AppleGVA na
criação do contexto. Desconectada a eGPU, o congelamento retornou. A
instrumentação observa o segundo envio retornando zero e a espera sem
retorno. Há relato de que `vp9_superframe` foi desfeito por
`vp9_superframe_split` no caminho FFmpeg, um patch de decoder separado e
discussão de custo para fallback e metadados. Chromium agrega cargas
ocultas e visíveis antes da entrega ao VT. Um Vetor alt-ref do laboratório
exerce o pacote agrupado e a divisão usando os mesmos quadros codificados.
O gerador verifica as marcas de exibição, o índice do superframe e os
dez quadros de saída do oracle FFmpeg nos dois casos. A sonda conta
submissões ocultas e callbacks de saída separadamente.
[Contexto e eGPU](https://trac.ffmpeg.org/ticket/9599#comment:13) · [Instrumentação](https://trac.ffmpeg.org/ticket/9599#comment:18) · [Agrupamento e discussão](https://trac.ffmpeg.org/ticket/9599#comment:27) · [Chromium](https://github.com/chromium/chromium/blob/56f7018e992fb7aab670b926531143a2b1c347ab/media/gpu/mac/video_toolbox_vp9_accelerator.cc#L212)

O FFmpeg prepara `vpcC`/`av1C` e chama o registro suplementar antes da
sessão. WebKit diferencia seu fallback WebRTC da disponibilidade de
hardware no processo e usa registro suplementar para VP9. No laboratório
o `vpcC` vem do box do próprio MP4 e o VP9 bruto não precisa carregar esse
box dentro dos frames. Para AV1, a sequência está no fluxo OBU e a
descrição configurada usa `av1C` produzido pelo muxer. Alguns muxers
reintroduzem ou retiram o OBU vazio de delimitação temporal. O gerador
normaliza esse OBU no IVF e exige hashes idênticos após o remux. A variante
IVF sem sidecar investiga carregamento a partir do bitstream; o MP4 válido
continua carregando sua descrição. [FFmpeg](https://github.com/FFmpeg/FFmpeg/blob/f2cd33c9248fd5a25ba5b5d3e29d899d0df02b3b/libavcodec/videotoolbox.c#L878) · [WebKit](https://github.com/WebKit/WebKit/blob/5b58eb1d1f67f49471efb9dc905f26d6436eb854/Source/WebCore/platform/graphics/cocoa/VP9UtilitiesCocoa.mm#L175) · [VP9 ISO BMFF](https://www.webmproject.org/vp9/mp4/) · [AV1 ISO BMFF](https://aomediacodec.github.io/av1-isobmff/)

## Fronteira do backend Intel

Em iHD `418be48c843974534c5145c953ac94f1267db3fa`,
`media_sysinfo_g12.cpp` registra `46A3` com `adlpGt2Info` e
`InitTglMediaSysInfo`. `media_interfaces_g12_adlp.cpp` registra
`MhwInterfacesG12Tgllp` e `CodechalInterfacesG12Tgllp` para Alder Lake-P.
`InitAdlpMediaSku` herda TGL e declara AV1 LST e submissão GuC na pilha
Linux; `InitAdlpMediaWa` contém o workaround de adaptação de
probabilidades VP9 intra depois de keyframe. A tabela iHD aponta VP9 8/10
bits e AV1 Main 8/10 para a família, com restrições de build para AV1.
A nota TGLx restringe VP8 a Tiger Lake. Aplicar esses dados ao Acer
identifica uma hipótese de hardware por SKU e os pontos do código; a
enumeração e execução na máquina seguem como ensaios separados.
[PCI ID](https://github.com/intel/media-driver/blob/418be48c843974534c5145c953ac94f1267db3fa/media_driver/linux/gen12/ddi/media_sysinfo_g12.cpp#L430) · [Fábricas](https://github.com/intel/media-driver/blob/418be48c843974534c5145c953ac94f1267db3fa/media_driver/media_interface/media_interfaces_m12_adlp/media_interfaces_g12_adlp.cpp) · [SKU/WA](https://github.com/intel/media-driver/blob/418be48c843974534c5145c953ac94f1267db3fa/media_driver/linux/gen12/ddi/media_sku_wa_g12.cpp#L588) · [Tabela iHD](https://github.com/intel/media-driver/blob/418be48c843974534c5145c953ac94f1267db3fa/README.md#decodingencoding-features)

| Codec ou operação | Caminho Intel de referência | Dono no macOS avaliado |
| --- | --- | --- |
| VP9 P0 e P2 | `CodechalDecodeVp9G12`, `mhw_vdbox_hcp_g12_X`, probabilidades, segmentação, buffers de referência e status | AppleGVAVPXDecoder, se elegível e capaz de abrir contexto. A rota iHD própria precisa de executor do proprietário. |
| AV1 Main 8/10 | `Av1PipelineG12`, `Av1DecodePicPktG12`, `Av1DecodeTilePktG12`, `mhw_vdbox_avp_g12_X`, CDF, tiles e film grain | Nenhum caminho de execução AV1 Intel demonstrado via AppleGVA. As dependências de film grain da implementação iHD devem ser contabilizadas por build. |
| VP8 | `CodechalDecodeVp8G12`, `mhw_vdbox_mfx_g12_X`, admissão de perfil por SKU | Validar `VAProfileVP8Version0_3/VAEntrypointVLD` e um quadro no Acer em Linux antes de portar. |
| Motores e IRQ | VCS são instâncias de execução do decode, VECS é exposição do motor de processamento VEBOX. HCP, AVP e MFX são caminhos de comandos no VDBOX. A enumeração respeita fuses e instâncias; o índice 2 não é contagem de engines. | A branch contém roteamento condicionado por fuses para `VCS2` e recuperação de IRQ. O acervo de H.264/HEVC prova saída reportada por hardware, mas não enumera por si só as instâncias, HuC/GuC ou uso de HCP/AVP em cada submissão. |
| Recursos e sincronização | VA-API fala com iHD, MOS traduz recursos e comandos, GMM descreve tiling/CCS, DRM/i915 ou xe possui contexto, VM, buffers GEM, bind, execução, fences, reset e energia. | AppleIntelTGLGraphics e AppleIntelTGLGraphicsFramebuffer possuem partes da pilha, IOAccelerator/IOKit expõem serviços e AppleGVA/VT negociam decode. Nenhum endpoint autorizado equivalente ao conjunto de submissão/importação do MOS foi identificado nas rotas auditadas do WhateverXe. |

[i915](https://github.com/torvalds/linux/blob/db76e4b3b62c3466ba829ce49da26324be6ae1f2/drivers/gpu/drm/i915/gt/intel_engine_cs.c) · [xe](https://github.com/torvalds/linux/blob/db76e4b3b62c3466ba829ce49da26324be6ae1f2/drivers/gpu/drm/xe/xe_hw_engine.c) · [HuC](https://github.com/torvalds/linux/blob/db76e4b3b62c3466ba829ce49da26324be6ae1f2/drivers/gpu/drm/i915/gt/uc/intel_huc.c) · [Backend cooperativo existente](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/df49661/IntelMediaBridge/Documentation/COOPERATIVE-BACKEND.md)

A referência Linux executável força VA-API e `hwdownload` sobre um nó
DRM verificado. LibVA fornece o contrato de configuração e render, libva-utils
observa perfis por `vainfo`, GmmLib descreve recursos e oneVPL fornece
uma API de mídia acima do runtime. Compute Runtime e IGC atendem filas
de computação e compilação, respectivamente; a vizinhança com a GPU não
lhes dá o contrato de decodificação fixa do VDBOX no macOS.
[libva](https://github.com/intel/libva/blob/20c92c8a306e9a72bc2985ee81f95447f4a1416e/va/va.h) · [libva-utils](https://github.com/intel/libva-utils/blob/6a47d74228b470bfff0dc2b7c2d16a4b5d563b9b/vainfo/vainfo.c) · [GmmLib](https://github.com/intel/gmmlib/blob/8f4b151ac3b212958d780e609d42c750605aa372/Source/GmmLib/inc/External/Common/GmmResourceInfo.h) · [oneVPL](https://github.com/intel/libvpl/blob/ec718e8ede859f16d29c3cdeba3a3025031bc83d/api/vpl/mfxvideo.h) · [Compute Runtime](https://github.com/intel/compute-runtime/blob/610b3ee892737e81d2c9171978dd734486c92232/README.md) · [IGC](https://github.com/intel/intel-graphics-compiler/blob/49543470a352f490d9ea3bd68834f4d5a8efef81/README.md)

A versão `0.3.1` do IntelMediaBridge já tem preparação VP9 P0/P2 e
AV1 Main 8/10, alocação CPU, HAL e uma rota NativeVideoToolbox P0 restrita.
Preparação e cálculos de memória são reutilizáveis. O próximo degrau de
um backend Intel é o contrato legítimo de contexto/submissão/fence do
driver proprietário. MediaExtension pode consumir um backend por sua API
de fábrica e de alocação de pixel buffers, com entitlement, perfil de
provisionamento e opt-in da aplicação. Um DEXT não herda a posse da iGPU
nem a permissão de acesso no sandbox da extensão. [Estado do IntelMediaBridge](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/df49661/IntelMediaBridge/Documentation/LIMITATIONS.md) · [MediaExtension](https://developer.apple.com/documentation/mediaextension) · [DriverKit](https://developer.apple.com/documentation/pcidriverkit/iopcidevice/open)

`-disablegfxfirmware` aciona também caminhos condicionais da WhateverXe,
incluindo opções de recuperação e a infraestrutura de IRQ. Seu efeito
não se limita a um indicador de carregamento de GuC ou HuC. Primeiro
colecionar a configuração atualmente funcional. Somente se o comparativo
mostrar um contexto selecionado que falha acompanhado de evidência de
firmware, preparar ensaio manual com boot recuperável, kext UUID idêntico,
mesma versão, mesmos controles H.264/HEVC e apenas a variável de boot em
questão. Identificar VCS0/VCS2/VECS separadamente pela enumeração do owner
e por execução correlacionada. [Rotas atuais](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/9adfa29e3328467299a94574f0245769c96b34c1/WhateverXe/kern_xe.cpp#L13237)

## Ensaios descartados e controle do código Intel reutilizável

- O primeiro build Swift expôs que `IOObjectConformsTo` devolve
  `boolean_t`, e o SDK Intel verificou o argumento Swift de
  `VTDecompressionSessionCanAcceptFormatDescription`. Ambas as exigências
  entraram na sonda. [Primeira CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50101892935) · [Validação do SDK](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50103859475)
- A VM devolveu as dez imagens de controle H.264 com planos exatos sob
  política software e propriedade de hardware indisponível. A primeira
  asserção confundia pixel correto com decodificador identificado. Os
  resultados agora preservam o estado da propriedade e o resultado de
  conformidade. [Primeiro replay de VM](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50102412341)
- A primeira geração de VP9 em dois passes no FFmpeg 6 da CI deixou as
  estatísticas sem o marcador EOS. O gerador agora deixa a entrada chegar
  ao EOF e valida que o segundo passe forma o superframe. Localmente,
  dois superframes formaram doze unidades codificadas para dez quadros de
  saída. A variante dividida produziu os mesmos pixels que a agrupada no
  decoder independente. [Primeiro ensaio VP9 alt-ref](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50103586559)
- O IntelMediaBridge `df49661` compilou em Linux com GCC 14.2 e passou
  12/12 testes em RELEASE e 12/12 em DEBUG com ASan/UBSan
  (`detect_leaks=0`). Seu executável preparou sintaxe e tiles dos cinco
  IVF do laboratório, com 10 cabeçalhos em cada fluxo simples e 12 no VP9
  alt-ref, sem referências sintáticas pendentes. VP8 devolveu
  `unsupported_ivf_codec`. Esse teste valida a reutilização da preparação
  existente e produz zero quadros decodificados. [IntelMediaBridge](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/df49661/IntelMediaBridge)

## Aceitação e próxima medição

| Codec | Situação física anterior | Resultado já produzido | Camada bloqueadora e próximo ensaio |
| --- | --- | --- | --- |
| VP9 P0/P2 | Híbrido; `-12906` na criação relatada | Nível 3 para a infraestrutura experimental: IVF/MP4 com configuração idêntica, sequência e superframes, registro isolado, hashes por plano | Seleção no Acer ainda por medir com controles. Executar `VP9` no Acer e comparar ao menos com Mac Coffee Lake ou Ice Lake. Se houver quadro exato obrigatório, correlacionar o hardware e testar referência/drenagem. |
| AV1 Main 8/10 | Híbrido; `-12906` na criação relatada | Nível 3 para a infraestrutura experimental: IVF com sequence header, `av1C` do MP4 e referência dav1d | Demonstrar candidato no macOS e execução da rota Intel. Executar `AV1` no Acer e o mesmo corpus no iHD de uma sessão Linux local. |
| VP8 | Suporte ausente na enumeração histórica | Nível 0 para capacidade física do codec. Controle executável e referência FFmpeg disponíveis | TGL somente na nota iHD. Executar `VP8` e consultar `vainfo` no mesmo PCI em Linux; tentar o mesmo keyframe via iHD quando VLD estiver disponível. |

No pacote use `DISCOVERY` para inventário, `VP9` para o primeiro marco e
`FULL` para a matriz desta rodada. Cada variante registra política,
capacidade anunciada, formato, criação, chamadas, callback, espera e
hashes completos. Compare primeiro 1 e 10 quadros. Caso a rota física
passe, aumentar para 100 e 300 com referências e depois elevar resolução
e cadência por etapa. O corpus inicial tem 96×64, sem áudio, sem
apresentação e com comparação de todos os códigos visíveis. O modelo
de VM serve para controle de compilação, amostra e API. Render node
ausente no Linux de CI e falta de acesso a uma sessão no Acer mantêm a
qualificação física pendente. [Instruções do laboratório](../../../tools/xe-media-lab/README.md)
