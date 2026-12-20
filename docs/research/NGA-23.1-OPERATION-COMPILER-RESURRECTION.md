# NGA-23.1 — Operation Compiler Resurrection

## Resultado

A Metal Toolchain produziu fatias GPU para Ice Lake, Kaby Lake e Apple G13G, com três pares de pipelines que diferem apenas no sinalizador ICB. O caminho offline admite Intel, mas o conjunto Intel observado se restringe a ICL e KBL. As tentativas TGL e ADL foram rejeitadas pelo tradutor antes da compilação. No Acer, a API de Binary Archive rejeitou os arquivos offline e o getter do dispositivo devolveu um alvo nulo. Os três PSOs ICB continuaram bloqueados com referências funcionais compiladas para deployment 13 e 26.

A branch `codex/nga23-1-compiler-resurrection` parte do HEAD publicado da NGA-23 `8d6e034eb8a2654a9aee875089a021d9ac1174ed`. A implementação adiciona seis configurações `.mtlp-json`, um laboratório para geração e inspeção de fatias e AIRP, testes da classificação, workflow em três hosts e leitura de alvo na sonda Swift. O runtime instalado, a kext e os payloads em disco mantêm sua identidade. [Código experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-1-compiler-resurrection) · [Relatório NGA-23](NGA-23-OPERATION-COMPILER-BREAKTHROUGH.md)

## Estado físico e proveniência

Acer A515-57, Alder Lake-P e Intel 8086:46A3, Tahoe 26.7.3 (25G342), Xcode 26.5 (17F42). Metal enumerou `Intel(R) TGL Unknown`, classe `MTLIGAccelDevice`, registry ID `0x100000606` nesta inicialização. O `kmutil` mostrou WhateverXe 0.9.0 `1F03B2CA-0E4E-30D7-9AE9-E377310115BB`, Compat 0.8.1 `FF6D035A-A77A-30B9-A30D-0193B1018C94` e Lilu 1.7.3 `38ACFA46-F60C-3795-B868-EF32F98C78ED`.

O inventário novo registra caminhos efetivos, arquitetura, UUID, hash, dependências e recibos de ajuda e versão para as ferramentas disponíveis. As etapas offline começaram por `metal` e `metallib`; `metal-tt` foi testado no caminho público e sua chamada ao tradutor nativo foi observada no modo verboso. A matriz usa `intelgpu-nt` e `applegpu-nt` diretamente. Os nomes de invocação são links para o mesmo executável `air-nt` nesta Toolchain. O plugin Intel explicitamente anunciado por `intelgpu-nt -i` é um Mach-O universal do pacote Metal e se identifica como backend opaco Bitcode Version 3902.

| Componente | Identidade |
|---|---|
| `adapter.dylib` observado na NGA-23 | UUID `ACCABA30-ECCA-3225-BABC-C5640BB0759C`, SHA-256 `86e952ba60f3ccabe555b6586e2445b21eaff2f76ba2a7b92054673f8cca382f` |
| Plugin offline `libMTLIGCCompilerPlugin.dylib` | UUID x86_64 `74E42470-C19F-341F-A72B-4715F4835080`, UUID arm64 `173CF03D-0D1A-3A7D-B59F-6C4E864AAA63`, SHA-256 universal `b6b75ea7b8ad79b3db4ea0f9245d24d5afa456e6ca857c633ece0fb0684cdab6` |
| ABI emitida pelo plugin offline | Exporta `MTLCompilerCreate` e `MTLCompilerBuildRequestWithSerializedBitcode`. Isso identifica a entrada pública do plug-in no binário inventariado. |
| Compilador 31001 histórico | O acervo registra o valor `31001` no caminho intermediário do driver e o upstream descreve o caminho direto em Monterey e Ventura. O backend offline medido nesta rodada anuncia `3902`. |

A consulta a commits, árvores públicas e uma amostra de 16 forks públicos de WhateverXe e WhateverXe-Graphics não recuperou os três arquivos indicados na proveniência de `e558ec659ee4bb014f54cd5379eb8913cfb0d64e`. O repositório de referência do JulioNectar em `24450b476d7ca025b83c85d7b8362caf3234d2f2` disponibiliza `macos/src/compiler-adapter.cpp` e `llvm-bridge.cpp`. O adaptador público liga o caminho serializado ao legado e fornece um helper que devolve módulo ICB nulo no cenário descrito de shaders comuns. A implementação é outra linhagem de código e seu helper não demonstra a tradução de ICB requerida aqui. A versão específica dos três arquivos do adaptador continua pendente de disponibilização pelo mantenedor. [Proveniência do payload](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/payload-provenance.json) · [Adaptador público de referência](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe/blob/24450b476d7ca025b83c85d7b8362caf3234d2f2/macos/src/compiler-adapter.cpp)

