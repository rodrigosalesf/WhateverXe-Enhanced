# NGA-23.5 — Operation Make It Happen

## Implementação

A biblioteca estática `WexComputeCommands` oferece listas reutilizáveis de compute para clientes Metal. A lista valida capacidade, posição, dispositivo, geometria genérica e limites dos bindings. Cada codificação mantém um snapshot e retém os recursos até a conclusão. Reset altera as codificações seguintes. O cliente fornece uma única PSO, recursos de índice zero e a fila. A API atual admite comandos independentes, com binding plano ou um argument buffer de entrada mais seus recursos de escrita declarados. [Código da NGA-23.5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-5-make-it-happen)

A versão Intel integra a biblioteca ao aplicativo experimental `wex_compute_batch`. O modo `translated` materializa o grid de cada slot como três palavras de 32 bits e emite dispatch indireto convencional dentro de um único encoder. A rota `native` exige alocação pela API pública e pipeline compatível, codifica o binding de cada slot e emite execução de ICB quando essas dependências estão disponíveis. O Acer respondeu `nativeAllocationUnavailable` na etapa de alocação. [API Apple de buffers de comandos indiretos](https://developer.apple.com/documentation/metal/encoding-indirect-command-buffers-on-the-cpu)

A biblioteca e o aplicativo constituem uma implementação intermediária reutilizável. A transposição de descriptors Metal privados para o compilador Intel, o alocador nativo do driver TGL e o suporte a Binary Archives continuam pendentes. Os requisitos restantes incluem validação dos metadados de PSO, implementação legítima de armazenamento e execução de ICB no runtime TGL e um alvo Xe-LP reconhecido pelo caminho Metal de archives.

## GPU física e desempenho

A Xe-LP do Acer (8086:46A3) executou no Tahoe 26.7.3 com a WhateverXe `95D512AC-8560-3CC2-990A-D2F5EB6E95E5` e a Compat `FF6D035A-A77A-30B9-A30D-0193B1018C94`. Foram dois processos independentes por layout, com 16 slots e 30 rodadas por modo em cada processo. Foram verificadas 92.160 posições por processo, incluindo sentinelas nos trechos inativos. O teste cobre a vida de um binding efêmero, reset depois de codificar e antes de fazer commit, slots não executados e reutilização em uma segunda fila após a conclusão da primeira. Os testes também rejeitam índice inválido, offset alinhado além da alocação e lista vazia.

Depois de terminar a suíte CPU, repeti 100 rodadas por layout. O tempo foi medido da codificação à conclusão, com a PSO e os buffers já prontos. As três estratégias alternaram a ordem e conferiram readback após o cronômetro. Em fila separada, cada command buffer é enviado assim que codificado, com uma única espera depois do último envio.

| Binding | Estratégia | Mediana | P95 | P99 |
|---|---|---:|---:|---:|
| Plano | Um command buffer | 0,29 ms | 0,38 ms | 0,44 ms |
| Plano | 16 buffers enfileirados | 1,96 ms | 2,59 ms | 3,16 ms |
| Plano | Espera por buffer | 3,10 ms | 4,05 ms | 4,25 ms |
| Argument buffer | Um command buffer | 0,31 ms | 0,46 ms | 0,53 ms |
| Argument buffer | 16 buffers enfileirados | 2,02 ms | 3,08 ms | 4,56 ms |
| Argument buffer | Espera por buffer | 3,14 ms | 4,70 ms | 5,49 ms |

Na rodada com a suíte CPU em paralelo, as medianas foram 0,52 contra 3,32 ms no binding plano e 0,58 contra 3,42 ms no argument buffer. A redução se aplica a lotes comparáveis de compute no cliente experimental. Não houve medição de FPS, tempo isolado da GPU, consumo nem aplicativos de terceiros.

## Contratos de integração e proveniência

A implementação usa API pública Metal para preparar e submeter comandos. O arquivo Metal compilado vem de `tools/physical/nga232-runtime/Compute.metal`, mantido desde a NGA-23.2 e exercitado na NGA-23.4. A biblioteca Swift e o executável foram compilados para x86_64. O executável `wex_compute_batch` tem UUID `598BC150-63DD-3841-AF21-7587DD22F91B`. O pacote tem hashes internos, módulo, interface Swift e procedimento de instalação lado a lado. Nenhum componente de sistema foi instalado. O rollback consiste em retomar a versão anterior do cliente.

ANV implementa listas secundárias sobre estruturas do runtime Vulkan e a Intel implementa listas no Level Zero. São referências legítimas de ciclo de vida. Não fornecem o objeto Metal TGL, seus contratos de residência nem o caminho de submissão IOKit do Acer. A ponte pública de referência Tahoe mostra adaptação de bitcode. Ela não fornece evidência de interoperabilidade nativa para PSOs ICB e archives da Xe-LP instalada. Os receptores existentes no Acer mantiveram as identidades registradas na NGA-23.4. Os binários proprietários usados como comparação ou replay ficaram locais. [Mesa ANV](https://chromium.googlesource.com/external/gitlab.freedesktop.org/mesa/mesa/%2B/3903060418105c9d0fd4896a855b55e9a6e8b25d/src/intel/vulkan/genX_cmd_buffer.c) · [Intel Compute Runtime](https://github.com/intel/compute-runtime/blob/master/programmers-guide/IMMEDIATE_COMMANDLIST.md) · [Catálogo da ponte Tahoe](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe/blob/main/docs/CATALOG.md)

## Regressão e histórico

O merge `fb24fe6` preservou os históricos `48f9db4` e `e921b88`. Os cinco conflitos reais estavam no runtime, nos parsers e no runner. A versão reconciliada manteve a integração de kernel da NGA-23.3, o diff CTNI, a captura de desenvolvimento e a seleção antecipada de rota da NGA-23.4. O diff de fontes em `WhateverXe/` e `AppleIntelTGLCompat/` desde a NGA-23.3 ficou vazio.

A diferença histórica de 301 para 271 correspondeu a 31 aprovações exclusivas da campanha NGA-23.3 e à adição de `nga234_state` na NGA-23.4. As exclusivas incluíam testes de display, IOSurface e vídeo, parsers AIRP, proteção da campanha OpenCL e o replay opcional `host_power_native`, que precisa de código extraído e de um decodificador específico.

A regressão física repetiu compute, render em cor e depth-only com 24 repetições por modo. O metallib foi igual byte a byte ao da NGA-23.4. A ponte OpenCL verificou 768 palavras na compilação e em um processo separado de replay, além de rejeitar os casos de corrupção e incompatibilidade. Os quatro replays exigidos passaram com insumos de proveniência verificada. O replay opcional de host também passou. A suíte padrão aprovou 301 testes, com 91 omissões opcionais por plataforma ou insumo e zero falhas. Ao somar o replay de host, o conjunto reproduziu nominalmente as 301 aprovações da NGA-23.3 e acrescentou o modelo NGA-23.4, totalizando 302. O cliente passou com ASan nos dois bindings. Três jobs hospedados compilaram a versão final e executaram a regressão de parsers. [GitHub Actions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50644454501)

| Frente | Maturidade |
|---|---|
| Lista de comandos traduzida | N5, biblioteca reutilizável e cliente com execução, reset e medição física |
| Caminho estrito de Metal ICB | N3, compilado e com rejeição controlada no Acer. Execução nativa pendente |
| Tradutor de estado privado e Binary Archives | N2, preservados os instrumentos e bloqueios anteriores |
| Integração em apps de terceiros, render agrupado e ICB gerado pela GPU | Pendente |
