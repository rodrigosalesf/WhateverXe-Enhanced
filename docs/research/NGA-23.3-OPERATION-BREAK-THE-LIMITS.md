# NGA-23.3 — Operation Break the Limits

## Resultado

A NGA-23.3 entregou uma biblioteca de espaço de usuário que compila um programa Intel pela API OpenCL, exporta o binário executável e o reabre, em processo separado, na GPU do Acer. Os processos de compilação e de replay verificaram **768 palavras cada**. Uma chave incompatível e um arquivo corrompido foram rejeitados antes da chamada de admissão do binário. O cache é local, privado e vinculado à sessão de boot, à GPU, ao driver, ao código e às opções.

Os quatro contratos nativos Metal continuam no nível N2. O estudo dos kernels da NGA-23.2 localizou uma diferença de lowering. Os controles sem ICB em Ice Lake usam índices da tabela de bindings. As variantes ICB usam acessos A64 à memória global. O backend da Xe-LP também emitiu instruções A64 no executável OpenCL que funcionou no Acer. A capacidade física de endereçamento e a admissão de PSOs Metal pertencem a contratos diferentes. A confirmação da segunda depende da tradução do estado serializado e de metadados de execução aceitos pelo driver.

A branch `codex/nga23-3-break-the-limits` parte de `dd07638c880843ff4c3a8cc99a96fa07ab1453e3`. A branch anterior estava limpa e os quatro artefatos da NGA-23.2 passaram na verificação SHA-256. [Código experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-3-break-the-limits) · [Baseline NGA-23.2](NGA-23.2-OPERATION-GRAPHICS-DNA.md)

## Incidente e contenção

O sistema reiniciou às 05:19:29 de 20 de dezembro de 2026 (UTC−03). O relatório `Kernel-2026-12-20-051940.panic` registra timeout de comando de escrita do controlador NVMe no `kernel_task`, com `IONVMeFamily` na pilha. O `pmset` registrou `Darkwake Entry Failure panic` na recuperação. A amostra consultada do log unificado contém mensagens de inicialização da monitoração de watchdog, sem um disparo de watchdog gráfico ou um GPU restart observado no recorte. Esses dados identificam o erro reportado no NVMe e o contexto de energia. A causa subjacente da falha precisa de evidência adicional. O panic original permanece privado e seu SHA-256 é `aa57ed28606870370bf12da241afe9af7451f5de12e671812850651dfed115f6`.

O Acer continuava em Tahoe 26.7.3 (25G342), Xcode 26.5 (17F42), WhateverXe 0.9.0 UUID `1F03B2CA-0E4E-30D7-9AE9-E377310115BB`, Compat 0.8.1 e Lilu 1.7.3. O ID Metal mudou após o boot e foi enumerado como `0x10000061a`. As campanhas foram executadas com `caffeinate -i` temporário para evitar idle sleep durante os testes. O controle não impede uma suspensão solicitada pelo usuário ou por política externa.

O guard usa um lock por UID e registro GPU em localização canônica, independente de `TMPDIR`. O subprocesso conserva o descritor de lock. Cada etapa registra PID, hora, status e, quando aplicável, timeout ou interrupção, com flush e fsync. SIGTERM/SIGINT ou prazo excedido encerram o grupo da etapa e a campanha deixa de enviar novas solicitações. A execução tem limite por processo e os arquivos aceitos pelo compilador são limitados a 16 MiB de binário por programa. Matar o processo experimental não implica recuperar uma GPU travada.

## Ponte binária no Acer

