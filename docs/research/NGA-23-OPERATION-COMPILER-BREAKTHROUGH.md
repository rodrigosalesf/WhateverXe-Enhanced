# NGA-23 — Operation Compiler Breakthrough

## Resultado

No Acer, a GPU Intel 8086:46A3 executou compute, render em cor e render depth-only por comandos Metal indiretos convencionais, com argumentos gerados pela própria GPU. A biblioteca Metal foi compilada offline e carregada em processos independentes. Os quatro contratos nativos continuam bloqueados. Os testes localizaram as rejeições de ICB na validação de estado serializado do adaptador e a de Binary Archives na resolução da arquitetura-alvo.

O Acer i5-12450H rodava Tahoe 26.7.3 (25G342), Xcode 26.5, Lilu 1.7.3, AppleIntelTGLCompat 0.8.1 e WhateverXe 0.9.0, UUID `1F03B2CA-0E4E-30D7-9AE9-E377310115BB`. Metal enumerou `Intel(R) TGL Unknown` como `MTLIGAccelDevice`, registry ID `0x100000606` nesta sessão. A base do código é a NGA-22 `0765eeb`. A candidata NGA-23 está preparada para teste por mídia externa. A execução física aqui usa o driver já carregado.

## Inventário e proveniência

Usei `dyld_info` para metadados das imagens em cache e `dwarfdump`, `codesign` e SHA-256 para binários disponíveis em disco. O inventário JSON registra disponibilidade, símbolos selecionados, dependências e identidade por imagem. A leitura do cache forneceu UUID e metadados, sem um hash individual de cada imagem. ICL e KBL são comparadores de ABI. O binário TGL, o adaptador, o impostor e IGC foram observados no payload ativo.

| Imagem no Acer | UUID x86_64 | SHA-256 do arquivo |
|---|---|---|
| `adapter.dylib` | `ACCABA30-ECCA-3225-BABC-C5640BB0759C` | `86e952ba60f3ccabe555b6586e2445b21eaff2f76ba2a7b92054673f8cca382f` |
| `impostor.dylib` | `8FEB8CAC-1337-3563-80A5-2C8C1ED02FA4` | `cd415a30e111d9ad48e6dd1936d848c1e809821aa3770c93ae7c759a4454567c` |
| `libigc-tgl.dylib` | `1C2D8C61-BDCE-3451-8B25-4A58DB8CFC90` | `a27eaea380aee524a1972927cb44774da1affe0cea93e94c307927f38d41aaf4` |
| `AppleIntelTGLGraphicsMTLDriver` | `2B849E57-AC6A-3216-A67B-38E080603585` | `7ae02fe7b6df6e708db1d2670589a46ada45cac1b21c20d7750d9412d5c7a3c3` |
| Metal | `6F93BBF4-F2EA-3F4B-904D-1E907FAF705A` | Cache |
| `libGPUCompiler.dylib` | `7D5D33D1-2A62-34E3-B15E-DC647BA5CE44` | Cache |
| `libGPUCompilerImpl.dylib` | `0F3041E5-6D10-3198-BADA-E17E01BDCA35` | Cache |
| ICL Metal | `298157D9-63D0-37A4-8ED0-985F44C0B242` | Cache |
| KBL Metal | `C3E90EC8-4EA0-3D6F-A7AE-CB87D5AE2BFC` | Cache |

O SHA-256 do adaptador corresponde ao publicado pelo projeto de origem. O repositório do instalador referencia `tools/xe/compiler/{adapter.c,serialized.c,native-air.h}` em `e558ec659ee4bb014f54cd5379eb8913cfb0d64e`. As tentativas de obter esses arquivos pelas rotas públicas consultadas retornaram HTTP 404. O contrato abaixo deriva do binário identificado. [Proveniência do payload](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/payload-provenance.json) · [Fontes e assinatura do instalador](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/SOURCES.md)

