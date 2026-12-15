# WhateverXe-Enhanced 0.9.0-RC1 — relatório final de integração

## Identidade e estado da entrega

**Candidata de lançamento para validação física; não é uma versão estável.** A fonte final desta consolidação é `77e94e9217e7854c480b68229769d369e4f6367b`. As CI853 e CI854 concluíram com sucesso. Os pacotes DEBUG e RELEASE da CI854 foram auditados e preparados para a comparação no Acer, conforme a [matriz](TEST-MATRIX.md) e a [auditoria](ARTIFACTS.md). Nenhum pacote histórico foi relabelado como build dessa revisão.

| Referência | Identidade e função |
| --- | --- |
| Fonte final da candidata | [`77e94e9217e7854c480b68229769d369e4f6367b`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/77e94e9217e7854c480b68229769d369e4f6367b), árvore `f1e93f2f6e47606abc418115d4a697b7a37a7c14`. |
| Qualificação da fonte final | [CI854, PR](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586), com execução paralela [CI853, push](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650140). |
| Branch / revisão | `integration/whateverxe-enhanced-0.9.0`, [PR #98](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98), aberto e draft, sem merge automático. |
| Base e rollback | CI829, [`964ef8aa7017d3be99557d0f02ef5356c80413d6`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/964ef8aa7017d3be99557d0f02ef5356c80413d6); [baseline auditada](BASELINE-CI829.md). |
| Upstream integrado | WhateverXe 0.9.0, `6a928354b034fa6f43eafba795d0293a6d8ea37c`; [auditoria dos 141 commits](UPSTREAM-AUDIT.md). |
| Retomada preservada | `dc5825b6af74cbba98bd9956e4feedb929987208`, qualificado pelas [CI843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044) e [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153). |
| Avanço remoto preservado | `ce93817a1cebeaf2edb623c8df6b4c81efffa454`, encontrado na branch durante a consolidação. O histórico Git confirma que ele, a retomada e a CI829 são ancestrais da fonte final. |

A identidade da compilação é o conjunto **SHA de fonte + manifest + SHA-256 do pacote/executável + UUID**. A versão interna do bundle permanece `0.9.0`; o nome RC1 não modifica os bytes dos ZIPs oficiais. A consolidação documental posterior referencia a fonte compilada e conserva sua identidade, sem apresentar outro SHA como executado.

O [recibo estruturado CI854](QUALIFICATION-CI854.json) reúne a fonte, os workflows, os artifacts, as contagens e os limites desta entrega. A qualificação detalhada e os relatórios originais acompanham o pacote de evidências.

## Resultados finais e artefatos

| Verificação da fonte final | Resultado |
| --- | --- |
| CI853 / CI854 | Ambas concluídas com sucesso; CI854 usada como evidência principal da entrega. |
| Suíte principal CI854 | **294 modos aprovados**, zero falhas; **79/79 obrigatórios aprovados**; 90 omissões por pré-requisitos preservadas. |
| Consolidação de Test-results, native display/media e TSan 762 | **318 modos distintos aprovados**, 320 execuções aprovadas em 13 relatórios; zero falhas e omissões obrigatórias. |
| Inventário ainda não executado | 66 dos 384 modos; requisitos e motivos preservados na matriz completa. |
| Replays nativos de display / multimídia | **13/13** e **1/1** aprovados; receipts confirmam o RELEASE da fonte final. |
| E6 color/gamma e diagnósticos | 14 mutantes distintos e 28 detecções em normal/NDEBUG; 59 testes de diagnóstico/versão aprovados. |
| Builds e integridade | DEBUG/RELEASE, manifests, ZIP/CRC, UUID/dSYM e hashes aprovados; 166 entradas rastreadas por configuração verificadas contra Git. |
| Clang da kext | Dez diagnósticos persistentes, zero em host/start; nenhum novo ou removido frente à CI844 após comparar hashes e caminhos. |
| Gates externos / físicos | DeepSource C/C++ e Python e WebGL continuam reprovados; avaliação física não executada. |

A contagem de 318 é de **modos distintos**, não soma de inventários repetidos nem certificação de 318 cenários de hardware. Os 90 skips da suíte principal continuam nos reports originais; 24 foram resolvidos em invocações próprias. O CSV da entrega contém as 4.992 observações dos 13 inventários e associa cada linha ao workflow, artifact e SHA. A [matriz completa de qualificação](TEST-MATRIX.md) registra também as ferramentas fora do runner e os critérios físicos pendentes.

Os [pacotes oficiais CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853089713) contêm os ZIPs e manifests da candidata. O [RELEASE usado nos replays](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16852654401) foi comparado com o pacote distribuído: UUID e dez seções de runtime permanecem idênticos. O `strip -x` existente explica o SHA diferente entre os dois estágios, sem confundir o input do build com o executável entregue.

| Configuração | SHA-256 do ZIP | UUID executável = dSYM |
| --- | --- | --- |
| RELEASE | `a8c3f32e290442eff19e6c3d9836c4ecb77c1abbf1d39b8e0e1cf6324b47b88e` | `61B3D7D2-276E-36FF-8F89-EDA0B4AD1DAF` |
| DEBUG | `12d47e246ee48b7eb8a0746bf43aee0f346c6d1a25178ed0c1dbc6a3525e58df` | `996414F7-6289-3668-A5C8-68B99978A444` |

Os ZIPs disponibilizados na entrega mantêm os bytes oficiais e acrescentam `RC1`, `CI854` e o prefixo da fonte ao nome externo. [Hashes dos executáveis, manifests, dSYMs e histórico CI844/CI829](ARTIFACTS.md) permanecem discriminados. O ambiente de build foi macOS 26.7.3 (`25G342`), Xcode 26.6 (`17F113`), Apple Clang 21.0.0, SDK 26.5, x86_64.

## Correções concluídas sem reiniciar a integração

### Replays de display

Os casos `tgl_combo_aux_firmware_native` e `dp_channel_equalization_native` haviam falhado por uma sobrecarga textual ausente na tabela virtual modelada da fixture IOKit. Os resultados oficiais CI843/CI844 confirmaram **13/13 replays selecionados aprovados**. A [correção da fixture](DISPLAY-REPLAY-FIX.md) preserva o diagnóstico real de produção, os casos negativos, as identidades dos donors e os limites de execução. Esses resultados históricos mantêm o SHA original; a revisão final tem seus próprios resultados.

### Instalação opcional do painel

A revisão encontrou um caso concreto de instalação incompleta: uma escrita podia alterar apenas parte dos bytes, ou declarar sucesso sem instalar completamente as duas chamadas necessárias. A correção captura os bytes originais, verifica as duas escritas e trata as chamadas e a entrada de tampa como uma única capacidade. Falha recuperável restaura os pontos tocados e mantém o caminho externo e o painel de boot existentes. Bytes de outro proprietário ou rollback incompleto impedem a inicialização compartilhada, em vez de admitir uma instalação parcial.

Os testes `display13_panel_paths` e `display13_panel_transaction`, também em `NDEBUG`, exercitam escritas parciais, rollback, entrada de tampa, bytes estrangeiros e estado não preparado. A expectativa explícita do inventário de variantes foi corrigida depois da falha real da CI848; nenhum assert foi removido e a falha anterior permanece registrada. [Revisão de qualidade](STATIC-ANALYSIS.md).

### Liberação TC após readback indisponível

O caminho de desligamento podia limpar sua própria reivindicação de PHY e perder a leitura final. Uma tentativa posterior podia interpretar essa ausência intencional como perda definitiva de ownership ou alcançar uma reivindicação que reapareceu. A correção registra a intenção de liberação antes da escrita, impede trabalho novo durante a pendência e permite concluir o cleanup somente após observar ausência. Uma reivindicação que reaparece é preservada e não recebe uma segunda limpeza.

Os controles executam os adaptadores reais de produção e verificam os quatro DDIs, leases, clocks, estado diferido e sequência de recuperação. A fixture de training frontend passou a usar o tipo real de TC, incluindo o novo estado, mantendo os controles anteriores e acrescentando a recusa do stop tardio. A remoção semântica da guarda compila e falha na assertion correspondente; erro de compilação não é contado como detecção. O apontamento separado de timeout inicial não foi corroborado no caller completo: seu cleanup devolveu as referências nos quatro DDIs, sem justificar outra alteração especulativa. [Correções e evidências delimitadas](REVIEW-CORRECTIONS.md).

Essas mudanças tratam confiabilidade e contratos de teste. Não acrescentam experimentos gráficos, codecs, mudanças de scheduler ou novas configurações para o Acer nesta etapa.

## Preservação da qualidade gráfica e compatibilidade

A comparação da fonte final com CI829 confirmou **oito corpos de função E6 e dezesseis arquivos selecionados idênticos**. Foram preservados os contratos ST1/ST2, precisão interna, gamma/LUT, planner de watermark/HiDPI, ativação e políticas compartilhadas. O diretório Compat mantém a árvore `75d88516e1b03fd8ad63e4c322b67549c55b77f6`. Os hashes estão no [recibo E6](e6-review.json), com sua interpretação na [revisão E6](E6-REVIEW.md).

O alvo permanece Acer Aspire A515-57, i5-12450H, PCI `8086:46A3`, painel interno N156HGA-EA3/CMN15F5, EDID `0DAE:15F5`, físico de 6 bpc. A precisão do processamento, o armazenamento do framebuffer, a profundidade do link e a capacidade do painel continuam distintos. Preservação de fonte e de palavras de registro não comprova dithering óptico, FRC, painel de 8/10 bits ou ausência física de banding.

A [release oficial Graphics v0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6) aponta para o commit fixado pela CI, `85767abfcebaa200b4fee22a1a198d08c9bdb1b0`. A leitura primária de sua tag e documentos de proveniência confirmou Compat **0.8.1**, piso de ABI **0.5.0**, activation ABI **1** e cinco hashes de fonte coincidentes com a candidata. Isso confirma a integração dos contratos; não certifica os binários instalados nem a execução no Acer. [Compatibilidade, fontes e boot-args](COMPATIBILITY.md).

Os argumentos existentes mantêm seus contratos. A RC1 não exige um argumento novo no Acer. `-wex-no-edp` continua restrito ao caso Tiger Lake documentado, e `-wex-experimental-push-wait` conserva seu significado de auditoria. A instalação proposta não altera EFI, OpenCore, AppleALC, TGLDmic, Graphics, Compat ou proteções do sistema.

## Qualificação e qualidade de código

As [Engineering Quality 761](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650062) e [762](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658559) aprovaram os seis jobs obrigatórios de suas próprias execuções. [Qodana 76](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650066) terminou com zero resultados no SARIF principal e nas oito unidades de host, mantendo `--fail-threshold 0`. ThreadSanitizer passou nas variantes normal/NDEBUG, com quatro detecções semânticas; CodeQL C++/Python não reportou novos alertas no código alterado pelo PR.

O scanner de pacotes Trivy 0.76.2 também concluiu seu gate, com hashes de inventário consistentes e nenhuma vulnerabilidade reportada. Seu SBOM contém zero componentes reconhecidos; esse resultado não é uma análise integral de vulnerabilidades da kext ou de todas as dependências.

Esses resultados têm escopo delimitado. **DeepSource C/C++ e Python permanecem reprovados; Secrets passou.** Não foi obtida uma exportação integral ou uma contagem global nova para `77e94e9`; os totais históricos não foram reaproveitados como dados atuais. O último review concluído do CodeRabbit pertence a `bc6e2ab` e contém achados; o PR draft não recebeu nova aprovação automática. PVS-Studio e OpenSSF Scorecard não executaram suas condições opcionais. [Resultados oficiais, triagem e histórico](STATIC-ANALYSIS.md).

A [matriz](TEST-MATRIX.md) conserva cada relatório, modo, motivo de omissão e resultado negativo. Um mesmo modo pode estar omitido por falta de donor na suíte principal e ser aprovado no replay próprio; não se somam inventários repetidos como se fossem testes diferentes. Os replays executam instruções e consumidores com fronteiras de hardware modeladas; não equivalem a execução física da Xe-LP.

## WebGL: evidência preservada e atribuição limitada

Na [qualificação Tahoe 19](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023), a candidata e o controle exato CI829, no mesmo runner, produziram `context-lost` em WebGL1 e WebGL2, estágio `context`, erro `37442`. Os arquivos `webgl.stdout` e `summary.json` são byte a byte idênticos entre os dois braços. Canvas2D passou. A VM identificou **Apple Paravirtual Device**, sem execução da WhateverXe no kernel ou do hardware Acer.

O gate WebGL permanece reprovado. Essa observação não atribui o problema à integração nem aprova WebGL. Não houve outra tentativa de corrigir o driver com base apenas nessa falha de VM. O [documento WebGL](WEBGL-QUALIFICATION.md) preserva os dois artifacts, hashes, controle e limites, além da captura física com identidade e status de erro conservados.

## Instalação, rollback e decisão física

O [procedimento de instalação](INSTALL-ROLLBACK.md) usa o ZIP RELEASE auditado e substitui somente o bundle completo `WhateverXe.kext` no caminho já configurado. O dSYM serve para simbolização, fora da EFI. Antes da substituição, conferir o SHA-256 do ZIP, o manifest, o executável empacotado e o UUID; depois do boot, conferir o UUID realmente carregado.

A CI829 de rollback também foi baixada e auditada. Seu RELEASE tem SHA-256 `e9dc3f8a86eab3055d2b4974c22cfcf449814ccd6a9884980ff2f31e01de99a1` e UUID `21841A71-9303-3AE2-9245-4746501EFC61`. O retorno restaura o bundle completo anterior e conserva a configuração. Não exige redefinir NVRAM ou reinstalar dependências.

O [roteiro Acer A1/B1/A2](ACER-PHYSICAL-VALIDATION.md) compara CI829, RC1 e a mesma CI829 com sistema, perfil ICC, brilho, resolução, argumentos, alimentação e topologia fixos. Abrange gradientes/banding, ST1/ST2 conforme o perfil já usado, gamma/LUT, HiDPI, transparências, aceleração efetiva, painel/brilho, saídas disponíveis, WebGL1/2, vídeo/fullscreen e estabilidade. Nenhum desses resultados físicos foi marcado como aprovado nesta entrega.

A promoção depende da avaliação física aplicável e da revisão dos resultados de qualidade. O [changelog](../../CHANGELOG.md) conserva as alterações e os limites da versão. Metal 3/4, MPS, Vulkan e MoltenVK voltam ao escopo de pesquisa do [PR #97](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/97), em branches separadas; não foram acrescentados à RC1.
