# Objetivo e critérios do estudo

A investigação buscou uma melhoria perceptível de qualidade visual, fluidez e estabilidade do XeGfx em um Acer Aspire 5 com Alder Lake-P. WhateverXe foi uma referência de qualidade visual. O ensaio não comparou dois drivers diferentes no mesmo painel.

| Pergunta | Evidência consultada |
|---|---|
| Quais ideias dos projetos de outros notebooks são aproveitáveis no 46A3? | [Matriz por mecanismo, compatibilidade e revisão](MATRIZ.md) |
| Em que etapa do caminho Metal, Vulkan, i915 e apresentação ocorre a divergência? | [Auditoria da pilha e referência pública](AUDITORIA.md) |
| Uma vista de leitura de um buffer recebe os novos pixels da CPU e da GPU? | [Casos de textura](dados/texturas.csv) e [ordenação](dados/ordenacao.csv) |
| O compositor usou o código durante a medição? | [Verificação do mapeamento](dados/mapeamento.csv) e [contadores](dados/contadores.csv) |
| O vidro, as transparências e a cadência em 60 Hz melhoraram? | [Medição por região](dados/pixels.csv), [cadência](dados/condicoes.csv) e [controle após a restauração](dados/ativacao.json) |
| O sistema suspendeu e retomou? | [Estado de energia](dados/energia.json) e [distinção entre painel e sistema](HISTORICO.md) |

O critério de integração exigia um ganho reproduzível na interface, correção de imagem, memória e ordenação sob controle, cadência sem regressão e estabilidade. O registro distingue código escrito, compilado, executado em bancada, carregado no compositor e validado para a situação de uso. A [decisão final](RESULTADOS.md) manteve o ACI.
