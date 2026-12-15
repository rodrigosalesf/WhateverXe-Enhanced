# Análise estática e qualificação da integração 0.9.0

## Revisão complementar de `9791ff8`

O [review 6357230303](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#pullrequestreview-6357230303),
publicado pelo CodeRabbit em 15/12/2026, examinou `9791ff82db167e87904dbe1584d430c7dcbd6bfb`
e terminou como `COMMENTED`, com três achados Minor. O sucesso do check indica
a conclusão da revisão; não é aprovação sem ressalvas.

- [4934313842](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4934313842):
  o controle `insufficient` do observer agora exige o arquivo de evidência,
  igualdade com o relatório consumido e os campos específicos da fonte não observada.
  Um fallback em memória do runner não satisfaz essas assertions.
- [4934313829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4934313829):
  [TEST-MATRIX.md](TEST-MATRIX.md#reproduzir-as-observações-do-csv) passa a identificar
  os quatro ZIPs originais e o procedimento para recuperar suas 4.992 observações.
- [4934313819](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4934313819):
  os quatro registros históricos do DeepSource abaixo passam a citar os statuses
  da revisão correspondente; o comentário geral mutável deixa de sustentar notas históricas.

Essas correções afetam o teste e a documentação. Os resultados da CI854 abaixo
continuam vinculados a `77e94e9`; a validação da correção posterior é registrada
no [PR #98](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98) com seu próprio
SHA e seus workflows. O modelo interno utilizado pelo serviço CodeRabbit não
foi informado.


## Qualificação oficial da fonte `77e94e9`

Esta seção se refere a `77e94e9217e7854c480b68229769d369e4f6367b`, árvore
`f1e93f2f6e47606abc418115d4a697b7a37a7c14`, filho de `660a5f2`. O diff
publicado altera somente a fixture de training frontend e dois documentos;
a produção permanece idêntica à correção TC de `660a5f2`. A fixture utiliza
o tipo real `Mode`, preservando os controles de comportamento e de mutação
registrados em [REVIEW-CORRECTIONS.md](REVIEW-CORRECTIONS.md).

Todos os resultados e artifacts desta seção foram recuperados das próprias
execuções de `77e94e9`. A identidade da produção com o antecedente não foi
usada para transferir aprovações entre SHAs. O sucesso dos jobs de host, o
estado dos serviços externos e a validação física continuam separados.

As referências DeepSource abaixo usam os statuses específicos de cada SHA e o
run correspondente. O [comentário geral do bot no PR](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#issuecomment-7722748991)
é mutável: na consulta de 15/12/2026, já indicava `964ef8a...9791ff8`.
Seu texto atual não comprova os intervalos nem as notas das revisões históricas;
por isso essas notas não são atribuídas aos quatro runs somente por esse comentário.

| Ferramenta / execução | Resultado oficial de `77e94e9` | Escopo e limites |
|---|---|---|
| [Engineering Quality 761](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650062) e [762](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559) | Workflows aprovados, com seis jobs obrigatórios concluídos com sucesso em cada run. | CodeQL C++/Python, Actionlint/Zizmor, Clang-Tidy/Cppcheck, benchmark e ThreadSanitizer. Não equivalem à aprovação integral da kext ou do hardware. |
| [Clang-Tidy/Cppcheck 762](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/job/152336309007) | Cppcheck XML com zero erros; oito relatórios Tidy sem diagnóstico de projeto não suprimido. Os controles negativos branch clone e null pointer foram detectados. | Ubuntu LLVM 18.1.3 e Cppcheck 2.13.0. Filtros de headers e supressões preexistentes continuam registrados, incluindo dois diagnósticos NOLINT no recorder e seis em surface. |
| [Clang analyzer da CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853763745) | Etapa concluída com sucesso, **dez diagnósticos em `kern_xe.cpp` e zero em `kern_host.cpp`/`kern_start.cpp`**. | Os dez hashes nativos, metadados e caminhos correspondem aos da CI844/CI840; somente coordenadas do relatório diferem. Sucesso da execução não significa zero avisos. |
| [ThreadSanitizer 762](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/job/152336308894) | CSB/recorder e publicação de scanout aprovados em normal/NDEBUG, com quatro detecções de mutantes semânticos. | GCC 13.3.0. O report seleciona um modo obrigatório aprovado, `display13_surface_owner_tsan`; 383 modos estão `not_selected`, com zero falhas e zero omissões obrigatórias. |
| [Qodana 76](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650066) | Análise e publicação aprovadas; SARIF principal e oito unidades com zero resultados. Gate `--fail-threshold 0` confirmado no log. | QDCLC 2026.3.482; metadata interna contém o `revisionId` completo de `77e94e9`. Escopo de host, sem extrapolação para todo o driver. |
| [CodeQL](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152336640292) | C++ e Python aprovados; o check publicado informa ausência de novos alertas no código alterado pelo PR. | `build-mode: none`. Não se declara zero findings em todo o repositório. |
| [Artifact security da CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16854054097) | Job aprovado; Trivy 0.76.2 não reportou findings no escopo executado. | Gate `vuln,misconfig` com severidades HIGH/CRITICAL. O JSON não contém `Results`; o SBOM tem zero componentes reconhecidos e zero vulnerabilidades listadas. Não constitui auditoria integral da kext ou de suas dependências. |
| [DeepSource `d5c01f61`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/d5c01f61-b9c0-408e-868c-1c783956ee9c/) | **C/C++ e Python reprovados; Secrets aprovado.** Os [statuses de `77e94e9`](https://api.github.com/repos/rodrigosalesf/WhateverXe-Enhanced/commits/77e94e9217e7854c480b68229769d369e4f6367b/status) vinculam estes três resultados ao SHA e ao run indicado. | Não foi obtida exportação integral nem contagem global nova. Os totais históricos 6.035/48 e os comentários de `bc6e2ab` não são contagens deste run. |
| CodeRabbit de `77e94e9` | Nenhum check, review ou comentário inline de origem nessa revisão foi observado. | O PR permanece draft; o [aviso anterior do bot](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#issuecomment-7722730018) informa a ausência de revisão automática de drafts. O último review concluído é de `bc6e2ab`, com achados e estado `COMMENTED`, sem aprovação transferida. |
| PVS-Studio e OpenSSF Scorecard | Não executados nas EQ761/762. | Condições opcionais existentes preservadas. Não são contabilizados como aprovados. |

Foram conferidas as oito unidades de host: `tgl_csb.cpp`,
`xelp_queue_memory.cpp`, `e6_display_quality.cpp`, `xelp_flight_recorder.cpp`,
`xelp_video_irq_host.cpp`, `display13_fb_surface.cpp`,
`display13_power_efficiency.cpp` e `display13_dbuf_efficiency.cpp`, em
`tests/`. Avisos excluídos pelo escopo e diagnósticos NOLINT não foram apagados
dos artifacts para declarar sucesso.

No TSan, `halt_on_error=1`, propagação de erro e os logs dos controles
normais/NDEBUG foram conferidos conjuntamente com o resultado dos jobs. Os
mutantes `refusal_before_irq_lock` e `warm_disabled_admitted` foram detectados
nas duas variantes. O benchmark contém cinco famílias e 45 entradas com
repetições e agregados, sem erros registrados; não mede desempenho da GPU.

### Clang da kext: comparação própria da CI854

O artifact `Clang-analysis` da CI854 pertence à fonte `77e94e9`, com origem,
tamanho, SHA-256 e CRC auditados. Os três plists e `analysis-summary.json`
foram comparados aos próprios membros desse ZIP. A toolchain é Apple Clang
21.0.0 (`clang-2100.1.1.101`), a mesma das CI840/CI844.

O pareamento individual exige checker, contexto, arquivo e hash nativo. Os
dez diagnósticos mantêm também descrição, categoria, tipo, estrutura e ordem
dos eventos, profundidades e arquivos dos caminhos, após retirar suas
coordenadas. A tabela de arquivos é idêntica, assim como a quantidade de
`ExecutedLines` por arquivo em cada diagnóstico. Nenhum diagnóstico foi
acrescentado ou removido frente à CI844 ou à CI840; as diferenças verificadas
nos dez relatórios são coordenadas. Isso não altera os limites da triagem
histórica dos avisos nem demonstra ausência geral de defeitos.

| Checker | Função/caminho identificado na triagem histórica | Linha CI844 | Linha CI854 | Hash nativo preservado |
|---|---|---:|---:|---|
| `unix.cstring.NullArg` | `trainTGLPanel` → `field` | 64 | 64 | `0254cbb5cdae041eeb10c20bcfcb5022` |
| `core.FixedAddressDereference` | `Display13FBIRQIO::read` | 5286 | 5286 | `201c4ec5b97571b321c9ca29f3d69109` |
| `core.CallAndMessage` | `display13FBInspectMemory` / lambda `finish` | 5688 | 5691 | `cd4e5c9167a857a5cf9ffe8d8146254c` |
| `core.NullDereference` | `wrapDisplay13TCMode` | 7478 | 7482 | `4e7148ec275a57ba5c5a4d11799dd0b7` |
| `core.BitwiseShift` | `prepareDisplay13BootScanout` | 9572 | 9543 | `f3dbd2a9e82d1e5c08464f84fe38f5da` |
| `osx.cocoa.RetainCount` | `wrapAlderLakeNScanoutSetup` / `Withdraw` | 10188 | 10160 | `862388ef8a81270fe83b85e4cd223dd4` |
| `osx.cocoa.RetainCount` | `adlnFreeScanout` / `Withdraw` | 10259 | 10231 | `2d38e290c93fc16dbe2b409fc06bca8f` |
| `unix.cstring.NullArg` | `processTGLAccelerator` | 13031 | 13003 | `306881e25afc979a2a7d910cf1353971` |
| `unix.cstring.NullArg` | `installDPChannelEqualization` | 14273 | 14245 | `dfa7c5c20d652d77936fecadde2c2e4c` |
| `core.FixedAddressDereference` | `processFramebufferCommon` | 14378 | 14350 | `460bef47614f06b9ada10bea8fec364d` |

As posições são de `kern_xe.cpp`, exceto `field`, em
`kern_display13_fb_memory.hpp`. Nos dois casos cuja localização principal
permaneceu igual, outras coordenadas do caminho foram deslocadas. O CSV e o
JSON de evidências preservam as colunas, os arquivos e os hashes SHA-256 dos
caminhos completos e normalizados.

`kern_host.plist` e `kern_start.plist` são byte a byte idênticos aos da CI844,
ambos com SHA-256
`0c15fa311047df9a7fb6d9604ea96f509fb0795d087f42d6249c60fbc836a47c`.
O SHA-256 de `kern_xe.plist` da CI854 é
`5efc9bf92cb5e72baf1b943837dc62d3f6fb096aa4175174cb20f368e079ae6f`;
seus bytes diferem, enquanto os dez diagnósticos normalizados permanecem
iguais.

A comparação com CI829 continua delimitada pela mudança Apple Clang 17 → 21.
Um hash nativo persiste exatamente. A associação histórica de outro aviso à
operação `Withdraw` é mantida como triagem anterior; o pareamento automático
conserva os dois possíveis antecedentes no mesmo contexto, sem inventar uma
escolha. Os oito avisos então recém-reportados já estavam na CI840 e não são
novidades da CI854. Não houve diferença concreta além de coordenadas que
exigisse nova triagem funcional frente à CI844. Permanecem os limites dos
casos de endereço em `processTGLAccelerator` e `installDPChannelEqualization`:
sua alcançabilidade não foi demonstrada e eles não são classificados como
falsos positivos incondicionais. Nenhum checker ou aviso foi suprimido.

### Segurança dos pacotes: resultado e cobertura da CI854

O artifact `Artifact-security`, também vinculado a `77e94e9`, registra Trivy
0.76.2. O [workflow dessa fonte](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/77e94e9217e7854c480b68229769d369e4f6367b/.github/workflows/ci.yml)
executa `vuln,misconfig` sobre os pacotes extraídos, com severidades
HIGH/CRITICAL e retorno de erro em finding. O job concluiu com sucesso.

`artifact-findings.json` não contém a chave `Results`. O SBOM CycloneDX 1.7
registra `components=[]` e `vulnerabilities=[]`; a identificação da ferramenta
e do diretório `unpacked` nos metadados não constitui um inventário reconhecido
de componentes da kext. Portanto, nenhuma vulnerabilidade foi reportada nesse
escopo, com ausência de inventário de componentes reconhecidos. O resultado
não demonstra uma auditoria integral de vulnerabilidades do driver ou de suas
dependências, nem ausência de findings fora das severidades ou formatos admitidos.

`package-inventory.json` associa a varredura aos dois ZIPs efetivamente
inventariados: DEBUG
`12d47e246ee48b7eb8a0746bf43aee0f346c6d1a25178ed0c1dbc6a3525e58df`
e RELEASE
`a8c3f32e290442eff19e6c3d9836c4ecb77c1abbf1d39b8e0e1cf6324b47b88e`,
com cinco membros em cada pacote. A auditoria binária e de compatibilidade
permanece discriminada na documentação de artifacts da entrega.

### Revisões externas e triagem funcional

A consulta final recuperou os três reviews e 21 comentários inline do PR,
sem `review.commit_id` ou `original_commit_id` igual a `77e94e9`. Também não
houve comentário complementar novo do CodeRabbit após esse commit. O GitHub
pode reposicionar comentários antigos no diff atual; seu `commit_id` de
posição não foi confundido com a revisão de origem. Esse inventário do PR
não é uma contagem de findings da candidata nem do DeepSource.

Os defeitos concretos identificados na integração e suas correções permanecem
em [REVIEW-CORRECTIONS.md](REVIEW-CORRECTIONS.md). A liberação parcial TC foi
corrigida na produção preservada de `660a5f2`; o timeout inicial não foi
corroborado no caller completo testado. A revisão dos comentários DeepSource
de `bc6e2ab`, com seus limites, está preservada abaixo. Nenhum desses estados
converte o failure global de C/C++ ou Python em aprovação, e nenhuma regra foi
silenciada para melhorar notas.

Os dois ajustes do roteiro WebGL pertencem à consolidação documental: entrada
no worktree em cada captura e preservação de stderr/status quando a identidade
diverge. A conferência sintática existente dos blocos continua válida; não é
execução de WebGL nem validação física. O gate e a comparação física A/B/A
permanecem exigidos.

### Integridade dos artifacts de qualidade de `77e94e9`

Os seis ZIPs abaixo foram comparados ao tamanho e digest SHA-256 da API, com
verificação do SHA de origem e CRC de todas as entradas. Todos passaram.
Os relatórios foram auditados sem reexecutar as suítes concluídas.

| Artifact | Bytes do ZIP | SHA-256 |
|---|---:|---|
| [EQ762 host-static-analysis](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/artifacts/16852752789) | 3.614 | `4eb1ca039934195427f2561cfec65c5c44a85757649908315bb9292af789b45c` |
| [EQ762 host-benchmark](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/artifacts/16853825301) | 2.049 | `6f24c7ddce06b3eedf081b9450c5824a8ac733b170e98e2cd2f0da3025ac1efa` |
| [EQ762 thread-sanitizer](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559/artifacts/16852588425) | 6.367 | `77d3ca93cb93031185505a41d38d014fce871d0bed416edebf3d3cfd7f941193` |
| [Qodana76 host-report](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650066/artifacts/16852508091) | 1.526.419 | `73a4c19fe49008033a4e87668f924e84e3201bdb6884d8d8b6647ef214ed5127` |
| [CI854 Clang-analysis](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853763745) | 26.832 | `259aad481e59261e42ba3732cf00321aed265ea4013c29c295d83cd052c681cd` |
| [CI854 Artifact-security](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16854054097) | 1.365 | `aaa78a7ff8702d83963de4d4e718b3c71d9b041c0115de8bd574e66e6bb11214` |

As [CI853](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650140)
e [CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586)
da mesma fonte concluíram como `completed/success`. O analyzer e a segurança
dos pacotes da CI854 estão discriminados acima; a matriz e a auditoria binária
da entrega preservam os resultados próprios de build e replays. A validação
física do Acer continua pendente e a candidata não é classificada como estável.

## Checkpoint oficial de qualidade de `660a5f2`

Os resultados desta seção pertencem exclusivamente a
`660a5f2561040d6985144e6f47511271527a33f4`, árvore
`ffdbe682b1b03e278c05e8c5256099f3c5d85242`, filho de `9d17132`. O commit
contém a correção do estado de liberação TC e seus controles descritos em
[REVIEW-CORRECTIONS.md](REVIEW-CORRECTIONS.md). Nenhuma aprovação de outro SHA
foi transferida para esta revisão.

Esta fonte permanece como checkpoint: a revisão adicional da fixture
`display13_training_frontend.py` identificou a necessidade de usar o tipo real
`Mode` para acompanhar o novo estado de ownership. O ajuste foi publicado em
`77e94e9217e7854c480b68229769d369e4f6367b`, que preserva a produção de
`660a5f2` e exige sua própria qualificação.
Esse achado local não é apresentado como falha oficial da CI852 nem como novo
defeito de produção. Os resultados de qualidade abaixo foram concluídos e
continuam válidos para o escopo desta fonte.

| Ferramenta / execução | Resultado oficial de `660a5f2` | Escopo e limites |
|---|---|---|
| [Engineering Quality 759](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611179) e [760](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618602) | Workflows aprovados, cada um com seis jobs obrigatórios concluídos com sucesso. | CodeQL C++/Python, Actionlint/Zizmor, análise estática de host, benchmark e ThreadSanitizer. PVS-Studio e Scorecard não executados pelas condições opcionais existentes. |
| [Clang-Tidy/Cppcheck 760](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618602/job/152332924773) | Cppcheck XML com zero erros; oito relatórios Tidy sem diagnóstico de projeto não suprimido. Os controles negativos de branch clone e null pointer foram detectados. | Ubuntu LLVM 18.1.3 e Cppcheck 2.13.0. Filtros de headers e diagnósticos suprimidos por NOLINT permanecem visíveis, incluindo dois no recorder e seis em surface. |
| [ThreadSanitizer 760](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618602/job/152332924770) | CSB/recorder e publicação de scanout aprovados; normal e NDEBUG passaram, com quatro detecções de mutantes semânticos. | GCC 13.3.0. O report do runner seleciona `display13_surface_owner_tsan`: um passed, 383 `not_selected`, zero falhas e zero omissões obrigatórias. |
| [Qodana 75](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611161) | Análise e publicação aprovadas, zero resultados no SARIF principal e nos oito SARIFs de unidades; gate `--fail-threshold 0` preservado. | QDCLC 2026.3.482. A metadata interna confirma o `revisionId` completo de `660a5f2`; a análise continua limitada às oito unidades de host. |
| [CodeQL](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152333245989) | C++ e Python aprovados; check publicado informa ausência de novos alertas no código alterado pelo PR. | Análise de fonte com `build-mode: none`, sem alegação de zero findings em todo o repositório ou de execução da kext. |
| [DeepSource `05ef090d`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/05ef090d-5330-4066-9493-a005cc26effd/) | **C/C++ e Python reprovados; Secrets aprovado.** Os [statuses de `660a5f2`](https://api.github.com/repos/rodrigosalesf/WhateverXe-Enhanced/commits/660a5f2561040d6985144e6f47511271527a33f4/status) vinculam estes três resultados ao SHA e ao run indicado. | Não foi obtida exportação integral ou nova contagem global. Os totais históricos e os comentários originados em outros SHAs não são contagens deste run. |
| CodeRabbit de `660a5f2` | Nenhum check ou review novo observado para esse SHA na consulta final dos gates. | O PR continua draft, e o [aviso do bot](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#issuecomment-7722730018), publicado anteriormente, informa que drafts não são revisados automaticamente. A última revisão concluída pertence a `bc6e2ab`; não foi convertida em aprovação de `660a5f2`. |

O inventário de três reviews e 21 comentários inline foi conferido por revisão
de origem: nenhum tem `review.commit_id` ou `original_commit_id` igual a
`660a5f2`. Alguns comentários antigos foram reposicionados pelo GitHub e
exibem `commit_id=660a5f2`; isso não representa análise nova. Também não foi
observado comentário complementar do CodeRabbit posterior a esse commit.
Esses números descrevem a consulta do PR, não a quantidade de findings da
candidata ou do DeepSource.

A correção do apontamento de liberação parcial TC está em `660a5f2`; a
revisão independente e os controles do caller permanecem separados dos jobs
de análise de host. O apontamento de timeout inicial continua classificado
como não corroborado no percurso completo testado, com cleanup pelo caller,
sem alteração especulativa nem conclusão universal sobre outros timeouts.
Os estados anteriores dos apontamentos estão preservados no checkpoint
`9d17132` abaixo.

Os dois apontamentos menores sobre o roteiro WebGL foram corrigidos na
consolidação documental: cada captura entra no worktree preparado e conserva
stderr e status de saída quando a identidade diverge. Os dois blocos atuais
correspondem aos scripts cuja verificação `bash -n` terminou com retorno zero.
Essa evidência é apenas sintática; não executou probes nem aprovou WebGL.

### Integridade das evidências de `660a5f2`

Os quatro artifacts foram baixados pelo conector GitHub. SHA de origem,
tamanho e digest da API foram conferidos; todos os ZIPs passaram na
verificação CRC de suas entradas. Nenhuma suíte foi reexecutada para produzir
esta auditoria.

| Artifact | Bytes do ZIP | SHA-256 |
|---|---:|---|
| [EQ760 host-static-analysis](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618602/artifacts/16852297130) | 3.615 | `dd855b234fe67a1863cf40ba6a24b5bc6a92c8320f1c4f35df923ccdfed033c0` |
| [EQ760 host-benchmark](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618602/artifacts/16851794116) | 2.070 | `d4bc075d1a63f9898c14670a499348bc9a0f848d13e2a478d53b022cecc6a8ca` |
| [EQ760 thread-sanitizer](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618602/artifacts/16850824746) | 6.368 | `9ca892b94543ec87e39edd1d3155f0611574c527c2fe0370122faf3697e968ca` |
| [Qodana75 host-report](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611161/artifacts/16852272007) | 1.526.429 | `0663b0668e30cffb94aa0a06e2d4db10ac816b722f65e4920112749af2dc04aa` |

As oito unidades são as mesmas explicitadas no histórico abaixo, conferidas
nos artifacts dessa execução. O benchmark contém cinco famílias e 45 entradas
com repetições e agregados, sem erros registrados; não é uma medição da GPU.
Os controles TSan mantêm `halt_on_error=1`, propagação de erro e detecção dos
mutantes `refusal_before_irq_lock` e `warm_disabled_admitted` nas duas
variantes. Logs vazios de CSB/recorder não foram usados como prova isolada:
o workflow, o resultado dos jobs e os reports foram avaliados conjuntamente.

As [CI851](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611322)
e [CI852](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483618617)
terminaram como `cancelled` após a publicação da revisão seguinte. Na CI852,
a etapa de qualificação dos donors 0.8.7 foi interrompida; CPU, builds
DEBUG/RELEASE, analyzer da kext, empacotamento e replays nativos não foram
executados. Não há pacote aprovado dessa CI para entrega. EQ759/760 e
Qodana75 permanecem aprovados nos respectivos escopos, sem preencher as etapas
canceladas. Clang CI840/CI844 e compilações anteriores continuam históricos.
A qualificação física no Acer permanece pendente.

## Checkpoint oficial de qualidade de `9d17132`

Esta seção se refere exclusivamente a
`9d1713246b1862a76c06913cff7c91efbf34d85d`. O commit corrige a lista explícita
de variantes esperadas em `test_runner_contract.py`; as fontes de produção
são idênticas às de `bc6e2ab`. Os resultados abaixo foram obtidos nas próprias
execuções de `9d17132`, sem transferir aprovações do antecedente. A aprovação
de um job e a conclusão de uma revisão são registradas separadamente dos
apontamentos que ainda exigem avaliação. Após a confirmação do problema de
liberação TC descrito abaixo, `9d17132` passa a ser um checkpoint, não a fonte
final de entrega da RC1. A correção de produção exige outro SHA e sua própria
qualificação.

| Ferramenta / execução | Resultado oficial | Escopo e pendências |
|---|---|---|
| [Engineering Quality 757](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481263166) e [758](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270084) | Seis jobs obrigatórios aprovados em cada execução: CodeQL C++ e Python, Actionlint/Zizmor, Clang-Tidy/Cppcheck, benchmark e ThreadSanitizer. | Nenhum resultado de host equivale à validação física ou à cobertura integral da kext. |
| [Clang-Tidy/Cppcheck 758](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270084/job/152325087884) | Cppcheck XML com zero erros; oito relatórios de host sem diagnóstico de projeto não suprimido. Controles negativos branch clone e null pointer detectados. | Ubuntu LLVM 18.1.3 e Cppcheck 2.13.0; filtros de headers e supressões preexistentes permanecem registrados. |
| [ThreadSanitizer 758](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270084/job/152325087495) | CSB/recorder e publicação de scanout aprovados nas variantes executadas; `display13_surface_owner_tsan` obrigatório passou em normal/NDEBUG, com quatro detecções de mutantes. | GCC 13.3.0 e folhas de host modeladas. O report seleciona um modo, com zero falhas e omissões obrigatórias; os outros 383 modos estão `not_selected` nessa invocação. |
| [Qodana 74](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262889) | Zero resultados no SARIF principal e nos oito SARIFs de unidades; gate `--fail-threshold 0` e publicação aprovados. | QDCLC 2026.3.482. A metadata interna registra o `revisionId` exato `9d17132`; o escopo continua sendo oito unidades de host. |
| [CodeQL](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152325454095) | C++ e Python aprovados; o check publicado informa ausência de novos alertas no código alterado pelo PR. | Não é uma declaração de zero findings em todo o repositório. |
| [DeepSource `8560bd5f`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/8560bd5f-a24f-4630-9a8f-9f0636e32ef9/) | **C/C++ e Python reprovados; Secrets aprovado.** Os [statuses de `9d17132`](https://api.github.com/repos/rodrigosalesf/WhateverXe-Enhanced/commits/9d1713246b1862a76c06913cff7c91efbf34d85d/status) vinculam estes três resultados ao SHA e ao run indicado. | Sem exportação integral ou nova contagem global verificada. Os 12 comentários inline examinados em `bc6e2ab` e os totais históricos 6.035/48 não são contagens deste run. |
| CodeRabbit de `9d17132` | Nenhum novo check automático observado. O [comentário do bot](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#issuecomment-7722730018), atualizado após esse commit, informa que o PR draft não foi revisado automaticamente. | Não é aprovação nem falha de análise da nova revisão. O último review concluído pertence a `bc6e2ab` e contém achados, detalhados abaixo. |
| PVS-Studio e OpenSSF Scorecard | Não executados nas EQ757/758. | Condições opcionais preexistentes mantidas; não contabilizados como aprovados. |

As oito unidades e os limites de modelagem são os mesmos discriminados no
antecedente abaixo, conferidos novamente nos artifacts desta execução. O
benchmark de CPU tem cinco famílias de medições e 45 entradas com repetições
e agregados, sem erros registrados; isso não mede desempenho da GPU.

### Conclusão do CodeRabbit e estado dos apontamentos

O [check de `bc6e2ab`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152317713355)
terminou com `success`, significando que a revisão foi executada e publicada.
A [revisão 6345868761](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#pullrequestreview-6345868761)
é `COMMENTED`, com seis comentários inline: três Major e três Minor segundo
a classificação da ferramenta. O corpo do review, os seis comentários e o
comentário de acompanhamento foram examinados e preservados. A cobertura
declarada vai até `bc6e2ab` e registra exclusão de arquivos por filtros; não é
uma revisão integral nem uma nova revisão de `9d17132`. Essa conclusão não
equivale a aceitar o código sem ressalvas.

| Apontamento publicado | Estado nesta consolidação |
|---|---|
| [Inventário das duas novas variantes NDEBUG](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925331508) | Corrigido pela linha acrescentada em `9d17132`; a comparação explícita e as duas variantes continuam presentes. A confirmação da suíte principal pertence à CI desse SHA. |
| [Cleanup após timeout de adoção inicial TC](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925331521) | Não corroborado no caller testado. A avaliação independente do percurso completo de startup confirmou que `abandonAltBoot` devolve as referências, leases e identidade da adoção recusada nos quatro DDIs, preservando o estado de firmware e recusando a transferência do boot. Não exige alteração de produção nesse ponto; a conclusão é delimitada ao percurso observado, sem classificar a sugestão como falso positivo universal. |
| [Estado de liberação parcial de ownership TC](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925331527) | Problema confirmado na avaliação do fluxo real e em correção. `9d17132` não contém a correção; os jobs de qualidade aprovados não encerram o achado. O próximo SHA precisará preservar a distinção entre liberação própria e ownership alheio e passar sua qualificação correspondente. |
| [Diretório do harness após cada boot](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925331489) e [preservação do erro de identidade](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925331501) | Apontamentos de instruções e coleta de evidências encaminhados à revisão do roteiro WebGL; não são defeitos atribuídos automaticamente ao driver. |
| [Detalhes de investigação no changelog](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925331480) | Sugestão editorial. Não justifica alterar produção ou remover a rastreabilidade exigida para esta entrega. |

A triagem funcional dos dois apontamentos TC foi conduzida separadamente dos
workflows oficiais. A evidência independente do timeout inicial está
preservada como `adoption_timeout_results.json`; não é contabilizada como um
novo job ou gate da CI de `9d17132`. A aprovação dos jobs acima permanece
restrita ao seu SHA e ao escopo efetivamente executado.

### Artifacts de qualidade auditados de `9d17132`

A identificação do SHA foi conferida na metadata de cada artifact. Os quatro
ZIPs passaram na comparação do tamanho e SHA-256 da API e na verificação CRC
de todas as entradas. São evidências novas dessa revisão; os ZIPs de `bc6e2ab`
permanecem preservados como antecedentes.

| Artifact | Bytes do ZIP | SHA-256 |
|---|---:|---|
| [EQ758 host-static-analysis](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270084/artifacts/16851747500) | 3.610 | `870ef7ca3434cdcd498bb4ea5421e018a0d67b9c90f99816590f413f1bf0eea4` |
| [EQ758 host-benchmark](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270084/artifacts/16851582628) | 2.058 | `117802549389316a1995d963c4365929b578582742cd42562f1e056648acf003` |
| [EQ758 thread-sanitizer](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270084/artifacts/16851747834) | 6.369 | `0c0c488b5afe2000e4bfd9ad9c375053a43c556c9ab9ef5937ba71ad082ad5ed` |
| [Qodana74 qodana-host-report](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262889/artifacts/16852111818) | 1.526.423 | `a3033fcc8bcc86901d4906babded210fe4be68c2dd28e3f47711c86baea026c8` |

As [CI849](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262898)
e [CI850](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481270175)
terminaram como `cancelled` após o push de `660a5f2`, pelo mecanismo de
concurrency existente, sem cancelamento manual. A CI850 foi interrompida na
etapa CPU; seus builds DEBUG/RELEASE, analyzer da kext, empacotamento e replays
nativos não foram executados. Portanto não há pacote aprovado dessa CI para
entrega. Os sucessos EQ757/758 e Qodana74 permanecem preservados no seu escopo;
o cancelamento da CI principal não os transforma em falha nem em aprovação
integral. Os diagnósticos Clang CI840/CI844 não são reutilizados para preencher
a etapa que não foi executada.

## Antecedente preservado: `bc6e2ab`


## Qualificação da revisão `bc6e2ab` antes da entrega

Os resultados desta seção pertencem à fonte
`bc6e2ab25730dc0642bfabb0de71568c1df6ca6b`, que inclui o complemento da
transação de painel. A CI848 falhou no contrato de inventário do runner antes
das etapas de build; não há pacote aprovado dessa execução para entrega.
As fontes de produção são preservadas na correção do contrato, publicada em
[`9d1713246b1862a76c06913cff7c91efbf34d85d`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/9d1713246b1862a76c06913cff7c91efbf34d85d),
que altera somente a lista esperada em `tests/test_runner_contract.py`.
Essa revisão precisa de seus próprios resultados e artifacts. A atribuição das
evidências abaixo foi conferida nos workflows e na metadata de cada artifact;
o próprio relatório Qodana registra esse `revisionId`.

| Ferramenta / execução | Resultado verificado para `bc6e2ab` | Escopo e limitações |
|---|---|---|
| [CI848](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599503) | **Failure em `test_runner_contract.test_cpp_baseline_and_release_variants`**: a expectativa ainda enumerava dez variantes, enquanto o runner registrava doze, incluindo `display13_panel_paths_ndebug` e `display13_panel_transaction_ndebug`. A invocação registra 293 passed, um failed e 90 skipped por pré-requisitos. | Os quatro modos de painel normal/NDEBUG passaram sob Clang com sanitizers. A falha do contrato interrompeu o workflow antes do build; seu resultado não foi convertido em aprovação nem contornado. |
| [Engineering Quality 755](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593620) e [756](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599560) | Workflows concluídos com sucesso. Na EQ756, os seis jobs obrigatórios passaram: CodeQL C++ e Python, Actionlint/Zizmor, Clang-Tidy/Cppcheck, benchmark e ThreadSanitizer. | Os resultados de host não qualificam todas as rotas do kernel nem a execução física da GPU. |
| [Clang-Tidy/Cppcheck 756](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599560/job/152316205192) | Cppcheck XML com zero erros; nenhum diagnóstico de projeto não suprimido nos oito relatórios Clang-Tidy. Os controles negativos de branch clone e null pointer foram detectados. | Ubuntu LLVM 18.1.3 e Cppcheck 2.13.0. Avisos de headers fora do escopo e NOLINT preexistentes permanecem visíveis nos logs. |
| [ThreadSanitizer 756](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599560/job/152316205279) | Concorrência de CSB/recorder em normal e NDEBUG concluída; `display13_surface_owner_tsan` obrigatório aprovado, com quatro detecções de mutantes semânticos nas duas variantes. | GCC 13.3.0; `TSAN_OPTIONS=halt_on_error=1` e `set -euo pipefail` preservados. Modelo de host, sem execução física da kext. |
| [Qodana 73](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593571) | Zero resultados no SARIF principal e nos oito SARIFs de unidades. Gate `--fail-threshold 0`, análise e publicação aprovados. | QDCLC 2026.3.482; mesmas oito unidades de host. Zero resultados nesse escopo não significa ausência de problemas em toda a kext. |
| [CodeQL](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152316558731) | Análises C++ e Python aprovadas; o check publicado informa ausência de novos alertas no código alterado pelo PR. | Não se converte essa conclusão em inventário global de zero findings. |
| [DeepSource `dcf957dd`](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/dcf957dd-5685-4914-8fd9-a3995cbcd97e/) | **C/C++ e Python reprovados; Secrets aprovado.** Os [statuses de `bc6e2ab`](https://api.github.com/repos/rodrigosalesf/WhateverXe-Enhanced/commits/bc6e2ab25730dc0642bfabb0de71568c1df6ca6b/status) vinculam estes três resultados ao SHA e ao run indicado. | Não foi obtida exportação integral nem contagem final de ocorrências desse run. Não reutilizar 6.035/48 de `dc5825b6` como contagem desta candidata. |
| [CodeRabbit](https://github.com/rodrigosalesf/WhateverXe-Enhanced/runs/152317713355) | Concluído com `success`; [review 6345868761](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#pullrequestreview-6345868761) publicado como `COMMENTED`, com seis comentários inline. | O sucesso é da execução da revisão, não a aprovação dos achados. Seus estados estão discriminados na seção de `9d17132` acima. |
| PVS-Studio e OpenSSF Scorecard | Não executados na EQ756. | Condições opcionais preexistentes preservadas. PVS depende do opt-in e dos eventos/branches admitidos; Scorecard exige a branch padrão fora do PR. Não são contados como aprovados. |

As oito unidades examinadas por Clang-Tidy, Cppcheck e Qodana são
`tgl_csb.cpp`, `xelp_queue_memory.cpp`, `e6_display_quality.cpp`,
`xelp_flight_recorder.cpp`, `xelp_video_irq_host.cpp`,
`display13_fb_surface.cpp`, `display13_power_efficiency.cpp` e
`display13_dbuf_efficiency.cpp`, em `tests/`. O artifact preserva os avisos
suprimidos pelo escopo de headers e os diagnósticos suprimidos por NOLINT:
dois no recorder e seis em surface. Nenhuma dessas observações foi apagada
para declarar sucesso.

O relatório de scanout TSan contém um modo selecionado aprovado, zero falhas,
zero skips e zero required skips, com 383 modos não selecionados nessa
invocação. Dentro do modo aprovado, os controles normais e NDEBUG passaram e
os mutantes `refusal_before_irq_lock` e `warm_disabled_admitted` foram
detectados em ambas as variantes. O sucesso não depende de interpretar logs
vazios como prova isolada: o job, os comandos com propagação de erro e o
`results.json` foram conferidos conjuntamente.

O benchmark de CPU registrou cinco famílias de medições, cinco repetições e
45 entradas incluindo agregados, sem `error_occurred`. Isso não demonstra
ganho de desempenho gráfico ou de energia no Acer.

### Triagem dos novos comentários inline do DeepSource

Foram recuperados e examinados 12 comentários publicados com
`original_commit_id=bc6e2ab25730dc0642bfabb0de71568c1df6ca6b`, todos em
`kern_framebuffer_training_native.hpp`. Esse é o conjunto inline observado,
não a contagem global do run nem uma exportação integral. O padrão de arrays
fixos já existia em `Call::bytes`; o armazenamento `original` e o helper de
transação acrescentam usos desse padrão na correção. O conteúdo e os links
dos comentários permanecem preservados na evidência da entrega.

| Comentários observados | Avaliação do caminho concreto | Decisão |
|---|---|---|
| [Array C em `Call`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925188625), um comentário | Os buffers têm cinco bytes e as operações usam `sizeof`; os índices do teste de prefixo permanecem entre zero e cinco. A recomendação de container não demonstra acesso fora desses limites. | Preservar o formato fixo, sem trocar o armazenamento apenas para alterar a nota. |
| [Conversão implícita de array para ponteiro](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925188640), sete comentários | As chamadas passam buffers aos comparadores de bytes com comprimento explícito; a conversão é exigida pela assinatura utilizada e não remove uma verificação de tamanho nesse caminho. | Nenhum defeito funcional corroborado nesses sete usos; não generalizar para todos os findings do projeto. |
| [`__builtin_memcmp` sem comparação textual explícita](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925188631), três comentários | Nos ramos apontados, qualquer retorno não zero significa bytes diferentes e provoca recusa, retry ou `Faulted`; nos testes de identidade, `!memcmp` exige igualdade. A conversão booleana implementa essa decisão. | Não foi demonstrada inversão de condição ou retorno ignorado. Manter a lógica e os controles de readback/rollback. |
| [Forma explícita do ponteiro `live`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#discussion_r4925188646), um comentário | `const auto` recebe `const uint8_t *`; a dedução mantém o pointee constante e torna o ponteiro local constante. | Preferência de explicitação de tipo, sem perda de constância demonstrada. Nenhuma alteração cosmética aplicada. |

Essa triagem delimitada não altera o status failure de C/C++ ou Python, não
silencia regras e não afirma que os demais apontamentos são falsos positivos.

### Integridade dos artifacts de qualidade

Os quatro ZIPs abaixo foram baixados pelo conector GitHub, comparados ao
tamanho e ao digest SHA-256 informado pela API e submetidos à verificação CRC
de todas as entradas. Todos passaram. Os resultados não foram reexecutados
para produzir esta auditoria.

| Artifact | Bytes do ZIP | SHA-256 |
|---|---:|---|
| [EQ756 host-static-analysis](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599560/artifacts/16850875198) | 3.610 | `4ddff5a6a5ba11ec506044f93271cf0511c76a6fc18ebaf5f008d82ad36b1fe1` |
| [EQ756 host-benchmark](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599560/artifacts/16850725399) | 2.057 | `a4041d10996888073af31369e01430d58b9d83bd422c594d547fdd0b2f528596` |
| [EQ756 thread-sanitizer](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599560/artifacts/16851785047) | 6.368 | `c269d15b8c2456b1ce6c5d66799056184e98857594046f7a7011e0ed08de6cf7` |
| [Qodana73 qodana-host-report](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593571/artifacts/16849414892) | 1.526.411 | `1623bf3b5d2f5f5fad89ee922690f1204ed124219b73e68b1b67d2f340f2f5e7` |

### Limite de compilação e analyzer da CI848

A [CI848](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478599503)
não alcançou a compilação dos pacotes nem a análise Clang da kext. A correção
mantém a comparação explícita do inventário e acrescenta as duas variantes
NDEBUG efetivamente registradas, sem retirar testes, afrouxar assertions ou
alterar produção. O novo SHA deve passar o contrato e executar seu próprio
build e analyzer. Os dez diagnósticos CI840/CI844, discriminados nas seções
históricas abaixo, permanecem como referência; não são apresentados como
resultado Clang de `bc6e2ab` ou da revisão seguinte.

Os resultados acima mantêm as classificações separadas: DeepSource global
continua reprovado, os limites de escopo permanecem explícitos e a
[qualificação física no Acer](ACER-PHYSICAL-VALIDATION.md) continua necessária.
O roteiro de instalação e a matriz da entrega não devem promover a candidata
a estável com base somente nesses resultados automáticos.

## Histórico da consolidação anterior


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
