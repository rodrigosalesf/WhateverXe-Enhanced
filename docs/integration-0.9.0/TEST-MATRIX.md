# Matriz de qualificação — 0.9.0-RC1

## Identidades separadas

Os resultados concluídos abaixo pertencem a `dc5825b6af74cbba98bd9956e4feedb929987208`, salvo indicação explícita. A fonte posterior `ce93817a1` e o complemento transacional do painel exigem execução própria. A CI843/CI844 não lhes transfere aprovação. O [relatório](FINAL-REPORT.md) e a [auditoria](ARTIFACTS.md) identificam o estágio correspondente.

## Histórico oficial CI843 / CI844

| Verificação | Resultado confirmado | Evidência / alcance |
| --- | --- | --- |
| Workflows CI843 / CI844 | Concluídos com sucesso | [Push 843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044), [PR 844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153). |
| Suíte principal CI844 | 290 modos aprovados; zero falhas; zero skips obrigatórios; 90 modos ignorados por requisitos/insumos | [Test-results](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16848961102), `tests/run-n26rzxm_/results.json`; `fully_executed=false`. |
| Replays adicionais no job principal CI844 | Nove relatórios, onze execuções aprovadas, zero falhas | CCS, ForceWake, IRQ, roteamento, superfícies, H.264 SurfacePitch e replays upstream/heap Monterey/Ventura/Tahoe em Test-results. Relatórios separados da suíte principal. |
| Display nativo | 13/13 selecionados aprovados em ambas as CIs | [Resultados, donors e negativos](DISPLAY-REPLAY-FIX.md); 367 modos não selecionados no relatório de display. |
| Multimídia nativa separada | Replay VDEnc selecionado aprovado (1) | Job próprio da [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153); execução do consumidor com fronteiras modeladas, não codificação física. |
| E6 color/gamma | Normal e NDEBUG, Clang + ASan/UBSan; 13 mutantes distintos / 26 detecções | [E6](E6-REVIEW.md); sete mutantes color e seis gamma nesta fonte histórica. A fixture gamma posterior tem sete. |
| Diagnósticos E6 / Compat | 59 testes aprovados nos cinco modos selecionados | Parsers, coletores, modelo e versão; não são probes executados no Acer. |
| Boot-args / no-eDP | Namespace aprovado; 27.649 entradas no-eDP e seis mutantes | Nomes/aliases existentes preservados; `-wex-no-edp` restrito ao caso Tiger Lake documentado. |
| DEBUG / RELEASE e stack | Compilação e controles aprovados | Executáveis x86_64 e manifests auditados por configuração. |
| Auditoria de pacotes | Aprovada | ZIP/CRC, membros, versão, source receipts, UUID/dSYM e seções em [ARTIFACTS.md](ARTIFACTS.md). |
| Referência ABI HDMI | Job aprovado; cobertura parcial | AppleHDA ausente no runner; não implica áudio HDMI validado. |
| Engineering Quality 751 / 752 | Aprovados no escopo dos jobs obrigatórios | [751](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197037), [752](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204087); [triagem](STATIC-ANALYSIS.md). |
| Qodana 71 | Gate e publicação aprovados | [Execução](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197034); cobertura de host delimitada. |
| Clang analyzer | Relatório disponível, dez diagnósticos em kern_xe; não é zero warnings | [Origem, alcance e comparação com CI829](STATIC-ANALYSIS.md); diferenças de toolchain impedem atribuição por contagem isolada. |
| DeepSource | C/C++ e Python reprovados; Secrets aprovado | [Run dc5825b6](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/1a68c438-9633-4a5d-bbea-9be37620fed0/); não se declara triagem integral. |
| CodeRabbit | Achados examinados; sem aprovação global presumida | [Correções e limites](REVIEW-CORRECTIONS.md), [análise](STATIC-ANALYSIS.md). |
| Tahoe / WebGL1 e WebGL2 | `context-lost` em candidata e controle exato CI829 | [Tahoe 14](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150), [comparação](WEBGL-QUALIFICATION.md). Gate preservado, não aprovado. |

As quantidades descrevem **relatórios/seleções distintos**. Não são somadas aqui como uma contagem de modos únicos. O mesmo modo pode aparecer em uma suíte, ser ignorado por falta de donor e depois executar em um replay separado. A matriz detalhada da entrega deve conservar essas ocorrências e seus motivos, sem transformar omissão em aprovação.

## Omissões e fonte posterior

| Critério | Estado e consequência |
| --- | --- |
| `display13_scanout_native` | Opcional, não selecionado; faltam donors originais `c004…` / `bd1…`. `blocked_missing_pinned_original_inputs` registra lacuna de cobertura; não é um gate obrigatório executado. |
| Demais modos com insumos/requisitos ausentes | Os 90 skips da suíte principal e as listas próprias dos replays ficam preservados nos JSONs; os replays adicionais resolvem apenas suas seleções. |
| PVS-Studio / OpenSSF Scorecard | Não executados pelas condições opt-in preexistentes. |
| CI845 / CI846 em `ce93817a1` | Qualificação separada; o snapshot consultado na [análise estática](STATIC-ANALYSIS.md) ainda estava em andamento. Nenhum resultado é atribuído ao complemento de painel posterior. |
| Engineering Quality 753/754 e Qodana 72 | Aprovados para `ce93817a1`, conforme [snapshot e links](STATIC-ANALYSIS.md); não certificam automaticamente outra fonte. |
| Complemento transacional do painel | `display13_panel_transaction` e regressões relacionadas exigem testes aplicáveis e nova compilação vinculados ao SHA resultante. |
| Acer / qualidade visual / saídas / aceleração real | Não executado nesta revisão; [roteiro A/B/A](ACER-PHYSICAL-VALIDATION.md) preparado. |

Esta matriz preserva as aprovações anteriores e os critérios negativos. A identificação da próxima fonte compilada e seus artefatos será acrescentada após resultado verificável; nenhum hash ou UUID futuro é inferido.
