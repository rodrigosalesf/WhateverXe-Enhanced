# NGA-22 — Operation Graphics Renaissance

## Estado inicial

A NGA-22 parte de `b8538a61319e93417b7cf4e586983462e0075a75`. As referências remotas consultadas para NGA-20, NGA-21 e o acervo coincidiam com `a8336ad`, `b8538a6` e `fa54212`, respectivamente. O RELEASE NGA-21 vem de um commit anterior do mesmo histórico, `a0a0380`. As árvores NGA-20 e NGA-21 estavam limpas. A NGA-22 foi desenvolvida em worktree própria como continuação experimental da NGA-21.

O Acer apresentou Core i5-12450H, 12 threads lógicas, 20 GiB, Intel `8086:46a3` e subsistema `1025:1616`. O EDID identifica o painel interno como N156HGA-EA3 e o sistema reporta 1920 × 1080, Metal 2 e framebuffer ARGB8888. A profundidade do framebuffer e a profundidade física do painel são medições distintas. O macOS instalado é 26.7.3 (`25G342`), x86_64. O boot ativo usa Lilu 1.7.3, WhateverXe 0.9.0 e AppleIntelTGLCompat 0.8.1. A árvore EFI experimental contém o OpenCore 1.0.8 verificado na NGA-21.

## P0 — contrato de paginação do framebuffer

A NGA-21 já condicionava a recuperação de paginação a um reconhecedor de instruções e à concordância com o import usado pelo donor de Display13. A inspeção de `IOFramebuffer::handleEvent(int, void*)` ainda era feita por leitura direta da imagem carregada. O commit [0765eeb](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/0765eebc1f9dea4511c2994577ee2f92f0bfab14) move a captura para `HostGraphicsABI::Image` dentro do callback de IOGraphicsFamily. O resolvedor usa o símbolo de Lilu, limita a leitura ao fim da imagem e a 2048 bytes e usa `ml_nofault_copy` antes da análise de operandos. Uma leitura parcial é candidata somente quando a função até o retorno e os dois caminhos de paginação são reconhecidos nos bytes capturados. Falha de alocação, símbolo ausente ou fora da imagem, captura insuficiente e layout incompatível deixam a paginação indisponível. A decisão de instalar a rota WSAA é independente. O consumidor Display13 continua exigindo que os imports de DidWake e DidPowerOn identifiquem o mesmo alvo aprovado.

`WEXHostPagingResolution` é um vetor de quatro uint32 com versão do recibo, estado de captura, falha de alocação e aprovação do contrato. `WEXHostPagingContractReady` continua expressando a decisão no host. `WEXDisplay13PagingContractReady` expressa a decisão do consumidor após conferir o import.

Em replay, o teste chama o dispatcher de produção usando um endereço virtual sintético sem bytes acessíveis diretamente. O modelo de nofault possui armazenamento separado e verifica o tamanho limitado pela imagem. Casos de ausência, rejeição e alocação falha verificam que a cópia não ocorre, e os resultados de WSAA e paginação variam independentemente. A revisão independente confirmou a cobertura e identificou a necessidade de testar também a falha de WSAA. A alteração foi incorporada. O replay com bytes originais e HDE passou e conservou o resultado do contrato de suspensão, com RBX como dono, R14 como flag e sítio em `+0x162`.

## IOGPUFamily — candidatos de namespace

A inspeção da System KC de 25G342 encontrou IOGPUFamily com UUID `07C66EBC-383D-3A88-A65B-27E94F8CA231`, 5.955 fixups e 20 entradas encadeadas no prefixo de 22 slots de `__ZTV11IOGPUDevice`. Os slots descrevem destinos de fixups e não provam assinatura de chamada.

| Símbolo em `__text` | Endereço na coleção | Observação |
|---|---:|---|
| `IOGPUDevice::getResourceNamespaceCapacity() const` | `0x14CB01B6` | Lê o ponteiro em `this + 0x10` e retorna um valor de 32 bits em `namespace + 0x28` |
| `IOGPUDevice::getResource(unsigned int)` | `0x14CB01FC` | Carrega o ponteiro em `this + 0x10` e faz tail call a `IOGPUNamespace::getObjectLocked(unsigned int) const` em `0x14C94A3A` |

IOGPUFamily estava presente na coleção, mas ausente do inventário de kexts carregadas no boot TGL medido. O acesso ao namespace exige prova de objeto, locking e lifetime ao longo de um caminho real. O candidato mantém estes resultados em N2 e não chama esses símbolos. A investigação seguinte deve começar pelo produtor de um IOGPUDevice efetivamente utilizado e pelos chamadores do namespace, antes de introduzir acesso a recursos.

## Compilador no stack instalado

Um probe Metal com MSL 2.3 e controles emparelhados executou no Acer. A variante depth-only eliminou o fragment shader e verificou por readback cada um dos 4096 pixels após o draw direto. Comparou-se o mesmo descriptor com o bit ICB habilitado.

