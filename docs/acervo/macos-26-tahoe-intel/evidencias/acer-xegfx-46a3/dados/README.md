# Como conferir as medições

Os CSV usam vírgula como separador e ponto decimal. Este recorte mantém os dados de teste e os tempos relativos. Os arquivos não contêm contas do sistema, endereços de memória, identificadores de processo ou janelas de outros aplicativos.

## Janela, painel e tempo

A é o XeGfx ACI inicial, B é a Managed R2 instrumentada e C é o ACI restaurado após o login. Cada fase tem dois blocos de fundo móvel (`idle`, `quiet`) e duas aberturas dos Ajustes (`open`, `again`). A [rodada interrompida](rodada-parcial.json) foi excluída. Os arquivos [anterior-shared.csv](anterior-shared.csv) e [anterior-managed.csv](anterior-managed.csv) pertencem aos experimentos anteriores à R1 manual.

1. Em [blocos.csv](blocos.csv), verifique os 12 blocos e a visibilidade. A taxa global por condição em [condicoes.csv](condicoes.csv) é a soma dos dois incrementos de flips dividida pela soma das duas durações. Por exemplo, nas aberturas em B houve 776 flips em 16,143943228 s, ou 48,068 flips/s.
2. Em [intervalos.csv](intervalos.csv), `link` representa a sequência de marcas do CADisplayLink, `arrival` a chegada da chamada ao cliente e `poll_all` a observação de mudanças do contador global. Os campos de tempo estão em nanossegundos. `incremento_flips` só se aplica à sondagem. Valores acima de um indicam mudanças agrupadas. Não é possível distribuir essas mudanças no tempo com precisão.
3. Para o p99, reúna os intervalos dos dois blocos da mesma fase e condição, sem inserir o intervalo entre blocos. Ordene os tempos e use a posição `ceil(0,99 × n)`, com a primeira posição igual a 1. O limiar de 25 ms é estrito. A diferença de dois relógios convertidos para nanossegundos pode alterar o último decimal de uma estatística arredondada.
4. [cadencia.json](cadencia.json) preserva as distribuições originais. `poll` exclui saltos do contador. `measured_fps` usa a cobertura entre a primeira e a última sondagem de cada bloco. Essa janela pode ser menor que a duração total usada em `condicoes.csv`. Nenhuma dessas taxas representa diretamente imagens distintas emitidas pelo painel.

[Mapeamento dos oito blocos A/B](mapeamento.csv) · [Ativação](ativacao.json) · [Retorno ao ACI](retorno.json) · [Supervisor](supervisor.csv) · [Supervisor da rodada parcial](supervisor-parcial.csv) · [Energia](energia.json)

## Imagem e textura

- [capturas.csv](capturas.csv) identifica 36 arquivos de 720 × 420 px por fase, bloco e instante. Há cinco arquivos distintos por conteúdo. `t0` e `t72` são capturas antes da animação, com o fundo na origem e deslocado 72 px. `return` é a volta à posição inicial. A janela de ensaio contém seu próprio fundo.
- [pixels.csv](pixels.csv) e [pixels.json](pixels.json) incluem as comparações A/B, A/C e B/C, movimento e repetição. As chaves terminadas em `.png` correspondem aos pares A/B. Os prefixos `AC-` e `BC-` identificam as demais comparações entre fases. `different` conta pixels com qualquer desvio RGB. `over2` conta os que excedem dois níveis em pelo menos um canal. `MAE` é o erro absoluto médio nos três canais. [Regiões e conversão para sRGB](../codigo/ensaio/analise/Compare.c)
- [recusa-r1.txt](recusa-r1.txt) preserva o diagnóstico da vista inicial. [ajustes.csv](ajustes.csv) relaciona o pedido da textura à janela dos Ajustes. [eventos.json](eventos.json) separa o segundo anterior e o posterior à ordenação da janela, usando os intervalos pelo instante de término. O tempo de abertura inclui outros componentes do sistema.
- [contadores.csv](contadores.csv) registra acumulados do alvo desde a criação. Há repetições quando um evento de outra textura inclui os mesmos totais. A sequência passa de 8 a 22 porque a sonda limitava as mensagens individuais. O último valor é o total observado. Não some as linhas.

## Laboratório

| Dados | Interpretação |
|---|---|
| [123 casos de textura](texturas.csv) | `expect=stale` documenta uma falha conhecida ou um controle negativo. `wrong` e `stale` contam pixels nas três atualizações. `pitch` mede o passo da origem e `dst` o passo usado na leitura de volta, em bytes. A suíte `exact` reproduz a alocação observada de 5.570.560 B. |
| [60 ensaios de ordenação](ordenacao.csv) | Cinco sequências e dois passos por variante. `wrong` conta bytes em quatro leituras. `done`, `queue` e `event` separam os produtores. `inline` e `split` reúnem escrita e leitura no mesmo comando. |
| [24 testes de cor](cores.csv) | O campo `wrong` volta a contar pixels. `shader` distingue a amostragem de uma cópia de leitura. |
| [90 escritas parciais](regioes-blit.csv) | Três configurações, 30 casos em cada uma. Método 0 copia um buffer, 1 preenche uma faixa e 2 transfere de textura para buffer. Cada escrita foi conferida em duas vistas. |
| [Custo da cópia](memoria/copia.json) e [orçamento](memoria/budget.txt) | Uma origem estática, uma linha alterada e um quadro alterado. A reserva extra não representa a memória total do processo. |
| [Duas filas](memoria/concurrent.txt), [envio síncrono](memoria/sync.txt) e [alternativa de ponteiros](memoria/lift.txt) | 24 leituras com o produtor já sincronizado em cada configuração. |
| [Amostras de perfil](perfil.csv) e [medianas](perfil.json) | Três séries de 22 observações após aquecimento. Os sufixos identificam o passo e se houve escrita. `wall` mede envio até conclusão, em ms. |
| [Regressões](regressao.csv) e [testes de CPU](regressao-host.txt) | Limites, metadados, barreiras, renderização, amostragem e verificações com sanitizadores. |

Em `texturas.csv`, `aci` é a referência, `r1` e `r2` são os candidatos de bancada, `ws` é o binário instrumentado testado isoladamente. `off` desliga as opções, `r1mode` mantém o comportamento anterior, `trace` habilita a sonda e `r2alone` testa a opção ampliada sem o mecanismo base. Em `ordenacao.csv`, `blitoff` e `blit` separam a variante posterior com a correção desligada e ligada.

[Relatório](../RESULTADOS.md) · [Voltar ao estudo](../README.md)
