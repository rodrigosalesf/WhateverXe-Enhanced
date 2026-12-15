# Compatibilidade técnica — WhateverXe-Enhanced 0.9.0-RC1

## Conclusão e alcance

A integração mantém os contratos de fonte necessários para usar **WhateverXe Graphics 0.4.6 e AppleIntelTGLCompat 0.8.1** com a instalação CI829 existente. O diretório de Compat e os contratos de ativação, seleção de dispositivos e probe permanecem compatíveis; esta atualização não exige reconstruir ou reinstalar o pacote Graphics. A avaliação normal substitui somente `WhateverXe.kext`, preservando os boot-args já usados, EFI/OpenCore, AppleIntelTGLCompat, extensões de áudio e proteções do sistema, conforme o aviso RC1 de [README.md](../../README.md), [README_ja.md](../../README_ja.md) e o [procedimento de instalação e rollback](INSTALL-ROLLBACK.md).

Essa conclusão é de **compatibilidade de contratos e integração de fonte**. O carregamento dos componentes, a execução da GPU e a qualidade visual no Acer de referência ainda precisam da validação física correspondente. O número interno do bundle `0.9.0` não distingue sozinho o RC1 de outra compilação.

| Referência | Identidade e uso nesta revisão |
| --- | --- |
| Baseline Enhanced | CI829, `964ef8aa7017d3be99557d0f02ef5356c80413d6`; [evidência preservada](BASELINE-CI829.md). |
| Upstream integrado | WhateverXe 0.9.0, `6a928354b034fa6f43eafba795d0293a6d8ea37c`; [auditoria de integração](UPSTREAM-AUDIT.md). |
| Candidata inicialmente auditada | `00a60f2669fcd6027dc4ecfba3bf62e1e92879f3`, [PR #98](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98), [CI831](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130469). A revisão encontrou depois a correção de escopo de `-wex-no-edp` descrita abaixo. Resultados desse SHA anterior não qualificam automaticamente a fonte corrigida. |
| Fonte qualificada pelas CI843/CI844 | `dc5825b6af74cbba98bd9956e4feedb929987208`; [CI843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044) e [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153) concluídas com sucesso. Seus artefatos e resultados continuam vinculados a esse SHA. |
| Avanço posterior preservado | `ce93817a1cebeaf2edb623c8df6b4c81efffa454`, com [correções da revisão](REVIEW-CORRECTIONS.md). Oito corpos de função E6, dezesseis arquivos selecionados e a árvore Compat seguem idênticos à CI829. A igualdade desses trechos não transfere aprovação para a produção ou testes alterados. |
| Fonte da entrega RC1 | `77e94e9217e7854c480b68229769d369e4f6367b`: [CI853](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650140) e [CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586) concluídas com sucesso. A CI854 aprova CPU/builds DEBUG/RELEASE e os 13 replays de display mais 1 de media selecionados; seus pacotes foram auditados. Oito corpos E6, dezesseis arquivos selecionados e a árvore Compat são idênticos à CI829; [recibo de fonte e resultados E6](e6-review.json). A execução física permanece não testada. |
| Identidade da entrega consolidada | [Relatório final](FINAL-REPORT.md), [matriz de testes](TEST-MATRIX.md) e [auditoria dos artefatos](ARTIFACTS.md). Uma correção de produção posterior exige compilação e testes próprios; o resultado da CI844 não é transferido automaticamente. |
| Graphics 0.4.6 usado nos replays | Commit público fixado `85767abfcebaa200b4fee22a1a198d08c9bdb1b0`, registrado no [workflow](../../.github/workflows/ci.yml) e confirmado pela referência remota da tag `v0.4.6` da [release oficial](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6). |
| Fonte do Compat fornecido pelo Graphics | `5e3005d4635503f96d5569fec99eb0a451fa3d12`, confirmada por [SOURCES.md](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/SOURCES.md) e pelo [provenance remoto fixado](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/payload-provenance.json). |

Na versão inicial deste documento, a execução oficial da correção de `-wex-no-edp` estava pendente. Os resultados de `dc5825b6` e agora da CI854 em `77e94e9` a confirmam, incluindo o teste de admissão e suas contraprovas. A candidata entregue é identificada separadamente pelos links acima; o estado de um workflow anterior não substitui a validação de uma correção posterior.

## 1. AppleIntelTGLCompat e contratos ABI

O objeto Git de toda a árvore `AppleIntelTGLCompat` é **`75d88516e1b03fd8ad63e4c322b67549c55b77f6`** nos quatro pontos da comparação original: CI829, upstream 0.9.0, candidata `00a60f…` e fonte do provider `5e3005d…`. A consolidação repetiu a comparação contra `dc5825b6`, `ce93817a1` e a fonte atual `77e94e92` e confirmou o mesmo objeto. Os três arquivos do diretório são idênticos byte a byte. As correções posteriores de painel e TC não alteram esses arquivos.

| Contrato | Estado preservado e consequência |
| --- | --- |
| Identidade e versão do provider | `org.b00t0x.AppleIntelTGLCompat`, bundle `0.8.1`, `OSBundleCompatibleVersion=0.5.0`. A versão de release e o piso de compatibilidade têm funções distintas. O texto `revision 0.5.0` do start não significa que o pacote tenha voltado à release 0.5.0. |
| Ativação do WEX | Propriedade de runtime `WhateverXeGraphicsABI`, valor `uint32_t` igual a `1`. Somente o callback de plugin aceito pelo Lilu publica o token. Compat rejeita token ausente, tamanho inválido ou valor incompatível. |
| Relação EFI/AuxKC | Compat não adquire uma dependência estática em `org.b00t0x.WhateverXe`, que pertence à EFI. A ativação é verificada em runtime; isso preserva a construção do AuxKC com os componentes do Graphics. |
| Probe compartilhado | `ProbeABI=3`, `ProbeCapabilityABI=1`, tamanho de `ProbeConfig`, identidade física/efetiva e máscaras de conectores preservados. A capability opcional de DP Alt Mode exige resposta compatível do provider. Ausência de capability não autoriza essa nova rota. |
| Vínculo com o proprietário | `xelpConfigureDisplay` verifica dispositivo, perfil, controller, manager, plataforma e mapeamento. O vínculo publicado permanece imutável até reboot e retém os objetos necessários. O export legado `xelpConfigurePortProbe` ABI 1 permanece disponível. |
| Política de argumentos | Compat não interpreta os boot-args do plugin. A seleção e as admissões pertencem aos chamadores WEX e ao vínculo físico verificado. |

Fontes: [ativação compartilhada](../../WhateverXe/kern_graphics_activation.hpp), [pluginStart](../../WhateverXe/kern_start.cpp), [provider Compat](../../AppleIntelTGLCompat/AppleIntelTGLCompat.cpp), [Profile/ProbeConfig](../../WhateverXe/kern_xelp_platform.hpp), [geração do bundle](../../tools/build.py), [verificação de versões e exports](../../tools/check_compat_version.py) e [contrato de boot-args](../../tests/boot_arguments.py).

`kern_xelp_platform.hpp` é idêntico à CI829. Sua diferença em relação ao upstream e à fonte do provider é apenas o helper diagnóstico Enhanced `identityStatus`; não muda os campos de `Profile`, `ProbeConfig`, números de ABI ou seleção do backend. Os seletores compartilhados de OS, dispositivos e probe também foram comparados. O seletor de OS reconhece as famílias admitidas do Darwin; os mínimos de versão do produto pertencem ao instalador. Reconhecer uma família de OS não dispensa a verificação de instruções em cada adaptação nem garante futuras atualizações do macOS. [Fonte do seletor](../../WhateverXe/kern_xelp_os.hpp).

### Identidades de fonte verificadas

Os hashes abaixo são SHA-256 de arquivos de fonte, não hashes do executável assinado distribuído pelo Graphics. A identidade RC1 nesta consolidação é `77e94e9217e7854c480b68229769d369e4f6367b`.

| Arquivo | SHA-256 | Comparação |
| --- | --- | --- |
| `AppleIntelTGLCompat/AppleIntelTGLCompat.cpp` | `0f69f076dbec952b0f997b4f9dd0f110de9397519a8241801cc8614d9834a354` | CI829 = upstream = RC1 = fonte do provider |
| `AppleIntelTGLCompat/AppleIntelTGLCompatPortProbe.hpp` | `6ae217fa5311a5aa9f292b24a24ff33f3e82b1a18857dff9480bf173c8416ce9` | CI829 = upstream = RC1 = fonte do provider |
| `AppleIntelTGLCompat/GraphicsPolicy.plist` | `dd9555491052208445abbd9daa96dd0a9dd4e5e71b1e6a14355224199cfb17eb` | CI829 = upstream = RC1 = fonte do provider |
| `WhateverXe/kern_graphics_activation.hpp` | `4f363c6ca0dbae4875295ba9c7e9661000d4c82d2766c978d78d45e4ae92da7d` | CI829 = upstream = RC1 = fonte do provider |
| `WhateverXe/kern_xelp_device.hpp` | `d73790b1029138dd2dd90390e89be77327449c80bac6572e783df342765baf1a` | CI829 = upstream = RC1 |
| `WhateverXe/kern_xelp_devices.hpp` | `7df149488e4a51066ca9953817c7e3529bc4a630e81442da83c116297d5dfad9` | CI829 = upstream = RC1 = fonte do provider |
| `WhateverXe/kern_xelp_os.hpp` | `0a1e96c40f8f4dc3627f64c4699e73a79b041f59c845d2c17649375cbd65371b` | CI829 = upstream = RC1 = fonte do provider |
| `WhateverXe/kern_xelp_probe.hpp` | `725b5941d19805029c8f9e9cfae6358cf446567acf79dc472de35ce3e24992e1` | CI829 = upstream = RC1 = fonte do provider |
| `WhateverXe/kern_xelp_platform.hpp` | `749860b0e1ffa88ba98abca08a8d36bbac9478064b8c95067a39d3ae4d50d579` | CI829 = RC1; helper diagnóstico adicional à fonte upstream/provider |

## 2. Os 13 boot-args solicitados

Os treze nomes abaixo continuam presentes com seu contrato anterior. A fixture [boot_argument_names.json](../../tests/fixtures/boot_argument_names.json) conserva os nomes Enhanced e seus aliases registrados na CI829; sua única adição é `-wex-no-edp`. O teste [boot_arguments.py](../../tests/boot_arguments.py) trata `-allow3d`, `-disablegfxfirmware` e `-igfxdvmt` como nomes externos ao namespace WEX. A preservação desses argumentos não exige ativar um opt-in que não era usado anteriormente.

| Argumento | Consumidor e efeito | Escopo e condição efetiva |
| --- | --- | --- |
| `-allow3d` | Opção do caminho nativo Apple, também consultada pelas admissões WEX. Permite atravessar o filtro de desenvolvimento do acelerador. | Já faz parte da configuração documentada. Sua presença não substitui requisitos de recursos, superfícies, donor ou instalação completa. |
| `-disablegfxfirmware` | Opção externa ao namespace WEX, usada pelo caminho nativo e pelas seleções de gerenciamento host/IRQ/RPS do WEX. | Preserva o modo já configurado. As demais verificações de OS, identidade e ownership continuam necessárias; não é um novo mecanismo introduzido pelo RC1. |
| `-igfxdvmt` | Correção DVMT herdada de WhateverGreen, implementada em `kern_dvmt.cpp`; também pode ser solicitada pela propriedade `enable-dvmt-calc-fix`. | Corrige a interpretação de GMS válido no hardware admitido. Leitura inválida/reservada ou plataforma indisponível desativa a correção. Não aumenta a memória reservada pelo firmware. |
| `-wex-e6-rps-response` | Habilita a política experimental de passos adicionais limitados na resposta RPS do host. | PCI físico `8086:46A3`, Tahoe, `-disablegfxfirmware` e instalação bem-sucedida da rota exata `pmNotify`. Preserva demanda nativa, limites e comportamento de entrada inválida. |
| `-wex-e6-rps-v3` | Modificador do RPS Response que amplia a elegibilidade do segundo passo limitado. | Só é publicado quando RPS Response está admitido. Exige recomendação RPe válida e mantém o limite RP0; sozinho não ativa a política. |
| `-wex-e6-rps-rpe` | Alternativa de eficiência do RPS Response, que limita o incremento adicional pela recomendação RPe. | Mesmo gate do Response. Quando ativo, esse ramo tem precedência sobre V3. Não reduz a demanda/boost nativos nem declara ganho térmico ou de desempenho. |
| `-wex-e6-csb-post` | Leitura de posting no caminho de submissão RCS qualificado. | PCI `46A3`, Tahoe, host mode e rota CSB instalada. A leitura fica dentro do bracket existente de ForceWake, com owner/engine/reset válidos; não adiciona espera, retry ou alteração de fila. |
| `-wex-e6-spatial` | Planeja dithering espacial para o caminho interno E6 já qualificado. | PCI `46A3`, porta interna vinculada, EDID exato CMN15F5/N156HGA-EA3 válido e transporte negociado a 6 bpc. Não se aplica genericamente a painéis que anunciem 6 bpc. |
| `-wex-e6-trunc` | Acrescenta a política experimental de truncamento ao plano espacial. | Depende de Spatial, painel de referência, Display13 e plano RGB válido. Não é uma afirmação de redução de banding. |
| `-wex-e6-st1` | Seleciona a alternativa ST1 com truncamento e bit de precisão já preservados na CI829. | Depende do caminho Spatial/Trunc qualificado. O braço alternativo `-wex-e6-round`, se também solicitado, impede a seleção ST1. |
| `-wex-e6-st2` | Troca o tipo de dithering da alternativa ST1, conservando precisão e truncamento. | Modificador de ST1; sozinho não ativa ST1/Spatial. Não declara FRC físico, painel de 8/10 bits ou maior profundidade do framebuffer. |
| `-wex-experimental-push-wait` | Solicita auditoria de leitura do ABI do scheduler nativo. | Mantém a semântica Enhanced: `TGLSchedulerPushWaitRequested` registra o pedido, `TGLSchedulerNativePushQualified` registra a auditoria e `TGLSchedulerPushWaitReady` permanece falso. Não instala o wrapper ativo upstream de enqueue/wait. |
| `-wex-h264-pitch-fix` | Solicita o instalador transacional Enhanced de SurfacePitch e seu receipt de resultado. | Tahoe, PCI físico `46A3` ou `4680`, sem override e depois dos pré-requisitos completos do acelerador. Instruções exatas, readback e rollback continuam obrigatórios; rollback incompleto fecha a admissão. É separado da nova conversão VDEnc. |

Fontes da tabela: [chamadores e admissões em kern_xe.cpp](../../WhateverXe/kern_xe.cpp), [DVMT](../../WhateverXe/kern_dvmt.cpp), [política RPS](../../WhateverXe/kern_e6_rps.hpp), [política de cor E6](../../WhateverXe/kern_e6_display_quality.hpp), [instalador H.264](../../WhateverXe/kern_tgl_h264_surface_pitch.inc) e [receipt SurfacePitch](../../WhateverXe/kern_wxge_surface_pitch_receipt.hpp). Os dois headers E6 e o instalador H.264 são idênticos à CI829.

## 3. Novo argumento `-wex-no-edp` e correção de escopo

O uso documentado é uma máquina **Tiger Lake sem painel eDP interno fisicamente conectado**. No wrapper de AUX, somente o pedido explícito com família selecionada `TigerLake`, backend ativo, caminho não Display13 e registro de painel interno DDI0/tipo 2 retorna `kIOReturnNoDevice` antes de ler o pacote ou iniciar o polling nativo. DP/HDMI externo na mesma DDI e as demais portas continuam delegando ao fluxo nativo. O argumento não pertence à configuração do Acer `46A3`.

A revisão encontrou que a candidata `00a60f…` verificava `tglActive` e a exclusão de Display13, mas ainda alcançava o backend compartilhado ADL-S/RPL-S. A correção acrescenta a condição de família `TigerLake`; nenhuma das condições anteriores foi removida. [Entrada de produção `wrapTGLRunAUX`](../../WhateverXe/kern_xe.cpp).

O teste [tgl_no_edp.py](../../tests/tgl_no_edp.py) inclui o header real de `Profile` e varia as oito famílias. Conserva todas as combinações anteriores de opt-in, backend, DDI, papel do conector, entradas nulas e retorno nativo, além do pacote deliberadamente inacessível. ADL-S e RPL-S têm uma exigência explícita de delegação nativa incondicional. Na execução suplementar GCC/UBSan, **27.649 entradas passaram**; o predecessor `00a60f…` e a mutação `lost_family_guard` falharam na assertion específica de ADL-S/RPL-S. As outras cinco mutações também falharam em assertions de comportamento. Erro de compilação ou sanitizador não foi contado como detecção.

O script oficial conserva `clang++`, ASan e UBSan. O [artifact Test-results da CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16848961102), no modo `tgl_no_edp`, confirma as 27.649 entradas e as seis detecções semânticas (`lost_family_guard`, `wrong_ddi`, `lost_opt_in`, `lost_panel_role`, `lost_native` e `wrong_failure`) na fonte `dc5825b6`. Esse teste modela o donor/IORegistry e ownership superior de energia; não mede atraso de boot, treinamento do link ou imagem física.

O [Test-results da CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853783582), vinculado a `77e94e9`, confirma novamente essas 27.649 entradas e seis controles. O contrato de boot-args passou com 66 opções e 63 grafias removidas; o contrato de versão Compat passou os quatro testes. Os resultados próprios da candidata estão consolidados na [revisão E6](E6-REVIEW.md), sem atribuir-lhes validação de instalação ou funcionamento no Acer.

## 4. Graphics, Metal e vídeo

O pacote Graphics contém os drivers e companions em user space; o WEX fornece adaptações de kernel. A igualdade do ABI do provider não autoriza misturar arbitrariamente versões dos companions ou trocar um donor por outro. A cópia auditada de `SOURCES.md` descreve um instalador montado de árvores finais assinadas, não a reprodução integral da extração, modificação e assinatura Apple. Fonte igual não implica executável assinado igual quando compilador ou assinatura diferem.

| Área | Integração e contrato preservados | Limite da conclusão |
| --- | --- | --- |
| Metal existente | Instalação tardia Enhanced de blit/heap, qualificação do donor, readback e rollback permanecem na admissão final. Graphics mantém seu adapter de compilador e verificações de API/identidade. | Não acrescenta Metal 3/4, MPS, Vulkan ou MoltenVK. Enumeração de device, compilação de shader e conclusão/readback de uma carga são evidências distintas. A pesquisa avançada foi reaberta pelo [roadmap PR #97](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/97), em branches separadas; não integra a RC1 nem comprova suporte novo. |
| VDEnc AVC de baixa latência | A integração adiciona conversão de segmentos legados marcados e reservados pelo proprietário nativo, com limites de capacidade/endereço e layout Gen12. O hook é instalado em Media; o finalizador base nativo continua responsável pela conclusão. O caminho Main permanece nativo. | `TGLVDEncReady` indica instalação da rota, não uma sessão VideoToolbox bem-sucedida. O hook opcional não elimina os outros requisitos do acelerador. |
| Separação prepare/finish | `prepareTGLAccelerator` reúne os pré-requisitos; `installTGLVDEnc` permanece separado; `finishTGLAccelerator` conserva a cadeia completa e os instaladores tardios Enhanced. | Falha ou sucesso da rota VDEnc não deve fabricar admissão do acelerador. O scheduler ativo upstream não foi habilitado para obter VDEnc. |
| H.264/HEVC e VideoToolbox | SurfacePitch, roteamento físico VCS/VECS e respectivas verificações continuam presentes. `SOURCES.md` descreve companions pareados para AVC e preservação de recusas nativas e fallback de conversão. | Replays CPU e tradução de pacotes não codificam/decodificam um vídeo. Não comprovam VP8/VP9/AV1, 4K60, cargas simultâneas ou aceleração de todos os formatos. |
| Conversão de imagem | O payload declara caminhos específicos para planos/formats e mantém a seleção nativa do VideoToolbox. O contexto VPHAL incompleto é recusado antes da alocação; não há renderer G12 VEBOX/SFC completo para esse caminho. | Compatibilidade depende da operação, formato e contexto. O README ainda registra operações de conversão que podem falhar e cargas compute/vídeo que podem travar a GPU. |

Fontes: [produção e admissão](../../WhateverXe/kern_xe.cpp), [conversor VDEnc](../../WhateverXe/kern_tgl_vdenc.hpp), [replay do consumidor Media](../../tests/tgl_vdenc.py), `SOURCES.md` e [limites atuais do README](../../README.md#known-issues-and-limits). O README upstream registra falha de criação de sessão H.264 low-latency no Alder Lake-H testado, de Big Sur a Tahoe, além de perda de frames nesse modo no Big Sur. O i5-12450H de referência exige sua própria avaliação; a integração não converte esse limite em suporte comprovado.

### Identidades dos payloads usados como evidência

| Entrada pública fixada em Graphics `85767abf…` | SHA-256 verificado na cópia local | Uso |
| --- | --- | --- |
| `payloads/Tahoe/Library/Extensions/AppleIntelTGLGraphics.kext/Contents/MacOS/AppleIntelTGLGraphics` | `6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449` | Donor do acelerador, inclusive replay VDEnc. |
| `payloads/Tahoe/Library/Extensions/AppleIntelTGLGraphicsFramebuffer.kext/Contents/MacOS/AppleIntelTGLGraphicsFramebuffer` | `115a4616e862228a8c82df6e52ba41ac02b9750f116352ff3575aadcc950888e` | Replays de framebuffer que aceitam expressamente essa identidade. |
| Cópia de `SOURCES.md` preservada como `graphics-sources.md` na auditoria | `6e805434b718afa461ee6c0fb68b3859c29898b37dbb8c5f833e1a1db1ceccac` | Proveniência documental, não evidência de execução ou assinatura do pacote instalado. |

O [workflow](../../.github/workflows/ci.yml) fixa o commit e verifica os hashes antes dos replays. O replay opcional `display13_scanout_native`, não executado nesta qualificação, conserva requisitos próprios para os donors originais `c004fc1a…` e `bd1a21f5…`, cujas entradas originais não estavam disponíveis. Os donors acima não substituem esses requisitos nem resolvem esse bloqueio. A CI registra `blocked_missing_pinned_original_inputs` no recibo da candidata, mas não seleciona esse replay nem reprova por esse estado. Isso é uma lacuna de cobertura, distinta dos 13 replays de display exigidos pela CI. [Contrato do replay](../../tests/display13_scanout.py).

Em **15/12/2026**, a nova leitura primária remota da [release v0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6), da [referência da tag](https://api.github.com/repos/b00t0x/WhateverXe-Graphics/git/ref/tags/v0.4.6), de [SOURCES.md](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/SOURCES.md) e do [payload-provenance.json](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/payload-provenance.json) foi concluída. A release `464590690`, publicada em **01/12/2026**, usa a tag que aponta exatamente para `85767abfcebaa200b4fee22a1a198d08c9bdb1b0`; o SHA-256 remoto de `SOURCES.md` coincide com `6e805434b718afa461ee6c0fb68b3859c29898b37dbb8c5f833e1a1db1ceccac`.

O provider `Common` desse provenance declara Compat **0.8.1**, piso compatível **0.5.0**, activation ABI **1** e fonte `5e3005d4635503f96d5569fec99eb0a451fa3d12`. Seus cinco hashes de fonte — `AppleIntelTGLCompat.cpp`, `GraphicsPolicy.plist`, `kern_xelp_devices.hpp`, `kern_xelp_os.hpp` e `kern_graphics_activation.hpp` — coincidem com os arquivos da candidata `77e94e92`. Essa verificação substitui a indisponibilidade da tentativa anterior. Seu alcance é a release, tag, documentos e correspondência de fontes: o pacote não foi baixado ou reinstalado, e os binários instalados e a execução no Acer não foram certificados por esta leitura.

## 5. Safari, WebKit e o alcance da VM macOS

Os arquivos [kern_xe_data_access.cpp](../../WhateverXe/kern_xe_data_access.cpp) e [kern_xe_data_policy.hpp](../../WhateverXe/kern_xe_data_policy.hpp) são idênticos à CI829. A política existente reconhece o processo `com.apple.WebKit.GPU` por identidade de assinatura válida e estado de platform binary; permite somente operações e arquivos de GPU enumerados. A regra do compilador mantém seu caminho específico. Isso preserva o contrato de carregamento dos companions do Graphics sem depender do local onde uma atualização instala o Safari. A integração não prescreve desativar AMFI, SIP ou alterar outras proteções.

A execução [Tahoe Intel graphics qualification](../../.github/workflows/tahoe-intel-qualification.yml) usa um runner `macos-26-intel`. O [coletor](../../tools/ci/tahoe_graphics.py) identifica explicitamente seu alcance como VM hospedada pelo GitHub. Ele compila e executa probes públicos de Metal, integridade de imagem, apresentação e [WKWebView/WebGL](../../tools/webgl_probe.swift), além de coletar informações de memória expostas pelo ambiente.

Um resultado desses probes descreve a VM e suas APIs disponíveis. O teste WebKit carrega uma página local em WKWebView; não reproduz a sessão completa do Safari, reprodução de streaming, DRM ou a GPU Intel física do Acer. Compilar o WEX no runner também não demonstra que a kext foi carregada e usada pela VM. A identificação do device e do driver efetivamente carregado é indispensável antes de atribuir qualquer execução ao alvo.

O README conserva os limites de frames perdidos no Safari e ausência de FairPlay. Essas restrições não são removidas por um PASS de WebGL, pelo token de ativação do Compat ou por sucesso de compilação.

## 6. Qualidade E6 e validação física pendente

O painel de referência continua sendo **CMN15F5/N156HGA-EA3, EDID `0DAE:15F5`, físico de 6 bpc, associado ao PCI `8086:46A3`**. O RC1 conserva a distinção entre precisão interna, formato do framebuffer, profundidade do transporte e capacidade do painel. VBT inferido ou simples anúncio de 6 bpc não substitui sua identidade exata.

A [revisão E6](E6-REVIEW.md) e os corpos de produção preservados verificam o planejamento Spatial/Trunc/ST1/ST2, gamma/LUT e a decisão entre modo retido e modeset completo. Retenção exige validação do estado de cor; perda de precisão/truncamento/dithering encaminha ao caminho nativo completo. Não há autorização para trocar o algoritmo de dithering diretamente em um pipe já em execução.

Na CI854, as duas pipelines E6 passaram com Clang/ASan/UBSan em normal e `NDEBUG`, detectando **14 mutantes distintos em 28 execuções negativas**. E6 quality, cor, WM e boot handoff passaram; os cinco modos de diagnósticos/versão passaram 59 testes. Esses resultados encerram a pendência de execução dos testes de fonte/modelos da candidata. A auditoria confirmou os pacotes DEBUG/RELEASE, fonte `77e94e9`, versão interna `0.9.0` e UUIDs correspondentes aos dSYMs; os [hashes completos](ARTIFACTS.md) identificam esses binários.

Continuam pendentes no alvo: gradientes e tons próximos do preto, gamma após modeset/HiDPI, painel e brilho, interno mais externo, HDMI/USB-C, vídeo fullscreen, consumo/estabilidade e os cenários de recuperação já suportados. O [roteiro físico A/B/A](ACER-PHYSICAL-VALIDATION.md) registra cada critério e mantém os resultados não executados separados das aprovações. DP Alt Mode não equivale a Thunderbolt/MST completo, e uma tabela de hardware upstream não qualifica novamente este fork. A CI e os replays podem comprovar seus contratos próprios; a decisão de promover o RC1 depende também da comparação física com a CI829 na mesma configuração.