| Caso | Resultado observado |
|---|---|
| Compute direto e dispatch indireto por buffer | Resultado numérico correto em 12 repetições por modo |
| Compute ICB | Biblioteca compilada. Criação do PSO rejeitada com `CompilerError 2`, estado de compute |
| Render direto RGBA8 | 4096 pixels corretos |
| Render ICB RGBA8 | Criação do PSO rejeitada com `CompilerError 2`, estado de fragmento |
| Render direto depth-only | 4096 valores corretos em `depth32Float` |
| Render ICB depth-only | Criação do PSO rejeitada com `CompilerError 2`, estado de vértice |
| Binary Archives em memória e para escrita | `makeBinaryArchive` rejeitado com `MTLBinaryArchiveDomain 4` por ausência de target no caminho legado. A variante instrumentada não atingiu `archive-created`, portanto serialização e recuperação entre processos não foram exercitadas |

Retirar o fragment shader não resolve ICB. Dispatch indireto por buffer continua sendo uma operação funcional distinta de ICB compute. Os experimentos localizam as fronteiras observáveis do backend, sem determinar a função privada que rejeita o estado nem fornecer uma adaptação de GPUCompiler. A API pública permite solicitar suporte a ICB no descriptor e criar um arquivo de pipelines separadamente. [Apple Metal — supportIndirectCommandBuffers](https://developer.apple.com/documentation/metal/mtlcomputepipelinedescriptor/supportindirectcommandbuffers), [Apple Metal — MTLBinaryArchive](https://developer.apple.com/documentation/metal/mtlbinaryarchive).

## Build, EFI e recuperação

RELEASE x86_64 de `0765eebc1f9dea4511c2994577ee2f92f0bfab14`.

- UUID `BD9855B1-D713-3C7D-8885-DA05C8EC9480`.
- SHA-256 do executável `69fb4ea587aa60ba98095a598784ab1598ada830ea698e72a7f848500598f4ee`.
- Os cinco registros do manifesto NGA-21 e os dois manifests de conteúdo da EFI NGA-21 foram verificados. A EFI experimental NGA-21 passou novamente no ocvalidate 1.0.8 e o executável foi confirmado com UUID `AA599CA6-EA36-3F15-BBA5-CFDBD51F07EF`.
- A EFI experimental privada NGA-22 usa o config experimental NGA-21 e substitui o bundle WhateverXe. O config passou no ocvalidate 1.0.8. O rollback no kit é o snapshot local verificado, distinto de uma cópia verificada da ESP interna. O snapshot preserva a entrada SystemAudioVolume reprovada no template histórico. [OpenCore 1.0.8 — manual de configuração](https://github.com/acidanthera/OpenCorePkg/blob/1.0.8/Docs/Configuration.tex)
- O UUID carregado observado foi `1F03B2CA-0E4E-30D7-9AE9-E377310115BB`. As candidatas NGA-21 e NGA-22 aguardam boot. Nenhuma mídia física externa apareceu no inventário, e a EFI interna não foi montada ou alterada.

Os próximos testes físicos começam pela candidata NGA-21 em mídia externa, após confirmação do usuário e da rota de retorno à inicialização interna. Conferir UUID via `kmutil showloaded` antes de atribuir recibos e resultados. Verificar painel, HDMI, Metal, vídeo, suspensão e retorno. Repetir com NGA-22 e então comparar os recibos de paginação.

## Energia, cobertura e maturidade

O roteiro de potência ganhou um perfil HEVC Main 10 4K com 96 MiB fixos usando a mesma geometria e profundidade do perfil adaptativo. O shell passou em `bash -n`. A medição de pacote requer elevação e o teste de acesso não interativo exigiu senha. Sem leitura de potência, não há resultado de watts ou de energia por quadro.

O replay de scanout recusou os donors instalados. Os pins exigem framebuffer `c004fc1a…` e acelerador `bd1a21f5…`; os hashes instalados começam por `115a4616…` e `6c8ab6cc…`. É necessário recuperar os originais exatos para executar esse modo.

| Componente | Nível desta sessão |
|---|---|
| Resolução ABI e consumidor de paginação | N3 para a RELEASE, N4 para callback em replay controlado. Boot da integração pendente |
| IOGPUDevice/IOGPUNamespace | N2 para metadados, instruções e alvo da tail call |
| Probe de render, depth, compute, ICB e archives | N4 para o experimento controlado no stack instalado |
| EFI experimental | Validação estática aprovada. Boot e rollback físico pendentes |
| Qualificação de energia, suspensão, WindowServer e estabilidade NGA-22 | Sem novas medições físicas da candidata |

O driver recebeu uma alteração de admissão de contrato para recuperação de display. Gerenciamento de memória e de recursos, submissão, políticas de energia e GPU reset continuam frentes abertas. A execução e o readback devem preceder qualquer declaração de suporte Metal mais moderno ou ganho sistêmico.

## Antirregressão da candidata

A suíte local terminou com 297 aprovações e zero falhas. O total inclui 296 modos da seleção padrão e o replay adicional `host_power_native` com snapshots originais. Noventa modos opcionais ficaram sem entradas. A análise estática de `kern_host.cpp` com as opções RELEASE registrou zero diagnósticos. A primeira tentativa de build expôs a incompatibilidade de `const void*` com a sobrecarga de `setProperty` do SDK. O tipo do vetor do recibo foi corrigido e o binário final foi recompilado a partir da árvore limpa.

Em execução separada passaram `tgl_heap_depth_native`, `tgl_blit_copy_native`, `tgl_push_wait_native` e `tgl_h264_surface_pitch`. O quinto modo solicitado, `display13_scanout_native`, foi recusado na admissão dos donors e não executou o replay. Os dois resultados são independentes da qualificação de boot. [CI da branch NGA-22](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50593568063)

## Desempenho no stack instalado

Três clipes sintéticos HEVC Main 10, P010, BT.709, com fila de três comandos. Foram executadas três rodadas por clipe com ordem rotativa dos modos. Os clipes foram 1080p a 30 fps com 120 quadros exercitados, 4K a 24 fps com 24 quadros e 4K a 24 fps com 120 quadros. O Acer estava na bateria, com carga de 28% no início e sem avisos térmicos de `pmset` durante a janela. O teste mede vazão sem cadência de exibição. O brilho e a carga concorrente não foram controlados.

| Clipe | Modo | Rodadas | FPS mediano [mín–máx] | Preparação + submissão (ms/quadro, mediana) |
|---|---|---:|---:|---:|
| main10-1080 | corevideo | 3 | 635.40 [581.24–656.66] | 0.213 |
| main10-1080 | fixed96 | 3 | 633.30 [621.81–674.51] | 0.188 |
| main10-1080 | adaptive | 3 | 657.78 [592.05–687.77] | 0.168 |
| main10-4k-short | corevideo | 3 | 122.28 [121.07–153.26] | 0.512 |
| main10-4k-short | fixed96 | 3 | 137.56 [116.54–144.48] | 0.439 |
| main10-4k-short | adaptive | 3 | 123.31 [111.55–152.89] | 0.604 |
| main10-4k-long | corevideo | 3 | 175.74 [169.20–179.11] | 0.392 |
| main10-4k-long | fixed96 | 3 | 176.45 [173.59–180.72] | 0.325 |
| main10-4k-long | adaptive | 3 | 181.47 [175.98–181.88] | 0.301 |

As faixas de FPS dos modos se sobrepuseram nos três clipes. No 4K longo, 96 MiB fixos acertaram 116 de 120 acessos em cada rodada. O resultado de vazão variou com o clipe e a medição é do stack instalado, que manteve Core Video como padrão. Estes ensaios ampliam o baseline da NGA-21 sem demonstrar benefício reproduzível do candidato de kernel.

## Apresentação em janela no stack instalado

O probe apresentou clears Metal em uma janela no painel interno. Houve 90 tentativas por rodada. Dois dos três ensaios sem limite de comandos em andamento tiveram um timestamp repetido cada, e o analisador estrito rejeitou os intervalos desses ensaios. Os recibos originais foram preservados. Com limite de um comando, as três séries foram aceitas para análise, com 9 a 11 tentativas sem submissão por rodada.

| Rodada | Submetidos | Recibos com timestamp | P50 (ms) | P95 (ms) | P99 (ms) |
|---|---:|---:|---:|---:|---:|
| Sem limite 1 | 90 | 85 | — | — | — |
| Sem limite 2 | 90 | 88 | — | — | — |
| Sem limite 3 | 90 | 86 | 16,67 | 50,00 | 799,75 |
| Limite 1, rodada 1 | 79 | 79 | 16,67 | 49,86 | 83,41 |
| Limite 1, rodada 2 | 81 | 76 | 16,67 | 49,87 | 1066,54 |
| Limite 1, rodada 3 | 81 | 77 | 16,67 | 49,82 | 1066,55 |

O ensaio registra recibos do probe, com lacunas longas. A comparação entre kexts e o efeito sobre WindowServer aguardam boots identificados e séries emparelhadas com condições de carga equivalentes.

## Resultado da CI

A execução 50593568063 concluiu com sucesso para `0765eeb`. Passaram os testes de CPU, a compilação dos diagnósticos Metal, as builds DEBUG e RELEASE, a análise estática, o empacotamento e as auditorias somente leitura de HDMI e do pacote. A execução não selecionou os jobs de player, a matriz nativa específica do release nem a publicação de release. Os replays locais e os ensaios no Acer permanecem identificados individualmente acima. [Execução 50593568063](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50593568063)
