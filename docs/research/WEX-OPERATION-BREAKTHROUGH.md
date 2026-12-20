# WEX Motion no Acer 46A3

A retomada parte de 6d4e9e5. A branch experiment/wex-motion-breakthrough entrega uma aplicação Mac Intel, uma biblioteca Metal independente do laboratório, um XePlayer atualizado e staging isolado da EFI de teste. [CI de referência](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50567383002)

Abra **Applications/WEX Motion.app** e conceda a permissão normal de gravação de tela do macOS. Selecione uma janela, aumente a prévia para usar Super Resolution e ative **2× Frame Generation** para uma fonte com cadência compatível. O controle padrão da janela alterna tela cheia. Baixa latência usa fluxo em meia resolução. Qualidade usa resolução integral para fontes até 1080p. A barra de título mostra originais, apresentações, descartes na fila e tempo da chegada do buffer à apresentação.

A captura de janelas usa ScreenCaptureKit e IOSurface BGRA. O núcleo estima movimento nas duas direções e combina FG e EASU na prévia. O fator disponível é 2×.

| Frente | Antes | Resultado do ciclo | Maturidade |
| --- | --- | --- | --- |
| Prioridade WXF1 | 60 originais na rodada histórica, 56 na repetição com a revisão antiga | 71 originais, 7 sínteses e zero descartes tardios na fila do transporte | N6 |
| XePlayer 1080p30 | 51,37 ms de atraso mediano no relógio do item, GPU P95 13,07 ms | 17,54 ms de atraso, GPU P95 5,91 ms e 151 gerados | N6 |
| Motion Core | Compilado junto ao laboratório | Biblioteca estática, Swift module e shaders MSL 2.3 | N5 |
| Captura independente | Prévia CLI com SR | App com seleção de janela e FG + EASU. A prévia apresentou originais e gerados de uma janela AppKit externa | N5 |
| Boot da kext | Identidade e pós-boot | Staging com cópia de rollback, hashes e config validado em fixture pelo ocvalidate 1.0.8 | N4 para staging |
| P010 | Rota nativa do XePlayer e luma Metal | Rota nativa preservada e retestada | N5 baseline |

Os tempos são de rodadas físicas curtas. O atraso em relação ao relógio do item difere da latência de input. O XePlayer registra leitura da saída de vídeo, aquisição do drawable, encode e submissão até conclusão. A medição da captura começa quando o buffer chega à aplicação. A redução da resolução de fluxo reduz custo e granularidade dos vetores.

Permanecem pendentes o boot com os UUIDs candidatos, a interpolação colorida P010, os testes prolongados em navegador e jogos, o consumo pareado e a latência 1080p abaixo de 33,33 ms. O comando de potência no ambiente atual exige autenticação local. A integração usa o driver carregado. [Validação de boot](WEX-ACER-BOOT-VALIDATION.md)

## Reproduzir

    tools/motion/build-app.sh build/wex
    tools/motion/build-player.sh build/lab
    python3 tools/motion/check-player-fg.py build/lab build/pacing-evidence
