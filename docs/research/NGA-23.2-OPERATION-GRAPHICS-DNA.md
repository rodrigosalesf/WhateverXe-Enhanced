# NGA-23.2 — Operation Graphics DNA

## Resultado

O caminho experimental agora materializa um pipeline em AIRP, valida sua estrutura e compara a semântica observada com o descritor original. O próprio tradutor da Metal Toolchain aceita os bytes aprovados e a biblioteca Metal como entradas separadas. Esse caminho emitiu **18 fatias** para os alvos Ice Lake, Kaby Lake e Apple G13G. TGL e ADL foram rejeitados antes do replay.

No Acer, um runtime Swift isolado executou compute de um buffer pelas rotas direta, indireta e de preferência ICB, com **768 palavras verificadas por rota**. A preferência tentou ICB e selecionou dispatch indireto convencional somente após a rejeição conhecida na criação do PSO. As três variantes que exigem ICB falharam. Render ICB, depth-only ICB e Binary Archives continuaram bloqueados. A intervenção modifica o caminho offline de compilação e a seleção de execução do processo experimental. O adaptador instalado, a kext e frameworks em uso mantêm sua identidade.

A branch `codex/nga23-2-graphics-dna` parte de `1c08a806288c05dd029118cacdba40440fd37671`. A base física é Acer A515-57, Intel 8086:46A3, Tahoe 26.7.3 (25G342), Xcode 26.5 e registry ID `0x100000606`. O driver carregado tinha UUID `1F03B2CA-0E4E-30D7-9AE9-E377310115BB`, com Compat 0.8.1 e Lilu 1.7.3. [Branch experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-2-graphics-dna) · [Baseline NGA-23.1](NGA-23.1-OPERATION-COMPILER-RESURRECTION.md)

## DNA dos instaladores

