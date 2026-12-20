# NGA-23.6 — Operation Prometheus

Base reconciliada `be027444e9a977606ca913aba0bd256b100c7da6`. A implementação de `WexMetalContracts` e os qualificadores são de espaço de usuário. Tahoe 26.7.3 (25G342) no Acer 8086:46A3 executou a WhateverXe `95D512AC-8560-3CC2-990A-D2F5EB6E95E5` e a Compat `FF6D035A-A77A-30B9-A30D-0193B1018C94`. A instalação principal continua na NGA-23. [Código do candidato](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga23-6-operation-prometheus)

| Objetivo | Estado anterior | Implementação realizada | Evidência física | Estado final |
|---|---|---|---|---|
| ICB nativo | Bloqueado | Cliente liga PSO tipada ao alocador Metal e exige execução, sincronização, reset, regravação e readback | Controle direto validou 32 palavras. A rota nativa parou na alocação | Execução N2 no Acer, implementação N3 |
| Binary Archives | Bloqueado | Qualificador implementa criação, serialização, reabertura estrita, readback, rejeição diferencial e controle de imutabilidade em processos distintos | `MTLBinaryArchiveDomain 4` na criação, sem arquivo gerado | Ciclo positivo compilado e pendente de uma GPU que anuncie alvo válido |
| Tradutor PSO | Pendente | Requisitos tipados viram descritor Metal e são conferidos pela reflexão da PSO, dimensões, tipos e recursos | Dois processos por layout, cada um com 64 palavras e 16 sentinelas. As duas variantes ICB receberam `CompilerError 2` | N5 para o contrato público de compute. Tradução do estado privado de 216 bytes ainda pendente |
| Alocador ICB TGL | Pendente | `NativeComputeICB` gerencia um objeto Metal real, slots, retenção, validação, reset e isolamento após timeout | O driver instalado retornou nil | N4 para validações de entrada e N3 para o ciclo positivo compilado, bloqueado abaixo da API |
| WhateverXe.kext | Sem mudanças recentes | Mantida a base reconciliada | Métodos de compilação e criação falham antes de exigir uma nova operação de kernel | Sem alteração de kext |

## O que passou de evidência a código

