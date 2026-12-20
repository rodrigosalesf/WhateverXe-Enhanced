# NGA-23.7 — Operation Renaissance

## Primeira integração

A branch reconcilia a Prometheus pela ancestralidade de Ascension `5f80f84`. A primeira entrega liga `WexPlanarSurfaces` ao XePlayer real em build Intel experimental. A biblioteca importa as duas texturas do IOSurface do decoder, conferindo superfície, índices e layout. O XePlayer mantém o pixel buffer e ambas as texturas no seu `FrameLease` até conclusão Metal. A seleção é explícita, com telemetria de importações diretas e de fallback. O caminho Core Video continua sendo o padrão. [Código do XePlayer](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/6eb5031b37312da8f6f025d90d54724293ef7e64) · [Branch Renaissance](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-7-operation-renaissance)

| Funcionalidade | Antes | Implementação nova | Integração | Evidência física | Estado |
|---|---|---|---|---|---|
| NV12 | CVMetalTextureCache | Importação direta opt-in | XePlayer | 157 apresentações e 157 importações diretas. Nenhum fallback | N6 experimental |
| P010 | CVMetalTextureCache | Mesma rota, com texturas de 16 bits para os códigos P010 | XePlayer | 158 apresentações e 160 importações diretas. Nenhum fallback | N6 experimental |
| WEX Motion com importação direta | Artefato prévio validado em Ascension | Ainda sem qualificação nesta build | XePlayer | O controle Motion com Core Video completou 301 command buffers, porém nenhum drawable informou timestamp positivo | Inconclusivo |
| ICB nativo, PSO privada e Binary Archives | Bloqueios independentes em Prometheus | Sem alteração neste marco | — | — | Pendentes |
| Kext | NGA-23 | Sem alteração neste marco | — | Mesmo ambiente | Preservado |

A medição compara a mesma build e o mesmo arquivo por par. São quatro processos de aproximadamente seis segundos, com ordem invertida entre layouts. A medição de importação inclui produzir duas texturas para o mesmo frame. A apresentação considera timestamps positivos do drawable. O aplicativo continua com zero blits explícitos; esse contador não inspeciona as operações internas do driver.

| Layout | Importação Core Video p50/p95 | Importação direta p50/p95 | Apresentação Core Video p95 | Apresentação direta p95 |
|---|---:|---:|---:|---:|
| NV12 | 0,052 / 1,775 ms | 0,323 / 1,124 ms | 50,016 ms | 33,354 ms |
| P010 | 0,034 / 0,443 ms | 0,282 / 1,225 ms | 33,375 ms | 33,383 ms |

A importação direta teve mediana maior nos dois layouts. A variação entre execuções e o menor número de apresentações no controle NV12 impedem atribuir um ganho de frame pacing. A seleção padrão permanece Core Video. O player novo integra um consumidor real e registra os dois caminhos, sem promover a rota experimental a substituta.

A compilação Intel passou no GitHub com a revisão do XePlayer fixada no workflow. A evidência de apresentação vem das execuções locais no Acer. [Execução de CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50659178454)

## Arquiteturas de referência

O NootedYellow `bb056c5` tem um tradutor concreto em `tools/iclmtl/ny_g11to12.cpp`. A entrada é ISA Gen11 e a saída é ISA Gen12LP, com relocação de offsets. O contrato inclui marcação de kernels para o driver correspondente. Seu front também altera perfil de compressão e estado de superfícies, e o ambiente qualificado é uma VF Xe-LP, em um guest Tahoe sobre Linux. A licença da árvore é Thou Shalt Not Profit 1.0. Nenhum código desse projeto foi incorporado e nenhuma ISA ICL foi enviada ao Acer. O próximo controle para essa rota precisa qualificar memória e submissão no dispositivo físico 46A3 sob contratos próprios, além do tradutor de shaders. [Front ICL](https://github.com/umeow0716/NootedYellow/tree/bb056c53dea740129d82db7bcefd8f897669eebf/tools/iclmtl)

WTLIntelGfx registra progresso de sondagem no 46A3 e depende de componentes i915/DRM e firmware para estágios seguintes. Os projetos IrisXe-macos-driver, intel-gpu-macos-driver e reims-vgpu foram registrados por revisão. Um driver virtual para guests não fornece o mesmo contrato do acelerador físico já carregado. Nenhum desses projetos substituiu a pilha do Acer. [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx/tree/137618a55b8ae067b44596a7fe759c25b5f1a99b) · [reims-vgpu](https://github.com/steelbrain/reims-vgpu/tree/85d71eb0220e3e71d7670c792057a36fe324b54c)

Os hashes das imagens Metal TGL e impostor em disco coincidiram com o pacote Tahoe 0.4.6 arquivado. O impostor atual contém chamada a `dladdr` em `renderPass`. Isso confirma a presença do caminho observado na issue #147, sem quantificar seu peso no compositor. A issue #47 descreve um defeito de lifetime no driver Metal; este marco não reproduziu o crescimento em sessão prolongada. [Issue #47](https://github.com/b00t0x/WhateverXe/issues/47) · [Issue #147](https://github.com/b00t0x/WhateverXe/issues/147)