Foram adquiridos os **15 PKGs publicados** em dez tags, de v0.1.0 a v0.4.6. Cada download foi confrontado com o tamanho e SHA-256 da API de releases. A extração foi feita com `pkgutil --expand-full`, a lista externa com `xar -tf` e a assinatura externa com `pkgutil --check-signature`. Nenhum script foi executado. Um manifesto por pacote registra arquivos, tamanho, hash, links simbólicos, identificadores de bundles e marcas de scripts. O inventário deduplica **223 imagens Mach-O** por hash e registra arquiteturas, UUIDs, dependências e metadados de assinatura. Para os compiladores e drivers selecionados registra também load commands, imports e exports. Os recibos distribuídos contêm metadados derivados. [Releases do upstream](https://github.com/b00t0x/WhateverXe-Graphics/releases) · [Proveniência v0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/payload-provenance.json)

| Geração | Organização ou diferença comprovada |
|---|---|
| v0.1.0 | O adaptador ainda aparece nos subpacotes por sistema. Inclui plugin Big Sur separado. |
| v0.2.0 | O adaptador passa para o subpacote Common e continua separado dos runtimes de cada sistema. |
| v0.3.0–v0.4.5 | Mesmo SHA-256 do adaptador Common nas tags disponibilizadas. A geração v0.4.0 troca o impostor Tahoe e Sequoia separadamente. |
| v0.4.6 | Common mais um de Big Sur, Monterey, Ventura, Sonoma, Sequoia ou Tahoe, conforme `Distribution`. A alternativa AutoPkg guarda assets por sistema nos recursos do script. |

No pacote padrão v0.4.6, `Distribution` restringe Big Sur a 11.7.11+, Monterey a 12.7.6+, Ventura a 13.7.8+, Sonoma a 14.8.9+, Sequoia a 15.8.x e Tahoe a 26.7.x dentro da regra publicada. Os `preinstall` consultados barram conflitos com kexts nas extensões de sistema. Os `postinstall` reúnem kexts em `/Library/Extensions` e invocam `kmutil` para reconstruir o AuxKC. O PKG externo v0.4.6 reportou `no signature`. O adaptador interno reportou a cadeia Mod em `codesign -dvv`; isso identifica a assinatura embarcada e não equivale à verificação de confiança do pacote inteiro. [Fontes e assinatura do upstream](https://github.com/b00t0x/WhateverXe-Graphics/blob/85767abfcebaa200b4fee22a1a198d08c9bdb1b0/docs/SOURCES.md)

| Arquivo | UUID observado ou SHA-256 | Correspondência |
|---|---|---|
| `adapter.dylib` | `ACCABA30-ECCA-3225-BABC-C5640BB0759C`, `86e952ba60f3ccabe555b6586e2445b21eaff2f76ba2a7b92054673f8cca382f` | Common v0.4.6 igual à cópia em disco |
| `impostor.dylib` | `8FEB8CAC-1337-3563-80A5-2C8C1ED02FA4`, `cd415a30e111d9ad48e6dd1936d848c1e809821aa3770c93ae7c759a4454567c` | Tahoe v0.4.6 igual à cópia em disco e provedor observado do seletor de archive |
| `libigc-tgl.dylib` | `1C2D8C61-BDCE-3451-8B25-4A58DB8CFC90`, `a27eaea380aee524a1972927cb44774da1affe0cea93e94c307927f38d41aaf4` | Mesmo binário nos cinco perfis Monterey–Tahoe e igual à cópia em disco |
| Driver Metal TGL | `2B849E57-AC6A-3216-A67B-38E080603585`, `7ae02fe7b6df6e708db1d2670589a46ada45cac1b21c20d7750d9412d5c7a3c3` | Tahoe v0.4.6 igual à cópia em disco |
| `libMTLIGCCompilerPlugin.dylib` offline | UUID x86_64 `74E42470-C19F-341F-A72B-4715F4835080`, arm64 `173CF03D-0D1A-3A7D-B59F-6C4E864AAA63` | Plugin da Metal Toolchain, anuncia versão de bitcode 3902 e exporta entrada serialized |

Comparar o hash de um arquivo em disco estabelece proveniência de instalação. A observação do seletor via metadados Objective-C estabelece o provedor de archive naquele processo. A cadeia de compilação inferida no baseline continua consistente com as mensagens atribuídas ao adaptador e com a execução do caminho convencional. A operação não capturou os argumentos da chamada interna ao IGC naquele serviço.

### Cadeia observada

```mermaid
flowchart LR
  App[Aplicativo Metal] --> Metal[Metal e dispositivo Intel]
  Metal --> GPUC[GPUCompiler / GPUCompilerImpl]
  GPUC --> Adapter[Validação serializada do adaptador]
  Adapter --> IGC[Backend Intel TGL]
  IGC --> Driver[Driver Metal Intel]
  Driver --> Accel[IOAccelerator e accelerator TGL]
  Accel --> Xe[Xe-LP]
  WEX[WhateverXe e TGLCompat] --> Accel
  App --> Archive[Impostor: Binary Archive]
  Archive --> Target[Getter de arquitetura em Metal]
  Target --> Nil[Arquivo bloqueado: alvo nil]
  Script[Descritor mtlp-json] --> AIRP[Materialização AIRP]
  AIRP --> Gate[Verificador da NGA-23.2]
  Gate --> Offline[Tradutor offline: ICL, KBL, G13G]
```

As setas da cadeia online resumem dependências, pontos de rejeição e limites de intervenção reunidos na NGA-23. O caminho de submissão convencional foi observado no Acer. O AIRP offline é entregue ao tradutor em processo próprio. É uma fronteira diferente do estado de 216 bytes do adaptador instalado. [Cadeia e referências estáticas NGA-23](NGA-23-OPERATION-COMPILER-BREAKTHROUGH.md)

## Contrato AIRP implementado

A leitura segue a representação FlatBuffers observada, com offset de raiz, vtables por tabela, strings referenciadas e vetor de attachments. As verificações incluem tamanho, alinhamento, limites dos campos, referências adiante, sobreposição, strings inválidas, perfil de raiz e coerência entre estados vertex e render. Os campos interpretados foram comparados com o mesmo descritor e a mesma biblioteca usados na materialização. A verificação rejeita campos fora do subconjunto, alias e shape malformados, e divergência de estágio. [Internals do FlatBuffers](https://flatbuffers.dev/internals/) · [Configurações de pipeline da Apple](https://developer.apple.com/documentation/metal/compiling-binary-archives-from-a-custom-configuration-script)

| Campo no formato observado | Experimento isolado |
|---|---|
| Compute options, slot 5 | Sinalizador ICB. Perfil cresce de 88 para 104 bytes na amostra. |
| Compute options, slot 0 | Restrição de múltiplo da largura de execução. |
| Vertex options, slot 14 e render options, slot 13 | Sinalizador ICB aparece nos dois estados de render. |
| Render options, slots 1, 2 e 4, respectivamente | Rasterização desabilitada, alpha-to-coverage habilitado e amostragem 4×. |
| Render options, slot 9 | Vetor de attachments. O controle RGBA8 usa valor 70. |
| Render options, slot 10 | Campo de profundidade distingue Depth16Unorm 250 de Depth32Float 252. |

As medições de RGBA8 foram 172/216 bytes e as de depth-only 132/172 bytes para convencional/ICB. O analisador mostra o delta semântico com `--compare`. A verificação opera no subconjunto de pipeline único. Os tamanhos não estabelecem equivalência com a estrutura privada do runtime. Também comparei a saída do backend ICL antes do empacotamento e nas fatias finais. Na amostra compute, a seção `__compute` passou de 15.456 para 16.032 bytes ao ligar ICB, com SHA-256 diferente. A seção `__reflection` manteve 400 bytes e o mesmo SHA-256. O diferencial demonstra efeito na saída de código offline, sem servir como prova de execução física.

Em `--validated-airp`, a primeira etapa chama o tradutor até a materialização. A segunda aceita somente um AIRP verificado e chama o backend com `-N verified.airp batch.metallib`. A compilação comum com JSON segue disponível como opção explícita da ferramenta anterior. O modo validado interrompe a operação quando o materializador rejeita a arquitetura ou produz dados incompatíveis. Um teste com backend simulado garante que os bytes rejeitados não chegam a essa segunda chamada. A revisão independente também exercitou mutações reais de compute, cor e profundidade.

## Runtime compute e contrato de ICB

`ComputeRuntime.swift` usa `MTLComputePipelineDescriptor` para selecionar a rota. O shader mínimo tem um buffer de saída, um comando pretendido e uma fórmula de referência dependente do índice. As sondas estritas testam herança do pipeline e do buffer, binding explícito e a variante de largura de execução. As referências direta e indireta executaram 12 rodadas de 64 palavras. A rota `prefer-icb` tenta o PSO ICB primeiro e só recompila sem a exigência de ICB quando recebe `CompilerError 2` com o diagnóstico específico já atribuído ao adaptador. A rota alternativa gera os parâmetros de dispatch em um kernel anterior no mesmo command buffer. Os erros posteriores de codificação e execução são propagados. A seleção pode ser desativada usando `direct` ou `indirect`, e as opções `native-*` não passam pelo fallback.

Os três pedidos ICB mínimos pararam na criação do PSO. Comandos render RGBA8 e depth-only na sonda anterior também permaneceram com as rejeições de fragment e vertex. O caminho anterior de argumentos indiretos continuou funcional nos testes de compute, cor e profundidade. A verificação numérica e as sondas com ASan foram executadas no dispositivo Intel, no processo isolado. A reprodução da rejeição em um único binding reduz a hipótese de que o problema se resume à quantidade de bindings da sonda anterior. [Metal, suporte a ICB no PSO](https://developer.apple.com/documentation/metal/mtlcomputepipelinedescriptor/supportindirectcommandbuffers)

## Arquitetura-alvo e limites históricos

A sonda de metadados identificou `MTLArchitecture` e `MTLTargetDeviceArchitecture` no próprio Metal. A segunda classe expõe `cpuType` e `subType` de 32 bits, `driverVersion` de 64 bits, `versionCombined` e `MTLTargetDeviceArchVersion` com encoding `SCC`. As assinaturas e a imagem proprietária dos métodos foram registradas. A presença da classe e de setters descreve o objeto, sem confirmar valores válidos para Alder Lake ou a origem de uma instância compatível. Nenhuma factory ou construtor privado foi invocado.

Abrir os novos resultados ICL, KBL e G13G pelo seletor de archive no Acer reproduziu o getter `nil` e `MTLBinaryArchiveDomain 4`. O arquivo não atingiu a prova de hit/miss e nenhuma fatia de outra GPU foi executada. O controle nativo de Mac Intel continua indisponível. [Apple Metal Binary Archives](https://developer.apple.com/documentation/metal/metal-binary-archives)

Nos adaptadores históricos v0.1.0, v0.2.0, v0.3.0 e v0.4.6, os símbolos de criação e de build serializado aparecem ao lado dos diagnósticos das três etapas. No v0.4.6 foram observados os caminhos `GPUCompiler.framework/Versions/31001/Libraries/libLLVM.dylib` e `libGPUCompiler.dylib`. Eles fornecem uma referência concreta ao compilador direto histórico. Nenhum dos 15 payloads continha a fonte específica `adapter.c`, `serialized.c` ou `native-air.h`. A referência pública do JulioNectar tem uma ponte LLVM para bitcode 3902 e um helper que devolve módulo ICB nulo no controle convencional. Essa linhagem fornece um comparador de serializer e ABI, com lacunas para ICB. O catálogo oficial consultado listou versões completas de Monterey, Ventura e Sonoma. Os payloads históricos desta operação vieram dos PKGs upstream. A consulta ao Xcode 14 redirecionou ao login da Apple. Os Xcodes 12–15 e uma build autorizada do adaptador para capturar os estados online continuam pendentes. [Ponte LLVM pública](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe/blob/24450b476d7ca025b83c85d7b8362caf3234d2f2/macos/src/llvm-bridge.cpp) · [Intel Graphics Compiler](https://github.com/intel/intel-graphics-compiler) · [Intel Compute Runtime](https://github.com/intel/compute-runtime)

## Qualificação e continuidade

A suíte ampla teve 299 aprovações, zero falhas e nenhuma omissão obrigatória. Os 298 checks anteriores foram preservados e a operação acrescentou o check de AIRP. As duas verificações Python afetadas foram repetidas isoladamente em `dd07638`, após o ajuste de recusa de descritores de estágios distintos. Os quatro replays exatos passaram com os insumos de referência. Os três jobs do workflow final reproduziram as 18 fatias do modo validado. O Clang Static Analyzer concluiu a análise de `tests/tgl_csb.cpp` sem diagnósticos. [GitHub Actions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50600306248) As exigências de proveniência de `display13_scanout_native` permanecem. As ferramentas, manifestos, metadados derivados, hashes e logs físicos acompanham a RELEASE de espaço de usuário. A EFI experimental da NGA-23 e o rollback NGA-22 continuam sendo os perfis disponíveis para qualificação externa. A NGA-23.2 não exige uma nova EFI.

| Objetivo | Nível |
|---|---|
| ICB nativo compute, cor e profundidade | N2. Rejeição reproduzida e hipótese de binding reduzida no compute. |
| Binary Archives | N2. Classe e tipos da interface observados; alvo em runtime ainda nulo. |
| Replay AIRP validado | N4. Alteração real do caminho de compilação offline com replay e testes positivos e negativos. |
| Runtime experimental de compute convencional | N5. Seleção e readback físico na Xe-LP. |

A próxima alteração de driver exige capturar o estado de runtime em build de desenvolvimento autorizada antes e depois do adaptador, usando o kernel de um binding como entrada conhecida. Assim será possível testar uma tradução que preserve binding, estado de comando e metadados de linker em vez de substituir campos por um template. Para archives, o controle necessário é um Mac Intel com alvo inicializado, capaz de gravar, reabrir, exigir hit/miss e executar com readback.