`libwex_intel.a` separa o bridge de seu consumidor CLI. A admissão resolve o serviço por registry ID, sobe até a classe `IOPCIDevice` e verifica o fabricante PCI. A mesma identidade de registro é exigida ao selecionar o dispositivo OpenCL. Isso foi necessário porque o OpenCL do Acer reporta `CL_DEVICE_VENDOR_ID=0x1024500` embora `CL_DEVICE_VENDOR` seja Intel Inc. e a GPU seja Intel. O ID lógico de fornecedor OpenCL não pode ser tratado como PCI ID nesse provider. [Extensões OpenCL da Apple](https://developer.apple.com/opencl/)

| Etapa | Contrato observado |
|---|---|
| Compilação | `clCreateProgramWithSource`, `clBuildProgram`, tipo `CL_PROGRAM_BINARY_TYPE_EXECUTABLE`, readback de 64 palavras em cada uma de 12 rodadas |
| Exportação | `CL_PROGRAM_BINARIES` retornou 1.987 bytes. O envelope privado WEXCL soma tamanho, chave de compatibilidade e SHA-256. A publicação do arquivo completo recusa sobrescrita. |
| Replay | Processo independente recebe apenas programa binário, confere o envelope, chama `clCreateProgramWithBinary`, valida o status individual, completa o build e verifica as mesmas 768 palavras. |
| Negativos | A mutação de chave e a corrupção de payload retornaram código 3 antes da admissão do programa binário. |
| Escopo | Programa compilado e reutilizado no OpenCL do Acer. O comportamento interno de link/cache do runtime e os contratos de `MTLBinaryArchive` ficam fora do resultado. O checksum detecta corrupção e pressupõe cache local de origem confiável. |

O executável aceito pela API abriu um plist binário Apple com `clBinaryVersion`, `clBinaryData`, `clPlatformVersion` e `clBinaryDriver`. O payload contém registro Intel `CTNI` versão 1062, dispositivo 17, stepping 12, um kernel, ISA não preenchida de 464 bytes, heap de 640 bytes, heaps dinâmico/surface de 32/68 bytes e lista de patches de 852 bytes. Isso demonstra o produto real do provider OpenCL neste host. A interface OpenCL 1.2 e o replay binário são suportados pela API pública; os metadados de Apple Metal e os patch tokens privados de execução são um cruzamento de fronteira separado. [Intel Compute Runtime](https://github.com/intel/compute-runtime) · [Intel IGC](https://github.com/intel/intel-graphics-compiler)

## De onde vêm os 576 bytes do ICB

O analisador extrai `__TEXT,__compute` de seu segmento Mach-O e reconhece a tabela Apple que aponta para `CTNI`. Os limites do objeto, segmento, seção, nomes e heaps são validados antes de gerar recibos e extrair ISA de comparadores. O formato de registro 1062 foi corroborado com `SProgramBinaryHeader` e `SKernelBinaryHeaderCommon` públicos. Na saída Apple OpenCL o analisador identifica um envelope distinto. As listas de patches são medidas como spans opacos e não se interpreta a semântica de todos os seus tokens. [Layout de referência do IGC](https://github.com/intel/intel-graphics-compiler/blob/6751083ba7ed08d291038cacdba40440fd37671/IGC/AdaptorOCL/ocl_igc_shared/executable_format/patch_list.h)

| Variante de código Ice Lake | ISA útil sem ICB | ISA útil com ICB | Heap sem ICB | Heap com ICB |
|---|---:|---:|---:|---:|
| 0 | 336 | 656 | 512 | 832 |
| 1 | 240 | 384 | 384 | 512 |
| 2 | 248 | 328 | 384 | 512 |
| Total | 824 | 1.368 | 1.280 | 1.856 |

Na amostra os heaps de código crescem 576 bytes, dos quais 544 são ISA não preenchida e 32 são a diferença em preenchimento. Os três kernels mantêm tamanhos de heap dinâmico, surface e patch list. Os hashes das listas de patches e do heap dinâmico mudam. O hash do heap surface e o da seção de reflexão externa ficam iguais. Há portanto uma mudança de código e de conteúdo em metadados de tamanho igual.

O adaptador de inspeção carrega o IGA embutido em `libigc-tgl.dylib` somente após verificar SHA-256 `a27eaea380aee524a1972927cb44774da1affe0cea93e94c307927f38d41aaf4`. O IGA reportou `0.15.17-int (Feb 11 2022)`. O header recente do projeto produziu `IGA_VERSION_ERROR`. O header público contemporâneo `574378f2` tem opções de disassembly de 20 bytes e decodificou os sete kernels da amostra. A ferramenta apenas decodifica os bytes para a geração escolhida. [Header público contemporâneo](https://github.com/intel/intel-graphics-compiler/blob/574378f2ba14ae4f872c78b7e104228d904a337d/visa/iga/IGALibrary/api/iga.h)

- As três variantes ICL convencionais contêm mensagens para BTI 0 e 1. As três variantes ICB contêm leitura e escrita A64 à memória global.
- O kernel OpenCL Xe-LP fisicamente verificado também contém escritas A64. O código de Ice Lake ficou restrito à análise offline.
- O controle Metal com binding plano e o controle com argument buffer executaram 192 palavras cada. Ambos os pedidos ICB falharam na criação do PSO com `CompilerError 2`. Alterar a forma de binding pelo descritor público nessa amostra não resolveu a admissão.

## Fronteiras do adaptador, archives e kernel

No adaptador instalado, mesmo a entrada exportada `XeBuildUntranslated` chama `xe_serialized_state` antes de chegar ao backend. Os caminhos públicos de referência permitem localizar a transição de bitcode, mas não comprovam a conversão dos bindings ou dos metadados ICB de Xe-LP. No IGC instalado `CreateShaderCompilerAIR`, `CompileCSAIRFn` e `DeleteCSAIR` são exports distintos da interface pública IGA. O replay OpenCL usa a API pública de OpenCL e mantém aquelas funções privadas fora da integração. [Adaptador público de referência](https://github.com/JulioNectar/Hackintosh-XPS13Plus-IrisXe-Tahoe/blob/24450b476d7ca025b83c85d7b8362caf3234d2f2/macos/src/compiler-adapter.cpp)

A versão `31001` continua uma rota histórica. O filesystem ativo apresenta `GPUCompiler.framework/Versions/32023` e `Current -> 32023`. O perfil v0.4.6 do pacote preservado provê o comparador histórico de referências de biblioteca. Nenhum compilador histórico adicional foi substituído no host. Não foi obtida uma build de desenvolvimento autorizada com pontos de captura para os bytes privados de 216 bytes da solicitação Metal. O layout `CTNI` corresponde ao produto do backend observado, e não a esse estado de entrada.

`kern_host.cpp` contém a integração IOAcceleratorFamily2 e os hooks de display do baseline. O teste ICB desta operação para antes de qualquer submissão. A evidência aponta para o contrato de compilação e não revelou um requisito de correção no kernel nessa etapa. Nenhum Metal Binary Archive novo foi validado depois do alvo nil identificado nas fases anteriores. Os resultados OpenCL não demonstram o comportamento da factory ou de `failOnBinaryArchiveMiss` do Metal.

## Qualificação, integração e próximo teste

A suíte final registrou 301 aprovações, zero falhas e zero omissões obrigatórias. Os dois checks novos cobrem parsing de patch tokens e contenção. A execução iniciada enquanto a árvore ainda incluía um script sem registro falhou no teste estrutural do runner. A suíte foi repetida com o registro e passou. Depois dos ajustes finais, os três checks afetados foram repetidos isoladamente com sucesso. Os quatro replays exatos passaram e `display13_scanout_native` conserva a exigência de proveniência. A campanha isolada passou com ASan/UBSan, as três unidades C++ passaram pelo Clang Static Analyzer e os três jobs dos runners hospedados passaram na revisão `48f9db4`. [GitHub Actions](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50603619628)

O pacote de espaço de usuário inclui `libwex_intel.a`, a CLI, fontes, parser, decodificador e guard. Para reverter, encerre a campanha isolada e retire a biblioteca experimental do aplicativo que a vinculou. O cache é local e pode ser descartado pela aplicação. A EFI existente foi validada em disco com `ocvalidate` 1.0.8 e 545 arquivos por perfil. A candidata NGA-23 `95D512AC-8560-3CC2-990A-D2F5EB6E95E5` aguarda boot por mídia externa. O rollback experimental é o NGA-22 `BD9855B1-D713-3C7D-8885-DA05C8EC9480`. O teste nesta operação usa o UUID carregado `1F03B2CA-0E4E-30D7-9AE9-E377310115BB`.

| Objetivo | Maturidade |
|---|---|
| Metal ICB compute, cor e depth-only | N2. Compute com argument buffer permaneceu bloqueado no PSO. |
| Metal Binary Archives | N2. Factory/target compatível e prova Metal de hit/miss continuam pendentes. |
| Extração e diferenciação de produto Intel | N4. Validação de Mach-O, CTNI e disassembly em laboratório controlado. |
| Ponte Intel OpenCL e replay de executável | N5. Execução física com resultado correto em dois processos. |

O próximo teste precisa registrar o estado Metal original antes e depois da tradução em uma build autorizada do adaptador, usando o mesmo shader e alterando somente ICB. Isso é necessário para relacionar os campos de binding e os metadados do runtime ao lowering A64 observado. O controle ICL identifica uma consequência concreta esperada. O OpenCL Xe-LP confirma a possibilidade física de acessos A64, com seu próprio contrato de binding e execução.
