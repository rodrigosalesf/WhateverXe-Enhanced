# Análise estática e qualificação da integração 0.9.0

## Consolidação e limites de qualificação por SHA

A retomada confirmou a aprovação de `dc5825b6af74cbba98bd9956e4feedb929987208`
nas [CI843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044)
e [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153).
Durante a revisão, a branch avançou para
`ce93817a1cebeaf2edb623c8df6b4c81efffa454`. Suas correções e seus testes foram
preservados, incluindo o teardown TC e a admissão do painel opcional. O
complemento da transação de escrita do painel, descrito abaixo, exige um novo
SHA e resultados próprios. O [relatório final](FINAL-REPORT.md) e a
[matriz de testes](TEST-MATRIX.md) identificam a candidata efetivamente entregue;
aprovações anteriores não certificam automaticamente essa fonte.

### Instantâneo oficial de `ce93817a`, anterior ao complemento de painel

Consulta aos workflows e checks do GitHub em 15 de dezembro de 2026. Esta
seção preserva o estado observado antes da compilação do complemento; não
substitui o resultado posterior do SHA registrado no relatório final.

| Ferramenta / execução | Resultado verificado | Limite da conclusão |
|---|---|---|
| [Engineering Quality 753](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49476296355) e [754](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49476305048) | Sucesso nos seis jobs obrigatórios: CodeQL C++ e Python, Actionlint/Zizmor, Clang-Tidy/Cppcheck, benchmark e ThreadSanitizer. | Análise e execução no escopo de host; não são validação física de todas as rotas do kernel. |
| [Qodana 72](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49476296369) | Job de análise e publicação SARIF aprovados. | Mantido o escopo limitado de unidades de host; sucesso não implica ausência de findings em toda a kext. |
| [CI845](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49476296340) e [CI846](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49476304936) | Em andamento nessa consulta; auditorias HDMI já aprovadas. | Não se declara compilação final nem novo resultado Clang concluído com base nesse instantâneo. |
| [DeepSource `d89a29c2`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/d89a29c2-eadc-4ddd-8195-f11ac40a7664/) | C/C++ e Python reprovados; Secrets aprovado. | Estados confirmados no GitHub; não foi obtida uma exportação integral nem uma nova contagem de ocorrências desse run. |
| [CodeRabbit](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152311913188) | Neutral, com revisão limitada por rate limit. | Não constitui aprovação nem nova revisão completa. Os achados publicados antes foram conferidos individualmente. |
| PVS-Studio e OpenSSF Scorecard | Não executados nos workflows 753/754. | Condições opt-in preexistentes preservadas; não são contabilizados como aprovados. |

### Evidência confirmada de `dc5825b6`

As CI843/CI844 aprovaram os 13 replays nativos de display e as demais etapas
registradas em seus relatórios. [Engineering Quality 751](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197037)
e [752](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204087)
aprovaram os seis jobs obrigatórios em cada execução.
Os logs do [job Clang-Tidy/Cppcheck 752](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204087/job/152295064113)
preservam os controles negativos de branch clone e null pointer, que falharam
como exigido; não houve erro de projeto não suprimido nas oito unidades
examinadas. [ThreadSanitizer 752](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204087/job/152295064222)
aprovou os modos selecionados, incluindo `display13_surface_owner_tsan`.
[Qodana 71](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197034)
registrou zero problemas, mantendo `--fail-threshold 0` e a publicação SARIF.
Nenhuma dessas verificações de host representa cobertura integral do kernel.

