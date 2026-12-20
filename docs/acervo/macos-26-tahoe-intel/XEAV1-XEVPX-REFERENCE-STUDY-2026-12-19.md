# XeAV1 e XeVPx — estudo de referência (2026-12-19)

Complemento de [XE-MEDIA-LAB](XE-MEDIA-LAB.md). Pesquisa documental, não implementação nem validação física no Acer.

## Fontes e evidência
- [XeAV1](https://github.com/AbyanDimas/XeAV1), MIT; [commit multi-SB e loader](https://github.com/AbyanDimas/XeAV1/commit/45dfd5f28c5a135a7e2327eb311477d20a9decf2); [coexistência WhateverXeGraphicsABI](https://github.com/AbyanDimas/XeAV1/commit/9a10a8af460df56f6df4495b061a85c1b022f924); [snapshot consultado](https://github.com/AbyanDimas/XeAV1/tree/4e5be600f264c4ff591f40fa54af1dd5771ac1cf).
- [XeVPx](https://github.com/AbyanDimas/XeVPx), MIT; README consultado, revisão não congelada.
- [Intel media-driver](https://github.com/intel/media-driver), [Lilu](https://github.com/acidanthera/Lilu), [VCN](https://github.com/wh0ami7/vcn-video-decoders), [Chromium](https://github.com/chromium/chromium), [libvpx](https://github.com/webmproject/libvpx).
- XeAV1 relata execução física em ADL-U i3-1215U 8086:46B3, Sonoma 14.8.9: AV1 8-bit 720p 1800 quadros, multi-SB/CDEF/inter; SB128/Wiener/global motion 320x240; 10-bit P010 320x180. Chrome VideoToolboxVideoDecoder e YouTube av01 60fps relatados. Limites anunciados não equivalem a resolução validada.
- XeVPx relata ADL-U Gen12 Sonoma, VP9 1440p60 sem drops, perfis 0/2 anunciados até 4096x4096; VP8 UsingHW=1 em teste standalone. Chrome usa VpxVideoDecoder para VP8 segundo autor. Não assumir que a GPU específica é 46B3 sem confirmação.
- Nenhum desses resultados foi reproduzido independentemente no Acer 46A3/Tahoe.

## Arquitetura
Os projetos usam AppleIntelTGLGraphics, propriedade GVA de IntelAccelerator e IGAccelVideoContextMedia 0x101, com saída IOSurface/CVPixelBuffer NV12/P010. Diferem do pipeline híbrido CI894 (libdav1d/libvpx + Metal 2.3): pretendem executar o decode no VDBOX, não apenas apresentar quadros pela GPU.

| Codec | Bloco | Componentes |
|---|---|---|
| AV1 Main 8/10 | AVP | Src/av1_parser, avp_hw, av1_cdf |
| VP9 P0/P2 | HCP | Src/vp9_parser, vp9_prob, hcp_hw, gva_device |
| VP8 | MFX | Src/vp8_parser, mfx_hw, gva_device |

AV1: av1C/OBU, DPB 8 slots, order hints, quantização, segmentação, CDEF, restauração, global motion, super-resolution. Sequência AVP_PIPE_MODE_SELECT, SURFACE_STATE, PIPE_BUF_ADDR_STATE, IND_OBJ_BASE_ADDR_STATE, PIC_STATE, INTER_PRED_STATE, SEGMENT_STATE, INLOOP_FILTER_STATE, TILE_CODING, BSD_OBJECT. README descreve 33 scratch slots, quatro contextos CDF de 16 KiB, adaptação, MV temporal e segment ID; batch autocontido por tile para evitar stalls VCS0. Film grain rejeitado com fallback.

VP9: vpcC v0/v1, superframes até 8, key/inter/intra_only/show_existing, estado persistente de filtros e segmentação, perfis 0/2, 420v/420f/x420/xf20. HCP_PIPE_MODE_SELECT, SURFACE_STATE, PIPE_BUF_ADDR_STATE, IND_OBJ_BASE_ADDR_STATE, VP9_SEGMENT_STATE, VP9_PIC_STATE, BSD_OBJECT; quatro contextos de probabilidade 2048 bytes, vp9InitContextBuffer/vp9DiffInitContextBuffer/Vp9ProbState::updateFrame. VP8: bool decoder RFC6386, Vp8EntropyState, multipartition, DPB LAST/GOLDEN/ALTREF; MFX_PIPE_MODE_SELECT, SURFACE_STATE, PIPE_BUF_ADDR_STATE, IND_OBJ_BASE_ADDR_STATE, BSP_BUF_BASE_ADDR_STATE, VP8_PIC_STATE, MFD_VP8_BSD_OBJECT. Confirmar disponibilidade MFX VP8 por SKU 46A3: iHD limita VP8 a TGL em tabela de referência; não inferir suporte ADL.

## Integração e pontos de incompatibilidade
Src/vt_abi.h, xe_av1_vt.cpp/xe_vpx_vt.cpp e arquivos de registro usam ABI privada VTRegisterVideoDecoderWithInfo, VTRating=500, VTIsHardwareAccelerated=true; XeVPx solicita registro suplementar vp09. Loader XeAV1Ldr/XeVPxLdr (libSystem, dlopen tardio) e Tools/mtl_dep.py/install.sh integram dependência ao bundle Metal TGL. Kext/kern_start.cpp e kern_av1_policy.hpp/kern_vpx_policy.hpp tratam admissão de bundles; upstream declara preservar AMFI e restringir escopo. Commit de coexistência indica possível conflito de propriedade do hook, não causa comprovada. XeVPx documenta -xevpxoff, -xevpxdbg, -xevpxbeta, -xevpxsandbox; não recomendar instalação ou flags sem validação.

Hipóteses em ordem de investigação: (1) ABI privada Sonoma vs Tahoe 26.7.3 25G342, CMBaseVTable, registro, seletores e contexto; (2) coexistência WhateverXeGraphicsABI e carregamento dos bundles; (3) GVA/IORegistry, PCI 46A3 vs 46B3, fuses e topologia VCS; (4) layouts, pitches, relocations, CDF/probabilidades, sincronização e firmware/energia; (5) seleção por aplicativo. Preservar AMFI e políticas de segurança; não modificar binários do sistema nesta etapa.

## Plano de engenharia
1. Congelar revisões e licenças; mapear arquivos e contratos com o backend existente, sem importar código automaticamente.
2. Reutilizar XeMediaLab para separar registro, seleção, criação de contexto, submissão, callback e integridade. Investigar -12906 histórico antes de atribuir falha ao hardware.
3. Validar GVA/contexto 0x101 e transporte autorizado na GPU alvo; usar VP9 P0 keyframe NV12 como primeiro gate, em linha com laboratório existente.
4. Progredir VP9 inter/superframe/P2 e AV1 keyframe 8-bit, inter/multi-SB, P010; VP8 somente após comprovar capacidade física.
5. Usar corpus e oracle FFmpeg/libdav1d/libvpx, hashes por plano ativo, contagem de callbacks, timestamps, erro e timeout; testar parser/batches em CI, incluindo test_vp8_parser, test_vp9_parser, test_hcp_batch e test_vt_vpx como referências.
6. Provar execução física com hardware obrigatório, atribuição 46A3, telemetria VCS correlacionada, ausência de fallback e comparação de saída. Registro ou flag hardware isolados não provam execução.
7. Testar 1080p/1440p/4K30/4K60 progressivamente, Chrome/VT, energia, frames perdidos, memória, wake e regressões H264/HEVC/Metal/HDMI. Preservar baseline CI894 híbrido e rollback.
8. Consolidar resultados N0–N7 com logs, SHA, UUID, versão do OS e evidência física; não promover hipótese a resultado.

## Estado
Pesquisa documental baseada em README, inventário e commits consultados. Auditoria linha a linha, confirmação da causa da incompatibilidade anterior e execução no Acer permanecem pendentes. Nenhuma alteração funcional, EFI, kext ou instalador foi realizada por este registro.