A API `ComputePSO` descreve um kernel com uma saída UInt32 plana ou indireta por argument buffer. O código valida dispositivo, estágio, índice, tipo e ID do membro através da reflexão, propaga a intenção ICB ao descritor sem alternar de rota e prepara o binding e declara o uso refletido. O Acer apresentou data size 4 e alinhamento 4 no binding plano. Para o argument buffer, a estrutura refletida tem tamanho 8 e alinhamento 32 na entrada da função, com ponteiro interno UInt32. O teste rejeitou layout errado, ID errado, função ausente e faixa de memória inválida. O consumo nativo aceita somente o contrato plano no índice 0 e a largura exata validada pela PSO. [Reflexão de pipelines Metal](https://developer.apple.com/documentation/metal/mtlcomputepipelinereflection)

O alocador é estrito e sua implementação pode ser executada em um dispositivo com alocação real. A análise estática da imagem ativa `AppleIntelTGLGraphicsMTLDriver`, UUID `2B849E57-AC6A-3216-A67B-38E080603585`, SHA-256 `7ae02fe7b6df6e708db1d2670589a46ada45cac1b21c20d7750d9412d5c7a3c3`, confirma que o método de alocação atual retorna zero sem chamada ao kernel. Resolver essa etapa exige uma implementação de alocação/submissão utilizável no runtime TGL. Corrigir a PSO por si só não produz um ICB. [Contrato público de ICB](https://developer.apple.com/documentation/metal/encoding-indirect-command-buffers-on-the-cpu)

O controle positivo de archives exige um cache gerado pela própria GPU, sucesso de `failOnBinaryArchiveMiss` no descritor serializado e, para o descritor ausente, rejeição estrita seguida de execução válida sem a opção. O protocolo compara a integridade do arquivo e exige PIDs distintos. O código da rejeição estrita é registrado para diagnóstico. Um MacBookPro16,2 físico com pilha nativa é candidato a controle Intel, ainda sem resultado nesta campanha. O runner virtualizado anterior tinha dispositivo Metal, mas a serialização falhou com arquitetura-alvo nula. O caminho Xe-LP ainda precisa de um alvo de archive próprio e aceito pelo compilador/runtime. [Ciclo de archives Metal](https://developer.apple.com/documentation/metal/creating-binary-archives-from-device-built-pipeline-state-objects) · [MacBookPro16,2](https://support.apple.com/en-la/111339) · [Controle virtualizado anterior](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49824548784/job/153517032335)

## Diferencial Metal Toolchain

O Xcode 26.5 (17F42) gerou IR, AIR e bibliotecas Metal no host. A matriz cruzou ICB e a exigência de múltiplo da largura de execução, com quatro descritores por alvo e validação estrutural do AIRP intermediário. Oito resultados para ICL/KBL continham a slice solicitada. As oito tentativas de TGL/ADL terminaram com alvo desconhecido durante a materialização nesse toolchain. Os recibos separam erro de compilação, timeout, processo abortado e ausência de saída.

| Mudança isolada | ICL | KBL |
|---|---|---|
| Ativar ICB | ISA mudou nas três variantes. Tamanhos 336→656, 240→384 e 248→328. Payloads de tags 17/25/38 mudaram | ISA mudou nas três variantes, com os mesmos tamanhos de 376, 248 e 232. Payloads de tags 17/25 mudaram |
| Ativar múltiplo de largura | Mudança verificada no AIRP, ISA e payloads preservados na amostra | Mesmo resultado |
| Reflexão do driver | Bytes preservados nos quatro contrastes | Bytes preservados nos quatro contrastes |

Esses são comparadores offline. Mostram que a reflexão externa idêntica e o tamanho da ISA não bastam para estabelecer equivalência. O passo de compilador restante é obter uma build instrumentável autorizada do adaptador que exponha a requisição real do serviço Metal, estabelecer a equivalência semântica dos bindings e metadados ICB e produzir um executável correto para Xe-LP. As referências do DeepSeek e os parsers existentes orientaram a separação entre AIRP offline e estado de runtime.

## Integração e distribuição

O pacote x86_64 para macOS Tahoe contém os três executáveis, biblioteca estática e interface Swift, os shaders de teste e o procedimento reversível. As ferramentas de inspeção e as imagens locais do sistema foram usadas para reprodução e proveniência. O pacote leva somente o código e os workloads construídos no projeto. WexComputeCommands da NGA-23.5 segue disponível para o caminho convencional, fora da classificação nativa.

A operação foi coordenada pelo agente principal com Toolchain, Archives e Allocator em paralelo. Omega fez a revisão independente, incluindo uma integração de cliente com a biblioteca estática. A revisão ajustou o uso de recursos pela reflexão, a geometria da PSO nativa, a classificação das rejeições e a execução do qualificador extraído. Nenhuma consulta ao FreeLLMAPI Bridge foi realizada.


## Regressão e CI

A suíte em conjunto com as reexecuções focalizadas cobriu 302 modos padrão e o replay de host, totalizando 303 aprovações distintas. As 302 aprovações reconciliadas da NGA-23.5 foram reproduzidas. A execução inicial de VDEnc parou por caminhos ausentes do SDK e dos headers Lilu no novo worktree. O replay passou após apontar aos mesmos insumos usados na operação anterior. Os quatro replays obrigatórios passaram com as imagens de proveniência exigida.

Compute, RGBA8 e profundidade passaram em 24 repetições cada no controle Metal. A biblioteca recompilada permaneceu idêntica à NGA-23.5. A ponte OpenCL verificou 768 palavras na compilação e no replay em processo independente, com rejeição dos negativos. WexComputeCommands passou nos dois bindings. AddressSanitizer executou os controles da PSO e a validação de host do ICB. Os dois jobs hospedados Intel passaram. O job hospedado arm64 estava em estado `queued` quando o recibo foi fechado. A verificação local também aprovou o typecheck arm64 das três ferramentas. [CI do candidato](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50646387267)