## Experimentos no tradutor

Os seis inputs usam o mesmo Metal IR original, a mesma função em cada par e os mesmos formatos de attachment. O campo documentado `support_indirect_command_buffers` muda de `false` para `true`. Compute usa `fillBatch`, cor usa `batchVertex` e `batchColor` em RGBA8, e depth-only usa `batchVertex` com `Depth32Float` e sem fragment function. Os casos compute e color também servem para gerar os archives offline. Uma saída só recebe classificação de fatia selecionada após o `metal-lipo -archs` encontrar o target exato. [Configurações de pipeline da Apple](https://developer.apple.com/documentation/metal/compiling-binary-archives-from-a-custom-configuration-script)

| Alvo | PSOs convencionais | PSOs com ICB | Observação |
|---|---:|---:|---|
| `intelgpu_icl_1x8x8r7` | 3 fatias | 3 fatias | Geração offline e inspeção da arquitetura |
| `intelgpu_kbl_gt2r4` | 3 fatias | 3 fatias | Geração offline e inspeção da arquitetura |
| `applegpu_g13g` | 3 fatias | 3 fatias | Controle offline Apple |
| `intelgpu_tgl` | Compute rejeitado | — | Nome rejeitado. Nenhum alvo Xe-LP na lista do plugin. |
| `intelgpu_adl` | Compute rejeitado | — | Nome rejeitado. Nenhum alvo Xe-LP na lista do plugin. |

O `metal-tt` completo também produziu o archive compute para os três alvos anunciados e recusou os nomes TGL e ADL. `metal-source --extract=metal-scripts --flatbuffers=json` não disponibilizou um script decodificado nos arquivos gerados por esta rota. Os artefatos comparados com `metal-lipo` possuem uma fatia GPU etiquetada; o controle `batch.metallib` possui AIR. Os executáveis offline de outras arquiteturas ficaram restritos à inspeção e à tentativa de admissão por URL, sem submissão de comandos de GPU no Acer.

### Estado materializado offline

`intelgpu-nt -save-temps -stop-after materialize` produziu arquivos intermediários com assinatura `AIRP` no par ICL para cada estágio. A inspeção registra tamanho, hash e assinatura de quatro bytes. Uma truncagem que preserva a assinatura também a satisfaz. Essa classificação identifica o marcador do formato e não valida a estrutura inteira ou sua capacidade de execução.

| Modo | Convencional | ICB |
|---|---:|---:|
| Compute | 88 bytes | 104 bytes |
| RGBA8 | 172 bytes | 216 bytes |
| Depth-only | 132 bytes | 172 bytes |

O campo ICB altera materialização e hashes antes do backend no controle ICL. O AIRP obtido dessa forma é um intermediate do tradutor offline. O estado de 216 bytes que o adaptador recusa em runtime é outra observação, e a coincidência de tamanho em RGBA8 não estabelece identidade entre as estruturas. O LLDB criou breakpoint pendente no tradutor e o macOS negou a anexação no lançamento. A captura dos estados privados aceitos e recusados no adaptador em uso permanece pendente. A próxima comparação exige uma build de desenvolvimento autorizada com pontos de gravação antes da validação e na entrega ao IGC.

## Comparação histórica

| Ambiente medido | Deployment | Triple AIR | Resultado offline |
|---|---:|---|---|
| Acer com Xcode 26.5 | 13.0 | `air64_v25-apple-macosx13.0.0` | 18 fatias selecionadas, duas rejeições de arquitetura |
| Acer com Xcode 26.5 | 26.0 | `air64_v28-apple-macosx26.0.0` | 18 fatias selecionadas, duas rejeições de arquitetura |
| Sequoia Intel com Xcode 16.4 | 13.0 | `air64-apple-macosx13.0.0` | 18 fatias selecionadas, duas rejeições de arquitetura |
| Tahoe Intel e arm64 com Xcode 26.6 | 26.0 | `air64_v28-apple-macosx26.0.0` | 18 fatias selecionadas e duas rejeições em cada runner |

O Xcode 26.5 mudando deployment serve como controle de formato emitido. A medição com o compilador antigo é o runner Xcode 16.4. Nesta operação os Xcodes 12–15 e um dispositivo Intel oficialmente suportado com controle positivo de archives permaneceram indisponíveis. As referências históricas a Big Sur, Monterey, Ventura e Sonoma foram preservadas no acervo. A comparação histórica atual usa as toolchains executadas e as evidências de proveniência anteriores. O workflow da revisão final concluiu os três jobs e reproduziu os seis tamanhos AIRP em cada runner. [GitHub Actions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50597892036) [Software presente em macOS 15 hospedado](https://github.com/actions/runner-images/blob/main/images/macos/macos-15-Readme.md) · [Canais oficiais de macOS](https://support.apple.com/pt-br/102662)

## Execução no Acer

O qualificador anterior foi recompilado em modo otimizado com warnings tratados como erros. Os testes de fallback passaram no Acer em dois processos por modo, 12 repetições cada. O compute verificou 128 palavras, cor 4096 pixels e profundidade 4096 amostras. O teste passou também na build instrumentada com ASan. As bibliotecas com deployment 13 e 26 executaram compute, cor e profundidade com resultados corretos. Para as duas versões, os PSOs ICB falharam em compute, fragment e vertex respectivamente com `CompilerError 2`.

A sonda `archive-url` observou o getter `targetDeviceArchitecture` na classe do dispositivo, exigiu o encoding observado `@16@0:8` e registrou valor nulo. O seletor de criação está em `impostor.dylib`. Entradas ICL, KBL, G13G, AIR-only, truncada/inválida e ausente retornaram `MTLBinaryArchiveDomain 4` antes de qualquer readback. O diferencial confirma que fornecer um arquivo offline não resolve a ausência do alvo. Rejeição específica de integridade na API Metal, cache hit e cache miss continuam sem prova na Xe-LP.

Os testes de classificação exercitam ausência de saída, fatia diferente, AIR-only, encerramento sinalizado, rejeição ordinária e timeout. A revisão independente reproduziu a distinção entre exit 124/200 e timeout real, verificou as 18 fatias e os seis recibos de materialização e corrigiu casos de coleta CI com artefatos parciais. A mutação que desliga apenas o bit ICB em compute falhou na comparação do par. O Clang Static Analyzer concluiu a análise de `tests/tgl_csb.cpp` sem diagnósticos. A suíte no commit final `1c08a80` registrou 298 aprovações e zero falhas, preservando os 297 testes da NGA-23 e acrescentando o teste do tradutor. Rodou `host_power_native` e aplicou ASan/UBSan aos testes C++ correspondentes. Os logs registram os modos opcionais sem insumos nesta execução. Replays verificados de `tgl_heap_depth_native`, `tgl_blit_copy_native`, `tgl_push_wait_native` e `tgl_h264_surface_pitch` passaram. O replay `display13_scanout_native` preserva as exigências de proveniência.

## RELEASE, escala e próxima ação

A RELEASE da operação é a ferramenta de espaço de usuário compilada e seus shaders de teste originais. A RELEASE de kernel da NGA-23 e a EFI privada existente foram verificadas por manifesto. `ocvalidate` 1.0.8 aprovou experimental e rollback com 545 arquivos verificados cada. A candidata `95D512AC-8560-3CC2-990A-D2F5EB6E95E5` e o rollback externo `BD9855B1-D713-3C7D-8885-DA05C8EC9480` continuam disponíveis no pacote NGA-23. Nenhuma mídia externa estava conectada na verificação e o Acer permanece no UUID inicialmente observado. O qualificador extraído rejeitou o UUID da candidata antes de iniciar os testes. Com o UUID em uso, executou os seis processos do fallback e registrou as dez observações de ICB e archive.

| Objetivo | Nível | Evidência |
|---|---|---|
| ICB compute, cor e depth-only na Xe-LP | N2 | Rejeições por etapa repetidas com duas bibliotecas AIR |
| Binary Archives no Acer | N2 | Alvo nil observado em runtime e abertura bloqueada antes da análise do arquivo |
| Laboratório de tradução offline | N4 | Configurações, fatias e comparações de materialização verificadas em execução controlada |
| Caminho indireto convencional | N5 | Readback numérico reproduzido fisicamente no Acer |

O próximo teste com potencial de desbloqueio é usar uma build autorizada do adaptador para registrar cada campo relevante do estado em runtime, com referências convencionais e ICB, e medir o contrato de saída no driver Xe-LP. O tradutor ICL/KBL funciona como controle de metadados. Para archives, usar primeiro um Mac Intel com ICL ou KBL de identidade confirmada e com `targetDeviceArchitecture` válido para executar criação, gravação, reabertura estrita em processo independente e readback. O passo de boot no Acer reutiliza o qualificador e o perfil de rollback NGA-23 quando houver mídia externa preparada. [Apple Metal Binary Archives](https://developer.apple.com/documentation/metal/metal-binary-archives)
