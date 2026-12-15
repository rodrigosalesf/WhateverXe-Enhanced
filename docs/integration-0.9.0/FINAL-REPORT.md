# WhateverXe-Enhanced 0.9.0-RC1 — relatório de consolidação

## Estado desta revisão

**RC1 em qualificação, sem promoção a estável.** A CI843/CI844 aprovou a fonte `dc5825b6af74cbba98bd9956e4feedb929987208`; seus pacotes foram auditados e permanecem identificados como históricos. A branch avançou para `ce93817a1cebeaf2edb623c8df6b4c81efffa454`, cujas correções foram preservadas. Esta consolidação acrescenta a transação de escrita/rollback do painel; a fonte resultante precisa de CI e artefatos próprios antes de ser apresentada como candidata compilada aprovada.

| Referência | Identidade e uso |
| --- | --- |
| Base e rollback | CI829, `964ef8aa7017d3be99557d0f02ef5356c80413d6`; [baseline](BASELINE-CI829.md). |
| Integração preservada | Upstream 0.9.0 `6a928354b034fa6f43eafba795d0293a6d8ea37c`; [auditoria dos 141 commits](UPSTREAM-AUDIT.md). |
| Histórico aprovado | [CI843](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197044) e [CI844](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153), `dc5825b6`. |
| Avanço remoto preservado | `ce93817a1`; snapshot de CI845/846, Engineering Quality 753/754 e Qodana 72 registrado em [análise estática](STATIC-ANALYSIS.md). |
| Acompanhamento | [PR #98](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98), branch `integration/whateverxe-enhanced-0.9.0`; sem merge automático. |

## Correções e conservação do trabalho

Os dois replays de display anteriormente reprovados tinham uma sobrecarga textual ausente na tabela virtual modelada de IOKit. A [correção da fixture](DISPLAY-REPLAY-FIX.md) passou os 13 replays obrigatórios nas CI843/CI844, mantendo casos negativos, hashes dos donors, limites e contratos. Esses resultados não são execução do painel físico.

As [correções remotas da revisão](REVIEW-CORRECTIONS.md) preservam o teardown de DP Alt após perda de energia e a admissão do painel opcional, além de fortalecer testes de gamma, RGB8, watermark, ownership e fixtures. O complemento atual trata escrita parcial ou sucesso declarado sem bytes completos nos pontos de chamada do painel: captura os bytes originais, verifica as duas escritas e restaura os pontos tocados quando há falha. Bytes estrangeiros ou rollback incompleto impedem o startup compartilhado. A revisão e o teste `display13_panel_transaction` estão descritos em [STATIC-ANALYSIS.md](STATIC-ANALYSIS.md); os pacotes CI844 não contêm esse complemento.

A preservação E6 foi reconfirmada: **oito corpos de função e dezesseis arquivos selecionados** continuam idênticos à CI829 em `ce93817a1` e nos respectivos arquivos da consolidação. Isso inclui política ST1/ST2, precisão, gamma/LUT, planner WM/HiDPI, ativação e contratos. A árvore Compat permanece `75d88516e1b03fd8ad63e4c322b67549c55b77f6`. A [revisão E6](E6-REVIEW.md) distingue fonte/testes de gradientes, banding, transparências e recuperação ainda pendentes no Acer.

## Evidência e limites

A [matriz](TEST-MATRIX.md) separa o histórico concluído da qualificação da fonte posterior. A [auditoria de artefatos](ARTIFACTS.md) registra ZIPs, versões, manifests, SHA-256, UUIDs executável/dSYM e a diferença esperada entre input RELEASE e binário empacotado após `strip -x`.

O ambiente dos replays CI843/CI844 foi macOS 26.7.3 (`25G342`), x86_64, Xcode 26.6 (`17F113`), Apple Clang 21.0.0 e SDK 26.5. Os replays executam instruções/rotas com folhas de hardware modeladas; as suítes CPU e a análise de host não qualificam a GPU física.

O controle exato CI829 no mesmo runner reproduziu `context-lost` em WebGL1/2. A VM usa Apple Paravirtual Device e não carrega WhateverXe no kernel. O [gate WebGL permanece reprovado](WEBGL-QUALIFICATION.md), com evidência preservada e sem atribuição automática à integração. O job de auditoria ABI HDMI passou, mas AppleHDA não estava disponível no runner; esse resultado não aprova áudio HDMI físico.

Clang, DeepSource, CodeRabbit, Engineering Quality e Qodana mantêm estados e escopos distintos na [triagem de qualidade](STATIC-ANALYSIS.md). Não há declaração de ausência global de defeitos ou aprovação física a partir de checks verdes; PVS-Studio/Scorecard e replays sem insumos mantêm suas omissões registradas.

## Entrega para o Acer

O [procedimento de instalação/rollback](INSTALL-ROLLBACK.md) troca somente o bundle completo previsto, preservando configuração e dependências. O [roteiro A1/B1/A2](ACER-PHYSICAL-VALIDATION.md) compara CI829, candidata auditada e a mesma CI829 com UUID carregado, build do sistema, boot-args, perfil ICC, brilho e topologia fixos. Graphics 0.4.6 e AppleIntelTGLCompat 0.8.1 mantêm [compatibilidade de fonte/ABI](COMPATIBILITY.md); execução real e qualidade visual continuam dependentes da máquina.

A candidata permanece **0.9.0-RC1**. Os ZIPs históricos abaixo não devem ser relabelados como builds da fonte posterior. Metal 3/4, MPS, Vulkan/MoltenVK e outras pesquisas do [PR #97](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/97) seguem separadas desta consolidação. O [changelog](../../CHANGELOG.md) reúne as mudanças da versão.
