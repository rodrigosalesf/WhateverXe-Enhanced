# Do primeiro realinhamento à decisão de encerrar

**29 de dezembro de 2026 · Acer Aspire 5 A515-57.** A pergunta era se uma incompatibilidade observada no caminho de texturas explicava artefatos ou irregularidade de animações no macOS. Cada etapa abaixo descreve o que o ensaio permitiu concluir naquele momento.

| Etapa | Evidência e decisão |
|---|---|
| 01 · Auditoria | A [análise de arquitetura](AUDITORIA.md) e a [matriz de 13 projetos](MATRIZ.md) destacaram o espaçamento entre linhas BGRA8. Os testes da barreira de textura já passavam. A investigação concentrou-se no caso que falhava. |
| 02 · Referência pública | O [primeiro patch](codigo/preliminar.diff) corrigiu a criação da vista e passou nas verificações de 2.268 pixels por cópia e 13.440 por amostragem. O desempenho fora da tela não permitia prever o resultado no painel. |
| 03 · Ativação e recuperação | Na primeira tentativa o arquivo foi trocado em disco e o WindowServer continuou usando o original. Na segunda, o candidato inicializou, mas a recuperação começou antes da medição. O supervisor passou a aguardar a estabilidade da sessão e a verificar o mapeamento em cada cena. |
| 04 · Primeiro A/B válido | [Shared sobre ACI](dados/anterior-shared.csv), alterações 01 e 02. O compositor registrou quatro recusas de 10 × 10 com linha de 48 B, origem Shared e pedido Managed. Nove dos 12 pares de imagens foram idênticos. O restante diferiu em até um nível por canal. A primeira animação em B concentrou 157 dos 165 intervalos longos. |
| 05 · Segundo A/B | [Managed sobre ACI](dados/anterior-managed.csv), alterações 01, 03 e 04. Duas texturas de 10 × 10 foram realinhadas e houve pelo menos oito atualizações. Os primeiros registros apareceram dois segundos após o último bloco. Onze dos 12 pares coincidiram. O p99 do display link ficou em 16,664 ms em A e B. |
| 06 · R1 isolada | A série 01, 03 e 05 preservou a identidade da origem, corrigiu metadados e protegeu o preenchimento. Em três atualizações de 10 × 10 a contagem de pixels antigos caiu de 300 para zero. Esse teste isolado não ativou o plugin globalmente. |
| 07 · R1 no WindowServer | A sessão manual com a instrumentação 06 durou 1 min 45 s. O teste foi encerrado antecipadamente e o supervisor restaurou o ACI. As texturas pequenas foram aceitas e uma de 1180 × 1180 foi [recusada](dados/recusa-r1.txt). |
| 08 · R2 na bancada | A linha de 4.720 B não satisfazia a unidade de 32 B. Com alinhamento a 256 B, a R1 ultrapassava seu teto de 4 MiB. A [R2](codigo/r2.diff) usou cópia limitada, alinhamento a 64 B e atualização das linhas diferentes. O teste com o tamanho exato corrigiu as leituras antigas. |
| 09 · Rodada excluída | A janela perdeu visibilidade na abertura dos Ajustes ao mudar de Espaço. Um par foi concluído. A [rodada parcial](dados/rodada-parcial.json) ficou separada e houve [rollback](dados/supervisor-parcial.csv). A [coleta corrigida](codigo/VISIBILIDADE.md) passou a acompanhar os Espaços e a medir a oclusão. |
| 10 · Repetição e controle | A mesma compilação completou o A/B com oito blocos qualificados. O supervisor [restaurou o original](dados/supervisor.csv). O controle C adicionou quatro blocos com o ACI após o login. Nenhuma chamada detectou a janela oculta. A textura de 1180 × 1180 foi aceita em B durante a segunda abertura. |
| 11 · Escrita por blit | Uma reprodução posterior isolou o atraso de uma escrita no mesmo comando da GPU. A [variante experimental](codigo/blit.diff) corrigiu as sequências exercitadas e passou nos testes de [duas vistas sobrepostas](dados/regioes-blit.csv). Essa variante ficou fora do WindowServer. |
| 12 · Encerramento | A repetição não revelou ganho visual ou de cadência consistente. O uso estático da textura teve custo extra de CPU. A investigação foi encerrada com o ACI original e sem integrar as variantes. |

## R1 e origem da hipótese

| Vista BGRA8 | Passo da origem | Observação na rodada manual |
|---|---:|---|
| 10 × 10 | 48 B | Três realinhamentos. Duas vistas registraram quatro atualizações de 400 B cada. |
| 36 × 21 | 144 B | Cinco realinhamentos. O limite de mensagens de sincronização já tinha sido atingido. |
| 1180 × 1180 | 4.720 B | Uma recusa registrada. A via auxiliar também falhou e o driver usou a cópia inicial. |

A instrumentação da R1 limitava a oito mensagens cada categoria por processo. Os números de realinhamentos e atualizações são mínimos observados. Registros de recusa e de sucesso tinham contadores independentes. A R1 manual confirmou o uso do código, sem comparação visual controlada.

## Como interpretar os primeiros A/B

Nas tabelas anteriores à R1, `pre` e `post` representam o período anterior e posterior ao retorno do **painel**. Nesses ensaios o framebuffer impediu o repouso do sistema. As letras A e B designam o controle e o candidato de cada etapa. A R2 usa o protocolo de [três fases](RESULTADOS.md) e conserva a tentativa incompleta fora dos agregados.

O registro inicial abrange também a cadeia Metal–Vulkan–i915, cor, visual fidelity, boost, cache, composição, execução sem painel e vídeo. Os limites de evidência de cada uma dessas frentes constam na [auditoria inicial](AUDITORIA.md).

[Voltar ao estudo](README.md)
