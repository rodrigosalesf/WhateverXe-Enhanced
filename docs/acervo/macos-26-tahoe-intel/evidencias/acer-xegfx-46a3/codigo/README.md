# Código arquivado para estudo

As diferenças abaixo pertencem ao plugin Metal do **XeGfx**. Nenhum desses arquivos faz parte da compilação do WhateverXe. Não há binários, instaladores, chaves de assinatura ou serviços de ativação neste diretório. As variantes de diagnóstico documentam o que foi medido e não são candidatas à distribuição.

## Como ler as revisões

O [primeiro protótipo](preliminar.diff) partiu do [XeGfx público em 2adf648](https://github.com/rodgod-rr/XeGfx-intel-drivers/tree/2adf648579efb06c8811afbbd92fc505f92bc977). O restante da série usou a base local ACI `d1c9ac080fdb7572266ab2335fe56b628b9a3441`. As duas bases têm conteúdo diferente. Os identificadores de origem, destino e árvore são da pesquisa em XeGfx, não do histórico Git do WhateverXe. A base local completa e as dependências de compilação não são distribuídas aqui.

| Revisão | Derivação | Alteração | Validação |
|---|---|---|---|
| [R1](r1.diff) · `9d8bb9e` | ACI | Mantém a identidade da origem e atualiza vistas pequenas de leitura. Teto de 4 MiB. | Bancada. A sessão manual usou também o diagnóstico histórico 06. |
| [R2 opcional](r2.diff) · `db28d67` | R1 | Aplica limites de memória ao realinhamento ampliado e compara os pixels por linha. | Bancada. O A/B usou a derivação instrumentada. |
| [Telemetria](telemetria.diff) · `4c7d1c0` | R2 | Distingue falha de uma vista da escolha final e contabiliza reservas, verificações, bytes e CPU. | Medições em processos de teste. |
| [Observação no compositor](observacao-ws.diff) · `ee4151b` | Telemetria | Registra a ativação e amostras específicas do alvo 1180 × 1180. | Variante efetivamente carregada no WindowServer nas duas rodadas da R2. |
| [Blit](blit.diff) · `88ffe17` | R2 sem telemetria | Ordena a atualização das vistas já existentes depois de determinadas escritas no mesmo comando. | Apenas laboratório, desenvolvida após o A/B. |

A [diferença acumulada do ACI para a R2](aci-para-r2.diff) tem o mesmo destino que a sequência R1 seguida de R2. A variante de blit e a instrumentação partem separadamente dessa revisão. O [inventário das árvores](revisoes.csv) permite distinguir as duas derivações.

## Primeiros A/B e sessão manual

| Ensaio | Alterações históricas sobre o ACI |
|---|---|
| Primeira comparação | [01 · linhas BGRA8](historico/01.diff) e [02 · diagnóstico Shared](historico/02.diff) |
| Segunda comparação | 01, [03 · pedidos Managed](historico/03.diff) e [04 · diagnóstico Managed](historico/04.diff) |
| R1 isolada | 01, 03 e [05 · identidade do recurso e limites](historico/05.diff) |
| R1 manual | 01, 03, 05 e [06 · observação da R1](historico/06.diff) |

As alterações 02, 04 e 06 pertencem a etapas diferentes. A numeração não descreve uma sequência para aplicar inteira. A série 01, 03 e 05 reproduziu a árvore de `9d8bb9e`.

## Condições e limites

- A vista linear nativa tem preferência. O caso ampliado usa um buffer Shared visível à CPU e um pedido Managed 2D BGRA8Unorm de leitura, com uma camada, uma amostra e um nível. A origem e o passo respeitam unidades de quatro bytes. Os getters mantêm a geometria da origem. A vista de compatibilidade continua Shared.
- O caminho ampliado arredonda o passo para múltiplos de 64 B e a reserva para páginas de 4 KiB. Limites adicionais de 8 MiB por recurso e 16 MiB por processo. O custo de verificar todas as linhas permanece quando os dados não mudam. Um ponteiro estável e a ausência de `didModifyRange` não provam que a CPU não escreveu na origem.
- A comparação no envio pode anteceder uma escrita da GPU codificada no mesmo comando. O experimento de blit usa transferências ordenadas para vistas já registradas. Ainda não há cobertura geral de compute, escritas concorrentes sem sincronização, vistas criadas após a codificação do produtor ou falhas de alocação.

## Compilação e verificação

A pesquisa usou Apple Clang 21, SDK do macOS 26.5, x86_64 e dependências Vulkan. As quatro compilações da R2 foram reproduzidas byte por byte antes da assinatura de sessão. Para arquivar, as diferenças foram conferidas em índices Git temporários com as bases de origem. As árvores de destino das cinco revisões, do diff acumulado e das duas sequências completas coincidiram. A conferência de um patch avalia o conteúdo do código. A ativação no compositor foi verificada separadamente.

| Fonte de ensaio | Uso |
|---|---|
| [Vistas BGRA8](ensaio/tiled-refresh.m), [limites](ensaio/bounds.m) e [metadados](ensaio/metadata/metadata.m) | Conferir pixels, identidade, preenchimento e vida útil. |
| [Ordenação](ensaio/gpu-order.m), [cor](ensaio/inline-refresh.m) e [vistas parciais](ensaio/gpu-regions.m) | Separar escrita concluída, filas e escrita dentro do mesmo comando. |
| [Concorrência](ensaio/stress.m), [orçamento](ensaio/memory-test.c) e [perfil](ensaio/profile.m) | Examinar limites por processo e o custo de verificar linhas estáticas. |
| [SwiftUI](ensaio/Cena.swift), [visibilidade](VISIBILIDADE.md), [sondagem](ensaio/analise/Poll.c) e [comparação RGB](ensaio/analise/Compare.c) | Entender o recorte de tela, a temporização e as regiões medidas. |

As fontes documentam a bancada. A vista SwiftUI está separada da automação de sessão. Os programas Metal dependem do ambiente XeGfx de teste, com os controles de hardware em [LabDevice.h](ensaio/LabDevice.h).

## Origem e avisos

O [renderfix do ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl/blob/d7e7ec7dea8ce13d08e03e760c397a3461e6952c/metal-stack/xeflip/renderfix-plugin.patch) motivou o realinhamento. A extensão Managed, os limites de memória e a ordenação foram investigados para o Acer. A correção de barreira da referência não entrou na série.

O [aviso do XeGfx](licencas/NOTICE) identifica a origem do plugin em NullMoth Systems e os termos [PolyForm Noncommercial 1.0.0](licencas/PolyForm-Noncommercial-1.0.0.md) de `plugin/` e suas modificações. O acervo preserva também a [licença geral do XeGfx](licencas/LICENSE), os [créditos dos testes de referência](licencas/Testes-ThinkBook-NOTICE) e a [licença dos testes](licencas/Testes-ThinkBook-LICENSE). A licença geral do repositório hospedeiro não substitui esses avisos.

[Voltar ao estudo](../README.md)