### Matriz histórica e comparadores em CI

| Sistema | Evidência disponível | Limite |
|---|---|---|
| Big Sur | Histórico do upstream descreve plugin nativo | Sem teste de driver nesta operação |
| Monterey e Ventura | Histórico do upstream descreve caminhos diretos específicos e alternativa pelo compilador nativo 31001 | Sem teste de driver nesta operação |
| Sonoma | Histórico registra transição para contrato serializado do sistema | Sem execução física nesta operação |
| Sequoia 15.8.3 (24H241) Intel | Xcode 16.4, metalfe 32023.620, ICL `3CE65211-C431-3CEF-9BDA-70020AAF5784`, KBL `58EDE4D7-7D15-338E-8BC8-86E99DA30910` | Inventário e compilação offline |
| Tahoe 26.7.3 Intel hospedado | Xcode 26.6, metalfe 32023.883, Metal, GPUCompiler, ICL e KBL com UUIDs iguais aos do Acer | Inventário e compilação offline |
| Tahoe 26.7.3 arm64 hospedado | Xcode 26.6, metalfe 32023.883, Metal arm64e `1B6C61DC-EFAF-308F-8030-20FC996404DA` | A presença de caminhos no recibo não indica disponibilidade de uma imagem Intel executável |
| Tahoe 26.7.3 Acer | Inventário do payload TGL, reprodução diferencial e readback na Xe-LP | Pilha instalada identificada acima |

Os três jobs publicaram inventário, hashes AIR e metadados de compilação. Os recibos do laboratório registram UUIDs da plataforma e não incluem binários de sistema. O Xcode 16.4 produziu `air64-apple-macosx15.0.0`. As ferramentas Tahoe produziram `air64_v28-apple-macosx26.0.0` para MSL 2.0–2.3. Esses triples descrevem o módulo AIR. A arquitetura privada exigida pelo archive segue outro contrato. [Execução do GitHub Actions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50596160395)

## Cadeia e ponto de rejeição

A compilação offline emite AIR e o `metallib` agrupa as funções. Na criação do PSO a hipótese consistente com a evidência é que o driver legado e o GPUCompiler fornecem o estado serializado da etapa para o adaptador Xe, que valida o estado antes de chamar o backend IGC e devolver o resultado ao driver Intel. O PSO comum confirma a execução do caminho de controle. As referências `0xe03` e `0x14bc` a `xe_serialized_state` no adaptador antecedem as chamadas ao compilador. As referências abaixo são relativas ao Mach-O inventariado.

| Contrato no Acer | PSO de controle | PSO com ICB, síncrono e assíncrono | Ponto de rejeição |
|---|---|---|---|
| Compute | Criado | `CompilerError 2`, `Xe compiler unsupported compute state` | Etapa 3, referência `0x117b` |
| Render RGBA8 | Criado | `CompilerError 2`, `Xe compiler unsupported fragment state` | Etapa 2, referência `0x111e` |
| Render depth-only, sem fragment function | Criado | `CompilerError 2`, `Xe compiler unsupported vertex state` | Etapa 0, referência `0x1081` |
| Binary Archive | Biblioteca e PSOs comuns utilizáveis | `MTLBinaryArchiveDomain 4`, `This legacy driver has no target architecture for binary archives` | `_archiveForLegacyDevice`, ramo de erro `0xd66` |

O adaptador admite estado de tamanho `0xd8`, opção zero e um modelo restrito para cada etapa. No modelo compute a região `0x04…0xd6` é zero e o sufixo `0xd7` vale 1. Para vertex há verificações distintas de `0xd4` e `0xd7`. Para fragment há outra comparação de modelo e o campo `0x68` admite 1, 2, 4 ou 8. A diferença entre cor e depth-only confirma que existe uma rejeição independente da etapa de fragmento. O breakpoint do LLDB no cliente controlado ficou pendente. Os bytes exatos que diferem em cada entrada ICB e os campos de saída necessários para executar o comando seguem sem comprovação.

