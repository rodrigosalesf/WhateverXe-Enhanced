# NGA-23.4 — Operation Transcendence

## Resultado no Acer

A compilação é o primeiro bloqueio observado do ICB. A alocação no runtime é um segundo bloqueio independente. A NGA-23.4 melhora o comportamento de `prefer-icb` no runtime de compute experimental. O executável consulta primeiro a alocação com o mesmo descritor de execução e seleciona dispatch indireto convencional quando o dispositivo devolve nil. Ele continua reportando a rota escolhida e mantém os modos de diagnóstico nativos estritos. [Branch NGA-23.4](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-4-operation-transcendence)

| Antes e depois, na Xe-LP 46A3 | NGA-23.3 | NGA-23.4 |
|---|---|---|
| `prefer-icb`, binding plano | Tenta PSO ICB, recebe erro e executa dispatch indireto | Observa alocação nula e executa dispatch indireto |
| `prefer-icb`, argument buffer | Mesma tentativa de PSO | Mesma seleção antecipada |
| Readback pareado | 768 palavras por binding | 768 palavras por binding |
| Compute, RGBA8 e depth-only | Controle direto versus indireto aprovado | 24 repetições por modo, em dois processos |
| ICB compute, cor e profundidade | PSO rejeitada | PSO rejeitada |
| Binary Archives | `MTLBinaryArchiveDomain 4` | `MTLBinaryArchiveDomain 4` |

O teste pareado abriu o mesmo shader offline com os dois executáveis. A mudança elimina uma tentativa de PSO ICB destinada à falha nesse cenário. Em um benchmark separado, o cronômetro cobriu somente a inicialização de `ComputeRuntime`, com a biblioteca já aberta. Depois de um par de aquecimento por binding, medi 12 pares por layout em processos separados, alternando a ordem. A mediana caiu de 146,9 ms para 1,45 ms no binding plano e de 207,6 ms para 1,29 ms no argument buffer. Cada processo validou 64 palavras após a medição. Latência de apresentação, FPS e frame pacing ficaram fora do experimento.

O Acer executou Tahoe 26.7.3 (25G342) com WhateverXe 0.9.0, UUID `95D512AC-8560-3CC2-990A-D2F5EB6E95E5`, e Compat 0.8.1, UUID `FF6D035A-A77A-30B9-A30D-0193B1018C94`. A Compat empacotada junto à candidata NGA-23 tem UUID distinto. A NGA-23.4 foi exercitada em espaço de usuário. A qualificação do caminho convencional verificou 128 palavras de compute, 4.096 pixels RGBA8 e 4.096 amostras de profundidade por repetição. A biblioteca recompilada coincidiu byte a byte com a do reteste anterior.

## ICB e arquitetura do archive

A sonda separou criação de PSO e alocação. A primeira passou nos seis controles de compute e render. Ativar `supportIndirectCommandBuffers` fez as quatro variantes de compute falharem da mesma forma, com e sem buffer e com e sem alinhamento obrigatório à largura de execução. RGBA8 e depth-only retornaram os erros de fragmento e vértice, respectivamente.