O [DeepSource de `dc5825b6`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/1a68c438-9633-4a5d-bbea-9be37620fed0/)
manteve C/C++ e Python reprovados e Secrets aprovado. O histórico remoto
preservado abaixo registra **6.035 ocorrências C/C++ e 48 Python**, com notas
C/A/D/A/D. Essas contagens são atribuídas à observação registrada pelo
responsável pela revisão anterior; a presente consolidação confirmou os
estados dos checks e o [comentário oficial](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#issuecomment-7722748991),
sem repetir a inspeção da UI nem obter exportação integral. Não são uma
medição de regressões sobre a CI829 nem contagens do run de `ce93817a`.
O [CodeRabbit nesse SHA](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152298406657)
também terminou neutral por rate limit, sem constituir aprovação.

### Conferência dos diagnósticos Clang: CI829, CI840 e CI844

Os ZIPs foram conferidos por CRC e SHA-256. O artifact
[Clang CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16848596858)
tem SHA-256 `306d145b87bfddc43b0843b1ee69cfba9835491687bf10adcc1d4cecf7f6ae7a`;
o [CI840](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49465127570/artifacts/16845298130),
`59a6ac5de5639bf52b7c089cd30ffb6ff60594f7e2091c6ff935c5b17327cda5`;
o [CI829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913/artifacts/16827580471),
`d890b84a8a7f6eceaed1920448318f738bbc6b02228cd3f00efd20d2d66257ad`.

Os três plists internos da CI840 e da CI844 são byte a byte idênticos: dez
diagnósticos em `kern_xe.cpp`, zero em `kern_host.cpp` e `kern_start.cpp`.
A CI829 tem três diagnósticos e usa Apple Clang 17; CI840/CI844 usam Apple
Clang 21. Um diagnóstico persiste pelo hash exato, outro pela mesma operação
`Withdraw`; o antigo `EndSetup` não reaparece, e oito são recém-reportados.
A mudança de toolchain impede atribuir a diferença de contagem diretamente
à integração. A triagem individual permanece delimitada pelo caminho analisado:

| Caminho reportado na CI844 | Origem e avaliação |
|---|---|
| `display13FBInspectMemory` / `core.CallAndMessage` | Mesmo hash da CI829. A referência capturada pertence ao contexto estático; não foi demonstrado valor local não inicializado no argumento indicado. |
| `wrapAlderLakeNScanoutSetup` / retenção em `Withdraw` | Mesma operação reportada na base. O ramo retorna nulo, sem referência retida a liberar. |
| `adlnFreeScanout` / retenção em `Withdraw` | Novo local reportado com o mesmo contrato do helper; não justifica inserir um release artificial. |
| `trainTGLPanel` / `field` com port nulo | Caminho integrado; `tglTrainingPanel` recusa port nulo com sentinela 2 antes da indexação e das leituras. Não foi corroborado port nulo chegando ao consumidor. |
| `wrapDisplay13TCMode` / config nulo | A seleção da topologia rejeita config nulo e o short circuit antecede `config[0]`. Não é o defeito concreto de teardown identificado pela revisão. |
| `prepareDisplay13BootScanout` / deslocamento por `UINT32_MAX` | `display13PortReady` recusa o transporte inexistente da sentinela antes do deslocamento. O diagnóstico permanece registrado, sem supressão. |
| `Display13FBIRQIO::read` / endereço fixo | MMIO condicionado à associação do controller, lock e base válida. O caminho abstrato não comprova base inválida alcançável. |
| `processFramebufferCommon` / endereço fixo | Função idêntica à CI829, recém-reportada sob a toolchain nova; não atribuir a uma alteração dessa função. |
| `processTGLAccelerator` / memcmp de probe | Bloco preexistente sem guarda local explícita contra wrap da soma do endereço. Alcançabilidade com kmod válido não demonstrada: pendência de validação, não falso positivo incondicional. |
| `installDPChannelEqualization` / memcmp de imagem | Caminho integrado depende do endereço e tamanho válidos do kmod e da identidade dos símbolos/instruções. O analyzer propõe endereço que faz a soma resultar em zero; a alcançabilidade sob o contrato do loader não foi demonstrada. Não se declara ausência geral de erros de endereço. |

### Correções preservadas e complemento necessário da transação de painel

O teardown TC de `ce93817a` foi mantido integralmente. Quando a energia foi
perdida e a restauração ainda não readquiriu o PHY, a liberação exige ausência
do bit físico antes de devolver AUX e verifica novamente o estado depois.
Um bit reaparecido antes ou durante o reset é preservado, com leases retidas.
Os testes remotos cobrem cinco janelas de mudança, o retorno parcial de AUX e
o retry correspondente. Não se impõe perda definitiva a todo bit reaparecido:
uma tentativa de acquire pode ter escrito o próprio bit e falhado antes de
`active=true`. A perda real previamente observada continua bloqueante; o
retry válido da restauração permanece disponível. A proposta intermediária
que poderia limpar um bit alheio foi rejeitada e sua contraprova preservada.

A correção remota da admissão do painel opcional também foi preservada. A
revisão adicional identificou um caso mais restrito: uma escrita parcial ou
um retorno de sucesso sem os bytes completos pode deixar uma instrução de
chamada inconsistente. Desarmar a capacidade lógica do painel não restaura
essa instrução. O complemento de `SinglePathCalls::install` captura os bytes
originais, verifica o readback das duas chamadas e restaura os pontos já
tocados quando uma chamada ou a rota de lid falha. A restauração verifica a
identidade dos bytes antes de cada tentativa; bytes estrangeiros ou rollback
incompleto mantêm o startup compartilhado bloqueado. A entrada de lid também
é verificada se a instalação da rota falhar.

`display13_panel_transaction` exercita o helper de produção com apenas as
folhas de escrita e rota modeladas: sucesso, falha declarada, escrita parcial
silenciosa, falha de lid, bytes estrangeiros, rollback incompleto e novo retry.
Os controles válidos e de recusa de `display13_panel_paths` permanecem. Os
resultados locais e a qualificação Clang/macOS do novo SHA devem ser registrados
separadamente na matriz; os artefatos da CI844 não contêm esse complemento.

As demais correções e limitações estão em [REVIEW-CORRECTIONS](REVIEW-CORRECTIONS.md).
WebGL mantém a falha observada na VM e o controle comparativo com CI829,
conforme [WEBGL-QUALIFICATION](WEBGL-QUALIFICATION.md). Nenhum finding global
foi transformado em aprovação por essa triagem, nenhuma supressão foi
adicionada e nenhuma proteção do sistema foi flexibilizada. A validação física
no Acer continua necessária para promover a candidata.

## Histórico preservado das revisões anteriores


## Escopo e identificação da evidência

Este arquivo mantém seções históricas identificadas por revisão; o resultado
consolidado e os artefatos finais estão vinculados ao SHA publicado no PR #98.

Os resultados desta seção histórica pertencem à primeira candidata, commit `00a60f2669fcd6027dc4ecfba3bf62e1e92879f3`, e à base CI829, commit `964ef8aa7017d3be99557d0f02ef5356c80413d6`. Uma revisão posterior precisa de seus próprios resultados; estes runs não certificam automaticamente outro SHA.

A primeira revisão histórica não alterou fontes, exclusões de análise, severidades, resultados esperados ou critérios de aprovação. Os achados foram avaliados pelo caminho que realmente executa e pela consequência de uma falha. Ausência de findings em um escopo de host não significa ausência de problemas no kernel completo ou validação física.

| Ferramenta ou workflow | Resultado comprovado | Escopo e ressalvas |
|---|---|---|
| [Engineering Quality 739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130408) | Sucesso nos seis jobs obrigatórios | CodeQL C++ e Python; Actionlint/ShellCheck/Zizmor; Clang-Tidy/Cppcheck; benchmark; TSan. PVS-Studio e Scorecard não executados pelas condições opcionais preexistentes. |
| [Qodana 65](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130338) | Zero resultados no SARIF; gate `--fail-threshold 0` e publicação aprovados | Oito unidades de tradução de host. Não substitui a análise da kext compilada. |
| Clang analyzer da [CI829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913/artifacts/16827580471) | Três diagnósticos em `kern_xe.cpp`; zero em `kern_host.cpp` e `kern_start.cpp` | Os três são anteriores à integração e foram revisados individualmente abaixo. Não há, nesta revisão, um novo relatório Clang da candidata que autorize declarar seu resultado final. |
| [DeepSource Python, run 29484e9e](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/29484e9e-dad1-4927-99d7-2c8c03710a2b/python/) | A UI pública consultada pelo responsável pela integração mostrou **35 introduced / 18 resolved** | A UI avisou que usava o commit pai como baseline por ausência de contexto PR. O número não equivale a 35 regressões sobre a CI829. Não foi produzido export ou screenshot dessa observação. Esta triagem cobre os pontos explicitamente registrados abaixo e não inventa uma contagem por regra. |
| [Tahoe Intel qualification 8](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130455) | **Falha em WebGL1 e WebGL2; gate preservado** | Diagnósticos da VM com dispositivo Apple Paravirtual, sem carregar a candidata. Falha idêntica em runs anteriores do mesmo workflow. |

## Triagem dos achados Python

Os arquivos `tests/display13_scanout.py`, `tests/tgl_combo_aux_firmware.py` e `tests/tgl_edp_training_rate.py` são idênticos aos do [upstream 0.9.0](https://github.com/b00t0x/WhateverXe/tree/6a928354b034fa6f43eafba795d0293a6d8ea37c). As adaptações Enhanced em `tgl_vdenc.py` e `production_selection.py` preservam os contratos examinados. A origem upstream não dispensa a revisão; ela evita atribuir incorretamente esses padrões à resolução de conflitos.

| Achado e localização | Comportamento observado no código | Avaliação e decisão |
|---|---|---|
| `next(compile_targets(...))` e `next(...)` para encontrar `kern_xe.cpp`, em `display13_scanout.py`, `tgl_combo_aux_firmware.py`, `tgl_edp_training_rate.py` e `tgl_vdenc.py` | O gerador do build produz WhateverXe primeiro e AppleIntelTGLCompat depois. O arquivo requerido pertence ao primeiro alvo. Ausência do alvo ou da unidade lança `StopIteration` e termina o teste com falha; não produz sucesso ou usa um binário anterior. | Contrato estrito de fixture, não um caminho demonstrado de resultado falso. Não adicionar defaults que permitam prosseguir sem a compilação correta. Uma mensagem de erro mais específica seria melhoria de diagnóstico, não correção funcional exigida por este achado. |
| `next(locks)` em `display13_scanout.py` | Fornece identificadores únicos de lock dentro de um orçamento finito de 4.096 entradas. O wrapper `cb` captura exceções do callback e encerra o processo com código 96, evitando que uma exceção de callback seja ignorada pelo ctypes. | Exaustão reprova o replay. Não substituir por `None`, reciclar identificadores ou ampliar o orçamento para encobrir alocações inesperadas. Não foi demonstrado esgotamento no caminho esperado. |
| `next(options)` em `production_selection.function_definition` | Consome o operando de opções de saída de um comando `-cc1` que veio de `clang -###`. Uma lista truncada lança exceção; o processo falha e o runner não aprova a etapa. | Não há PASS silencioso demonstrado. Converter a exceção em `EvidenceError` poderia melhorar a mensagem, mantendo falha obrigatória. Não é necessário reescrever o parser apenas para satisfazer estilo. |
| `subprocess.run` sem `check=True` em `production_selection.py` e fixtures | Os resultados são examinados por `returncode`, `check_returncode()`, `single_frontend` ou pelo retorno final da etapa. O comparador precisa capturar stdout/stderr para explicar diferenças e insuficiência. O runner exige evidência `matched` além de retorno zero. | Tratamento explícito do resultado, não erro ignorado. Trocar indiscriminadamente para `check=True` mudaria o fluxo de diagnóstico. Falhas, ausência de observação ou evidência inválida continuam reprovando. |
| `git` resolvido pelo PATH em `tools/build.py:source_revision` | Comportamento já existente na CI829. Executa argumentos constantes com `shell=False`; falha do comando, árvore modificada, prefixo de subdiretório ou SHA inválido produzem `None`, não revisão inventada. O job de replay ainda compara a revisão e todos os hashes do manifest com o checkout. | A autenticidade depende do ambiente de build confiável, como as demais ferramentas. Fixar um executável Git confiável pode ser endurecimento futuro, mas não foi demonstrado um input externo novo ou falha introduzida pela integração. Não modificar o baseline de ferramentas para remover apenas um aviso. |
| Complexidade reportada de `build` e `run_job` | As decisões incluem ABI, análise separada, receipts, admissão de comandos, falhas de execução, cancelamento, timeouts, cleanup e evidência de compilação. | Métrica de manutenção, não prova de comportamento incorreto. Refatoração deve ser uma mudança separada com preservação desses contratos; não dividir funções apenas para reduzir o contador durante a integração. |
| `FirmwareReplay.__init__` não chama `Replay.__init__` | A subclasse instala deliberadamente um modelo de OpRegion/AUX diferente do replay de treinamento. Inicializa `product` e `callbacks_error` antes de usar os helpers herdados `callback` e `check_callbacks`; seus estados de controlador, porta, memória e bindings são próprios. | Chamar o construtor base instalaria outro conjunto de hooks/objetos e sobrescreveria o modelo. Não foi identificada dependência herdada sem inicialização no caminho usado. Extrair os helpers comuns seria refatoração possível, não uma correção necessária. |
| `Replay.patch` em `display13_scanout.py` lê mas não usa `count` | A folha de teste procura e substitui uma ocorrência. Os sites de produção observados desse caminho pedem `count=1` e validam bytes antes/depois, mas a folha não rejeita uma futura solicitação de cardinalidade diferente. | **Lacuna real de fidelidade da fixture**, sem evidência de defeito no driver atual. Merece uma melhoria específica descrita abaixo. Não deve ser classificada como validação de um patcher genérico. |

### Melhoria proposta para a folha de patch

A mudança tecnicamente justificada é tornar explícito o domínio que a fixture realmente suporta: exigir `count == 1` e comprimento positivo dentro do span admitido, antes de tocar a memória, e incluir casos negativos para cardinalidade diferente e tamanho inválido. Isso detectaria uma alteração futura de contrato que o stub atual poderia aceitar silenciosamente. Não é necessário implementar uma simulação completa do Lilu para os sites atuais, nem presumir a semântica genérica de `count`.

A proposta não será aplicada nesta rodada: trata-se de uma limitação da folha de teste, não de um defeito demonstrado no kernel. `display13_scanout_native` também continua bloqueado pela ausência dos originais fixados pelos hashes `c004fc1a…` e `bd1a21f5…`; não seria correto alegar replay nativo completo dessa mudança sem esses inputs. Os pins permanecem intactos. Uma futura verificação isolada da folha de teste deve ser rotulada como tal.

## Revisão dos três diagnósticos Clang preexistentes

O artifact da CI829 contém os caminhos completos do analyzer. As referências abaixo usam os nomes das funções para permanecer verificáveis após deslocamento de linhas.

| Diagnóstico CI829 | Caminho e prova inspecionados | Classificação |
|---|---|---|
| `core.CallAndMessage`, argumento não inicializado, chamada de `boundPipe(c.pipe, fb)` no lambda `finish` de `display13FBInspectMemory` | `c` é uma referência inicializada antes da criação do lambda para o objeto estático `display13FBPower`. O primeiro argumento é a referência ao array desse objeto; `fb` e `pipe` são parâmetros inicializados. O early return após controller nulo chama o mesmo lambda depois dessas inicializações. `Readout::status` possui inicializador `Unavailable`. | Aviso não corroborado pelo código: falso positivo na modelagem da referência capturada, sem objeto local indefinido correspondente ao argumento indicado. Preservar a evidência original, sem suprimir o checker. |
| `osx.cocoa.RetainCount`, retorno ignorado de `display13FBUpdateScanoutProof(..., Withdraw)` em `wrapAlderLakeNScanoutSetup` | O helper inicia `withdrawn=nullptr`; o ramo `Withdraw` altera apenas a prova/bit de recusa e não define um objeto de retorno. A chamada concreta retorna nulo. | Falso positivo de ownership: o analyzer atribui `+1` à função de retorno `IOService*` sem especializar esse ramo. Não existe referência retornada para liberar nessa chamada. |
| `osx.cocoa.RetainCount`, retorno ignorado de `display13FBUpdateScanoutProof(..., EndSetup)` no mesmo wrapper | O ramo `EndSetup` limpa owner/token quando coincidem e também preserva `withdrawn=nullptr`. Outros ramos do helper têm contratos distintos; isso não transforma `EndSetup` em produtor de referência retida. | Falso positivo de ownership no ramo concreto. Adicionar um `release()` artificial não corrigiria a lógica e poderia prejudicar outro contrato se aplicado indiscriminadamente. |

Os testes de ownership/publicação exercitam falhas de prova, revisão de backing, setup aninhado e exclusão de publicação com IRQ. Na candidata `00a60f2`, o job TSan de scanout passou nos modos normal/NDEBUG e detectou os dois mutantes semânticos em ambos os modos, quatro detecções. Isso sustenta a revisão de concorrência no modelo executado; não prova ausência de qualquer vazamento ou race no hardware.

## O que Engineering Quality e Qodana demonstram

Os oito arquivos examinados por Clang-Tidy/Cppcheck e Qodana foram `tgl_csb.cpp`, `xelp_queue_memory.cpp`, `e6_display_quality.cpp`, `xelp_flight_recorder.cpp`, `xelp_video_irq_host.cpp`, `display13_fb_surface.cpp`, `display13_power_efficiency.cpp` e `display13_dbuf_efficiency.cpp` em `tests/`.

Cppcheck não emitiu erros nessas unidades. Clang-Tidy não emitiu finding de projeto não suprimido nesse escopo; seus logs preservam os avisos de headers não pertencentes ao usuário e as exclusões NOLINT preexistentes. Os controles negativos falharam como exigido: branch-clone para Clang-Tidy e null dereference para Cppcheck. Nenhuma supressão foi acrescentada para obter esse resultado. O benchmark é de CPU e não constitui comprovação de ganho de desempenho da GPU.

Artifacts verificáveis: [Qodana/SARIF](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130338/artifacts/16842320387), [análise estática e negativos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130408/artifacts/16840941847), [ThreadSanitizer](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130408/artifacts/16842246529) e [benchmark](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130408/artifacts/16842121093).

## WebGL na VM: falha preservada e comparação histórica

Tahoe 8 executou em macOS 26.7.3/25G342, x86_64, Xcode 26.6, SDK 26.5. A GPU identificada foi **Apple Paravirtual device**, não Intel 8086:46A3. O workflow não carrega WhateverXe.kext.

WebGL1 e WebGL2 falharam ao criar seus contextos, com `context-lost`, estágio `context`, erro 37442, antes de clear/readback. Canvas2D passou. Os arquivos `webgl.stdout` são byte a byte iguais aos de [Tahoe 7, run 48453222499](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48453222499), no mesmo macOS/build, e [Tahoe 2, run 48435044168](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48435044168), em macOS 26.6.1/25G76. `webgl_probe.swift`, `webgl_probe.js` e `ci/tahoe_graphics.py` não mudaram entre Tahoe 7 e a candidata.

Não foi identificado um novo defeito concreto no probe. A evidência não permite atribuir a falha à kext não carregada, e tampouco autoriza declarar WebGL aprovado: **a falha permanece registrada e o gate não foi flexibilizado**.

Os demais estágios obrigatórios do diagnóstico terminaram: imagens CPU/Metal-context em 1080p/4K, PNG/HEIC, readback Metal obrigatório, observação de apresentação e coleta de contadores. Sete readbacks Metal verificaram seus pixels. Duas observações extras de `texture-getBytes` em textura shared registraram divergência em `(0,0)`, como já ocorria em Tahoe 2 e Tahoe 7; o probe já as tratava como observações não fatais. A análise de apresentação declara `bounded-observation-not-qualification`. Esses limites precisam acompanhar qualquer divulgação dos resultados. [Artifact Tahoe 8](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49458130455/artifacts/16842125669).


## Nova observação: revisão `ad4a419`

No commit `ad4a419bbe2d5cf9dc11e7ab2387a9cfe509c2ba`, [Engineering Quality 741](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49459716492) e [Qodana 66](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49459716546) passaram. A [qualificação Tahoe 9](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49459716610) repetiu a falha WebGL de VM descrita acima. Esses resultados continuam vinculados a esse SHA; a correção posterior de provisionamento exige seus próprios runs.

A UI pública do [DeepSource nesse SHA](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/f7fa157c-c5d6-47a5-ad18-172f4f291b76/cxx/) mostrou **6.029 apontamentos C/C++**, **49 Python** na navegação e **zero Secrets**. C/C++ e Python permaneceram reprovados; Secrets passou. O filtro C++ `Critical` retornou zero, e o filtro de categoria `Bug risk` retornou 2.476. O aviso de baseline do branch pai permaneceu presente. Essas contagens não representam uma medição confiável de regressões introduzidas sobre a CI829 e não são intercambiáveis com a contagem introduced/resolved do precursor.

Os exemplos visíveis incluíram recomendações sobre arrays C (`CXX-W2066`), estado global mutável de fixtures (`CXX-W2009`) e conversões de ponteiros/inteiros em condições booleanas (`CXX-W2065`). Sua existência não demonstra defeito de execução no kernel, nem permite classificar todos os milhares de apontamentos como falsos positivos. A triagem manual não foi exaustiva. O comando de cópia do relatório na UI falhou; portanto não se declara exportação integral dos apontamentos. Nenhuma exclusão, severidade ou status externo foi alterado para produzir aprovação.

A CI principal do precursor foi interrompida durante a preparação do LLVM porque o core mutável do Homebrew passou a exigir CMake 4.5.1, sem bottle Intel, e iniciou compilação da fonte apesar do CMake 4.4.3 instalado. A correção de infraestrutura fixa o snapshot oficial do core e exige bottle verificado no fallback de CMake; não remove dependências nem análises. A confirmação do plano real e da compilação pertence ao próximo workflow.


## Retomada RC1 em `46a3dd9`: achados efetivos e correções

O painel público do run `d82c750b-a283-458a-ba5e-e17ece09fa98` foi consultado
na retomada. Mostrou 6.036 ocorrências C/C++, 49 Python, zero Secrets,
zero C/C++ no filtro Critical e 2.478 no filtro Bug risk. O relatório geral
continuava C (Segurança A, Confiabilidade D, Complexidade A e Higiene D).
O aviso de baseline da branch pai permanece: esses totais não são uma contagem
confiável de defeitos novos contra a CI829. A exportação Copy as Markdown
falhou na UI; a triagem abaixo é delimitada, não uma exportação ou revisão
exaustiva de todas as ocorrências.

| Ocorrência | Classificação e evidência | Tratamento na correção final |
|---|---|---|
| `PYL-W0612`, `count` ignorado em `display13_scanout.Replay.patch` | Lacuna real da fixture importada: poderia aceitar silenciosamente um pedido com cardinalidade fora do contrato modelado. Não é defeito confirmado no patcher do driver. | Exigir `count == 1` e `0 < n <= size` antes de ler payload/target; seis testes independentes preservam match válido, limites, vizinhos e ausência de mutação na recusa. O novo modo é obrigatório na CI. |
| Falha `-11` em `tgl_combo_aux_firmware_native` e `dp_channel_equalization_native` | Incompatibilidade da fixture upstream com a publicação Enhanced de `WEXEnhancedFramebufferGate`: faltava a sobrecarga string de `IORegistryEntry::setProperty`. O binário exato da CI840 chama o slot 0x270; a tabela antiga provoca SIGSEGV, e o callback correto preserva os retornos e valores nos controles diagnósticos. | Acrescentar o slot derivado do SDK e callback que registra o valor real. Nenhum caminho do driver, hash de donor ou assertion anterior é removido. Os 13 replays completos devem passar na nova CI antes de declarar a correção qualificada. |
| `PYL-W0231`, construtor base de `FirmwareReplay` não chamado | A inicialização própria é deliberada e todos os helpers herdados usados foram examinados. O defeito concreto acima estava na cobertura do vtable, não na ausência de `super().__init__`. | Corrigir a fronteira faltante; não instalar o modelo de treinamento do construtor base sobre o modelo de firmware. |
| `PTC-W0063`, `next` em seleção de alvos/objetos de build | Ausência de alvo ou unidade produz falha explícita do processo, nunca PASS nem reutilização de binário anterior. O esgotamento do gerador de locks também termina a fixture com código 96. | Preservado; nenhum default que esconderia a ausência foi introduzido. |
| `PYL-W1510` em detecção `xcrun` de `test_runner_contract.py` | `returncode` é examinado imediatamente; indisponibilidade declara skip e o contrato requerido continua aplicável. | Sem erro ignorado demonstrado; preservado. |
| `CXX-W2066` e `CXX-W2009` em `display13_alt_boot_fixture.cpp` | Arrays de layout e estado mutável de uma simulação sequencial: exemplos visíveis não demonstram corrupção nem concorrência no kernel. Não se generaliza essa avaliação para os 6.036 achados. | Sem reescrita de ABI/layout para reduzir contagem. |
| `CXX-W2065` no mesmo fixture (`r % 4`, máscaras PLL, ponteiro de owner) | Conversões para bool intencionais, com guardas de limites/alinhamento e expectativa independente nos testes; não foi demonstrado defeito funcional nos pontos amostrados. | Mantidas; os testes continuam exercitando recusas e controles válidos. |
| Métricas de complexidade em replays e suítes E6 | Dívida de manutenção; não demonstra por si só falha do comportamento. | Refatoração ampla permanece fora da correção RC1. |

Os três diagnósticos Clang preexistentes permanecem classificados pela análise
de caminho acima; sua presença ou ausência deve ser conferida no artifact final.
Nenhum filtro, checker, severidade ou configuração de supressão foi alterado.
C/C++ e Python do DeepSource permanecem pendências externas enquanto seus gates
reprovarem; a triagem dos exemplos não transforma o resultado global em aprovado.

### Releitura dos artifacts Clang e retorno do DeepSource

Os ZIPs originais de Clang da CI829 e CI840 foram recuperados e seus digests
conferidos. A CI829 contém três diagnósticos; a CI840 contém dez, todos em
`kern_xe`, com zero em `kern_host` e `kern_start`. Um diagnóstico persiste pelo
hash exato e outro pela mesma operação de `Withdraw`; o aviso antigo de
`EndSetup` deixou de aparecer sem uma correção correspondente. Oito são
recém-reportados. O compilador mudou de Apple Clang 17 para 21, portanto o
aumento líquido de sete avisos não pode ser atribuído diretamente à integração.

A revisão individual examinou os caminhos e seus chamadores. Os casos de
retenção/desreferência dependem de contratos de retorno, bounds ou estado
imutável já verificados; não foi confirmado defeito funcional novo da
integração. Permanece uma lacuna preexistente de validação local em
`processTGLAccelerator`: falta um teste explícito de ponteiro não nulo antes
do `memcmp` do probe se a adição do endereço sofrer wrap. O bloco é idêntico
à CI829, e a alcançabilidade desse estado com um kmod válido não foi
demonstrada. Esse caso é uma pendência de validação, não um falso positivo
incondicional nem uma regressão comprovada. Nenhuma suppressão foi aplicada.
Os diagnósticos da compilação final devem ser comparados a esta evidência.

O [DeepSource de `8cff4cb`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/8aee8ed1-8f40-471b-9bc4-61068a402214/)
concluiu com 6.038 ocorrências C/C++, 49 Python e zero Secrets, mantendo as
notas C/A/D/A/D e a ressalva de baseline da branch pai. O filtro `PYL-W0612`
retornou zero, confirmando a remoção do achado de `count`. O novo helper de
teste recebeu `PYL-R0201` por não usar a instância: foi convertido em
`@staticmethod`, preservando os seis testes em execução normal e Python `-O`.
O total C/C++ continua uma pendência global não revisada exaustivamente; a
variação de dois apontamentos não foi tratada como prova de dois defeitos de
execução. A reanálise posterior precisa confirmar o novo SHA, sem reutilizar
uma aprovação ou um total de uma revisão anterior.

## Reanálise intermediária de `dc5825b` e correções da revisão

A [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153)
aprovou 290 modos da suíte principal, sem falhas nem omissões obrigatórias; 90
modos opcionais ficaram ignorados por requisitos/insumos ausentes nessa invocação. Os replays adicionais
têm relatórios próprios. Os 13 replays de display e o replay Media passaram,
assim como DEBUG/RELEASE, stack e integridade dos pacotes. Clang manteve dez
diagnósticos em `kern_xe.cpp` e zero nas duas outras unidades.

[Engineering Quality 752](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204087)
e [Qodana 71](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197034)
passaram nesse SHA. Os seis jobs obrigatórios de qualidade concluíram; PVS e
Scorecard permaneceram nas omissões opcionais preexistentes. Qodana e o relatório
real Cppcheck tiveram zero resultados no escopo selecionado.

O [DeepSource de `dc5825b`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/1a68c438-9633-4a5d-bbea-9be37620fed0/)
concluiu com 6.035 ocorrências C/C++, 48 Python e zero Secrets, mantendo C/A/D/A/D.
A redução de Python acompanha a correção do helper estático. A oscilação C/C++
entre revisões sem mudança de C++ não prova correções funcionais; o inventário
global continua pendente de triagem completa, sem suppressões.

A [qualificação Tahoe 14](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150)
confirmou novamente WebGL1/2 `context-lost` tanto na candidata quanto na CI829
exata no mesmo job/VM. Os outros contratos obrigatórios passaram nos dois braços.
A falha permanece visível; essa comparação não carrega a kext nem prova WebGL no
Acer. Veja [WEBGL-QUALIFICATION](WEBGL-QUALIFICATION.md).

A revisão CodeRabbit retornou depois dessa compilação e revelou dois defeitos
funcionais de integração: teardown Alt não restaurado e admissão de painel
com instalação parcial. Ambos foram reproduzidos e corrigidos, além das lacunas
de fixtures descritas em [REVIEW-CORRECTIONS](REVIEW-CORRECTIONS.md). A CI844 não
qualifica essas alterações posteriores: a nova candidata exige todos os gates
novamente, com resultados e limitações separados no relatório final.