Para archives, o despacho de `newBinaryArchiveWithDescriptor:error:` resolve para `impostor.dylib` com encoding Objective-C `@32@0:8@16^@24`. O seletor `targetDeviceArchitecture` resolve para Metal com encoding `@16@0:8`. A inspeção estática identifica a chamada a esse seletor no ramo do dispositivo Intel e o retorno nulo leva à rejeição antes da existência de um archive. A sonda observou as implementações por metadados Objective-C e chamou a API pública de criação. O tipo de objeto, o descritor completo e o caminho de serialização para um alvo compatível continuam abertos. [Metal binary archives](https://developer.apple.com/documentation/metal/metal-binary-archives) · [Metal indirect command buffers](https://developer.apple.com/documentation/metal/indirect-command-buffers)

## Implementação e provas físicas

O código da NGA-23 inclui MSL, executável Swift, comparação reproduzível, inventário e qualificação pós-boot. Um kernel escreve dois registros de dispatch e dois de draw em um buffer com rastreamento de hazards do Metal. Os encoders seguintes consomem esses registros pelo caminho de argumentos indiretos. A CPU compara o resultado depois da conclusão do command buffer. Os testes usam shaders originais. [Branch experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-compiler-breakthrough)

| Modo | Controle e observação |
|---|---|
| Compute | 128 palavras verificadas com sentinelas fora das regiões processadas |
| Cor | 4096 pixels RGBA8 verificados por posição |
| Profundidade | 4096 amostras float verificadas a `1e-6` |
| Carregamento offline | Mesmo SHA-256 `63756378c431c74b0dac20684160f66edfd03aadab6c0bccc90ffb783bf76b62` em seis processos, com criação dos PSOs em cada processo |
| Negativos | Repetições zero saem com código 2 e biblioteca inválida sai com código 1 e `MTLLibraryErrorDomain Code=1` |

Cada modo passou 12 repetições em cada um de dois processos. A primeira sonda depth-only também detectou falha na referência direta com uma variante de shader. A referência passou depois que a profundidade passou a derivar do vertex ID e o teste adotou a comparação `.less`. Entre MSL 2.0 e 2.3 no Acer, o IR original muda versão e metadados como framebuffer fetch, com as mesmas instruções das funções da amostra. Os recibos `msl-*` registram os controles e o diferencial ICB nas quatro versões.

A tradução para comandos indiretos é uma integração de espaço de usuário para os workloads demonstrados. O aplicativo ainda emite a quantidade conhecida de chamadas e deixa a GPU preencher os parâmetros. A biblioteca offline preserva o artefato de entrada para compilar PSOs separadamente entre processos. Em MSL 2.0, 2.1, 2.2 e 2.3, os três controles executaram corretamente e os três ICBs foram rejeitados. O modo archive da sonda mede criação. O qualificador em `8d6e034` também executa `archiveWrite`, `archiveRead` e `archiveMiss` em processos distintos, reutilizando a sonda estrita do repositório. Os três testes chegaram à criação do archive com a mesma chave e retornaram `MTLBinaryArchiveDomain 4` no Acer. A escrita foi bloqueada antes da serialização e, portanto, o teste de cache miss não chegou à consulta de uma entrada.

## Antirregressão, RELEASE e rollback

A suíte padrão registrou 297 aprovações, incluindo `host_power_native`, com ASan e UBSan nos testes C++ correspondentes. Os quatro replays adicionais com entradas verificadas passaram (`tgl_heap_depth_native`, `tgl_blit_copy_native`, `tgl_push_wait_native` e `tgl_h264_surface_pitch`). `display13_scanout_native` continua com dependências pendentes. Os logs incluem a lista de omissões do runner. A compilação Swift passou com warnings tratados como erros e o teste físico foi repetido em build instrumentada com ASan.

| RELEASE x86_64 | UUID | SHA-256 |
|---|---|---|
| WhateverXe 0.9.0 | `95D512AC-8560-3CC2-990A-D2F5EB6E95E5` | `495a3b5fcb0bb7e3b55b5ccdbcf9ed39e6375040a54801ec93cebb1faff41e52` |
| AppleIntelTGLCompat 0.8.1 | `2E0533E7-2C56-39E7-858B-8D3B95F08281` | `882307de9fbfd7d6b460edb2638b732d41156d867dabb6554cb0d84aaa713c34` |

A RELEASE carimba `ed070eb7f9bb1183beebed0a23b953be3b134604`. As fontes de kernel coincidem com a NGA-22. O commit `60320e8` aprimora a coleta AIR no CI e o teste negativo. O pacote contém manifesto e análise do orçamento de pilha. A cópia privada da EFI troca o WhateverXe do perfil experimental e inclui o perfil NGA-22 anterior como rollback de mídia, UUID `BD9855B1-D713-3C7D-8885-DA05C8EC9480`. `ocvalidate` 1.0.8 aprovou os dois perfis e 545 arquivos de cada perfil foram verificados pelos manifestos. A EFI interna permanece a opção primária de retorno. A qualificação só atribui os resultados à candidata depois de comparar o UUID do kext carregado pelo `kmutil`. O controle com UUID incorreto foi rejeitado antes dos testes. O teste do qualificador com o UUID da pilha em uso executou os controles e saiu com código 1 devido aos bloqueios nativos. A candidata ainda aguarda boot físico autorizado.

Artefatos locais da operação incluem a RELEASE, a EFI privada com rollback, ferramentas com fontes e biblioteca de teste, logs e manifesto SHA-256.

## Classificação e continuidade

| Objetivo | Nível | Evidência e condição de avanço |
|---|---|---|
| ICB compute nativo | N2 | Ponto de rejeição identificado. Falta PSO e execução por ICB. |
| ICB render nativo | N2 | Rejeição da etapa fragment localizada. Falta PSO e readback por ICB. |
| ICB depth-only nativo | N2 | Rejeição de vertex localizada sem fragment function. Falta draw por ICB e readback. |
| Binary Archives nativos | N2 | Ramo de target nulo identificado. Faltam criação, serialização, reabertura com cobrança de cache miss e execução em processo independente. |
| Argumentos indiretos gerados na GPU | N5 | Compute, cor e profundidade integrados na sonda e repetidos fisicamente com controle numérico. |
| Biblioteca Metal offline | N5 | Mesmo artefato carregado em processos independentes e executado na Xe-LP. |
| RELEASE NGA-23 | N3 | Compilada, empacotada e validada em disco. |

O próximo experimento nativo é obter uma build de desenvolvimento do adaptador com código-fonte autorizado, registrar estado aceito e rejeitado por etapa em um processo de teste e comparar com a semântica de binding e execução da Xe-LP antes de alterar a tradução. Para archives, o controle deve usar um dispositivo Intel que aceite um alvo e percorrer criar, adicionar, serializar, reabrir, exigir hit com `failOnBinaryArchiveMiss` e fazer readback. Alterar apenas a seleção de arquitetura não demonstra equivalência. O backend Intel upstream e as implementações i915 servem para avaliar execução e requisitos de memória, exercendo contratos diferentes dos privados de Metal. [Intel Graphics Compiler](https://github.com/intel/intel-graphics-compiler) · [Linux i915](https://docs.kernel.org/gpu/i915.html)

O próximo teste no Acer é iniciar a EFI experimental em mídia externa preparada e rodar `nga23_post_boot.sh` com o UUID da RELEASE, os binários `nga23_compiler` e `metal_features` e o registry ID daquela sessão. O procedimento completo acompanha o pacote de ferramentas. Os níveis nativos permanecem condicionados à criação e ao readback, e estabilidade prolongada requer campanha própria.