A segunda sonda pediu duas posições de ICB por teste. As oito combinações de compute e render com herança de pipeline e de buffers retornaram nil no Acer. O método `-[MTLIGAccelDevice newIndirectCommandBufferWithDescriptor:maxCount:options:]` do binário TGL instalado termina retornando zero sem consultar o descritor. Identidade da imagem e comportamento físico concordam. A presença de métodos com nomes de execução no binário não demonstra um caminho de alocação e submissão utilizável. [Modelo público de ICB da Apple](https://developer.apple.com/documentation/metal/encoding-indirect-command-buffers-on-the-cpu)

| Imagem local estudada | UUID x86_64 | SHA-256 |
|---|---|---|
| `AppleIntelTGLGraphicsMTLDriver` | `2B849E57-AC6A-3216-A67B-38E080603585` | `7ae02fe7b6df6e708db1d2670589a46ada45cac1b21c20d7750d9412d5c7a3c3` |
| `adapter.dylib` | `ACCABA30-ECCA-3225-BABC-C5640BB0759C` | `86e952ba60f3ccabe555b6586e2445b21eaff2f76ba2a7b92054673f8cca382f` |
| `impostor.dylib` | `8FEB8CAC-1337-3563-80A5-2C8C1ED02FA4` | `cd415a30e111d9ad48e6dd1936d848c1e809821aa3770c93ae7c759a4454567c` |

Verifiquei o mapeamento do adaptador e de `libigc-tgl.dylib` em dois processos `MTLCompilerService`. O breakpoint no aplicativo permaneceu pendente porque a imagem não foi mapeada ali. A chamada confirmada no x86_64 transfere a entrada em RSI da função externa para RDI do validador, o tamanho de RDX para RSI, a opção de ECX para EDX, o valor de R9 para RCX e uma área local para R8. Isso fundamenta a posição do buffer e dos argumentos da validação. O contrato integral da função externa e os bytes reais das requisições ICB continuam pendentes. [Proveniência dos binários distribuídos](https://github.com/b00t0x/WhateverXe-Graphics/blob/main/docs/SOURCES.md)

O método de leitura de arquitetura, da imagem Metal, retorna nil no próprio objeto da Xe-LP. A criação pelo impostor falha tanto com descritor vazio quanto com URL do metallib de controle. Os testes de escrita, leitura e cache miss encerram na criação. Um reparo requer um alvo Xe-LP reconhecido de ponta a ponta pelo compilador e um archive aceito pelo runtime. O formato privado de replay WEXCL continua restrito ao OpenCL. [Ciclo oficial de Binary Archives](https://developer.apple.com/documentation/metal/creating-binary-archives-from-device-built-pipeline-state-objects)

## Revisão das contribuições e formatos

Adaptei as contribuições do DeepSeek. O comparador passou a exigir exatamente 216 bytes, tratar cada arquivo como um único estado e contar bits por posição. O modelo offline preserva a distinção entre estágio, amostragem, sufixo e rejeição por conteúdo. O esqueleto que chamava a biblioteca privada por assinatura hipotética foi substituído pelo modelo. A captura com LLDB lê apenas 216 bytes no hook explícito de um executável de desenvolvimento x86_64. O teste capturou um estado sintético completo em um programa próprio. Uma captura do estado real depende de uma build instrumentável do adaptador ou de um host autorizado que receba a requisição original. A inspeção de registros não converte metadados ICL em requisições Xe-LP.

Reutilizei o parser CTNI da NGA-23.3 para comparar dados por registro. Ele valida comprimento e término, trata tokens repetidos pela posição e mantém o significado de payloads desconhecidos em aberto. Três variantes ICL mantiveram a sequência de 17 registros e o heap surface. Os payloads que mudam pertencem aos tags 17, 25 e 38. Três variantes KBL mantiveram 16 registros e o heap surface, com alterações nos tags 17 e 25. O aumento de ISA no comparador ICL e a estabilidade do tamanho no KBL mostram que o efeito é específico do alvo. O resultado não sustenta eliminar universalmente tokens de binding. Os comparadores foram analisados offline. [Formato público Intel de patch lists](https://github.com/intel/intel-graphics-compiler/blob/6751083ba7ed08d291038cacdba40440fd37671/IGC/AdaptorOCL/ocl_igc_shared/executable_format/patch_list.h)

## Entregáveis e maturidade

| Frente | Situação |
|---|---|
| Seleção antecipada de dispatch indireto | N5 no runtime experimental, com readback em dois layouts |
| Comparação de CTNI e modelo de estado | N4, entradas históricas e testes sintéticos, sem submissão dos comparadores |
| ICB compute, render e depth-only | N2, duas barreiras identificadas. Pendem tradutor semântico e alocador Xe-LP utilizável |
| Binary Archives | N2, campo ausente confirmado em execução. Pende alvo Xe-LP com criação, hit e readback |
| Integração da pilha de produção | Pendente de implementação nos componentes que possuem os contratos acima |

O primeiro componente experimental a integrar é `wex_compute` x86_64, UUID `3171559D-FCC4-33B2-A9FD-F90B2D3853E0`. A sonda `nga234-contracts` tem UUID `2A521512-A9D9-3967-BEAE-DE7296F04DE0`. O pacote local inclui o shader, manifestos e instalação em diretório paralelo. O rollback é retomar o executável anterior. A EFI e os componentes globais permanecem na configuração NGA-23 em uso.


A suíte padrão de `codex/next-release` registrou 271 aprovações e 82 modos opcionais omitidos por insumos ausentes. Os 301 registros da NGA-23.3 pertencem a outra revisão e seleção de modos. Os quatro replays separados passaram com entradas verificadas. O replay H.264 recusou inicialmente a VA ativa e passou com o binário exato do instalador Tahoe 0.4.6. A sonda física teve os mesmos resultados com ASan e UBSan. A automação hospedada compilou as ferramentas e aprovou os testes de parser em três jobs. [Execução do GitHub Actions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50642036949)
