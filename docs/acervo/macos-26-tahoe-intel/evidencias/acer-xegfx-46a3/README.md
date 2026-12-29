# XeGfx no Acer 46A3 · da textura BGRA8 ao WindowServer

**Estudo encerrado em 29/12/2026. O XeGfx ACI original foi restaurado.** A Managed R2 corrigiu a leitura de pixels antigos em laboratório. O WindowServer usou a textura de 1180 × 1180, mas seu conteúdo permaneceu estático nas 22 verificações. A comparação não demonstrou melhora em Liquid Glass, transparências ou fluidez que justificasse integrar a mudança.

Este registro pertence ao acervo de pesquisa do WhateverXe-Enhanced. O componente estudado foi o plugin Metal do **XeGfx**. A comparação ocorreu entre versões do XeGfx, sem trocar a kext do WhateverXe.

[12 etapas do estudo](HISTORICO.md) · [27 referências](REFERENCIAS.md) · [Relatório](RESULTADOS.md) · [Código](codigo/README.md) · [Dados](dados/README.md)

## O que os controles mostraram

Acer Aspire 5 A515-57 · i5-12450H · Intel Xe-LP `8086:46A3` · 20 GiB · Tahoe 26.7.3 (25G342) · painel interno de 60 Hz.

| Medida | A · ACI inicial | B · Managed R2 | C · ACI restaurado |
|---|---:|---:|---:|
| Fundo em movimento, flips globais/s | 59,76 | 59,65 | 59,58 |
| Aberturas dos Ajustes, flips globais/s | 49,28 | 48,07 | 46,67 |
| p99 das chegadas ao cliente durante as aberturas | 47,28 ms | 51,31 ms | 53,91 ms |
| Maior pausa entre chamadas na segunda abertura | 297,12 ms | 389,34 ms | 61,75 ms |

As fases tiveram cargas diferentes após o login. A R2 ficou entre os dois controles nas aberturas. A maior pausa de B merece registro, mas a medição não isolou sua causa. [Resultados agregados](dados/condicoes.csv) · [Intervalos por bloco](dados/intervalos.csv)

| A · Cena inicial com o ACI | B · Mesma cena com a R2 |
|---|---|
| ![Listras de fundo sob vidro, material translúcido e superfícies sobrepostas no ACI](imagens/A-idle-t0.png) | ![Mesma janela sintética com a Managed R2](imagens/B-idle-t0.png) |

Este foi o único par A/B com diferença, de até 1 em 255 por canal RGB. A mesma diferença ocorreu entre A e C. Os 12 pares B/C coincidiram. O recorte de 720 × 420 px cobre a janela sintética. [Resultados por região](dados/pixels.csv) · [36 capturas](dados/capturas.csv)

Para mover a divisória entre as imagens e inspecionar os intervalos, abra [Comparacao.html](Comparacao.html) em uma cópia local desta pasta com `imagens/` e `dados/` ao lado. A página funciona offline. A visualização de código do GitHub não executa a página.

## Por que o resultado da bancada não mudou a decisão

1. **A falha existia.** Após três atualizações de uma imagem dinâmica de 1180 × 1180, cada método produziu 4.177.200 pixels antigos no ACI e na R1, contra zero na R2. [123 casos, inclusive controles negativos](dados/texturas.csv)
2. **A carga real era outra.** A R2 comparou 122.531.200 bytes lógicos, usou 31,85 ms de CPU acumulados e não precisou recopiar nenhuma linha. A associação temporal com a abertura dos Ajustes não identifica o elemento gráfico. [Contadores](dados/contadores.csv)
3. **Ficaram limites funcionais.** Uma escrita da GPU seguida de leitura no mesmo comando ainda podia devolver a versão anterior. Uma variante de blit passou nos casos exercitados apenas na bancada. O teto de memória também pode levar de volta à cópia inicial. [Ordenação](dados/ordenacao.csv) · [Orçamento](dados/memoria/budget.txt)
4. **O repouso completo não foi qualificado.** O framebuffer vetou a suspensão neste boot. O retorno do painel não demonstra retomada do sistema. [Energia](dados/energia.json)

A publicação contém dados de ensaio selecionados, as diferenças de código e os [hashes dos pacotes locais](origens.txt). Os originais com logs do sistema, caminhos da máquina, binários e ferramentas administrativas ficaram privados. O [manifesto público](SHA256SUMS) identifica os arquivos deste estudo.

[Voltar ao acervo Tahoe Intel](../../README.md)
