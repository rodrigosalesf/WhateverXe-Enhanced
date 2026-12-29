# O que mudou com a Managed R2

**Decisão de 29/12/2026 — manter o XeGfx ACI.** Em laboratório a R2 corrigiu um caso de dados desatualizados. Durante a medição no WindowServer a imagem investigada ficou estática. O custo de verificá-la foi mensurável e a cena não mostrou benefício que justificasse uma troca.

[Resumo](README.md) · [Capturas e tempos](Comparacao.html) · [Código](codigo/README.md) · [Dados e método](dados/README.md)

## 1. Por que a R1 recusava a textura

O [registro de recusa](dados/recusa-r1.txt) descreve uma textura BGRA8Unorm de leitura, com uma fatia, um nível e uma amostra. A origem é um buffer Shared e o descritor pede Managed. O buffer de 5.570.560 B tem 960 B além da imagem. O passo de 4.720 B deixa resto 16 na divisão por 32, o que inviabilizou a vista linear nativa neste caminho. A vista auxiliar também falhou. O driver devolveu uma cópia inicial.

| Geometria para 1180 × 1180 | Bytes por linha | Total |
|---|---:|---:|
| Pixels da origem | 4.720 | 5.569.600 B |
| Cópia hipotética da R1, alinhada a 256 B | 4.864 | 5.739.520 B |
| Cópia da R2, alinhada a 64 B | 4.736 | 5.588.480 B |

A R1 tinha um teto de 4 MiB. Com 1.180 pixels de largura, cabiam 862 linhas. A linha 863 ultrapassou o limite. A R2 contabilizou 5.591.040 B após arredondar a reserva para 4 KiB. A diferença entre os dois alinhamentos não é economia frente ao ACI, que não reservava a mesma cópia adicional.

Em [seis ocorrências anteriores](dados/ajustes.csv), a solicitação veio de 27 a 75 ms depois de o WindowServer trazer uma janela dos Ajustes à frente. A seleção parte das ocorrências conhecidas da textura. Não estima quantas aberturas geram esse pedido. Na segunda abertura da fase B, a R2 aceitou a textura no caminho `extended`, [50 ms após a janela](dados/eventos.json). Essa coincidência não identifica o elemento visual nem estabelece vínculo com o vidro.

| Contador do alvo | Resultado |
|---|---:|
| Verificações após o preenchimento inicial | 22 |
| Carga útil examinada | 122.531.200 B |
| Dados recopiados após a criação | **0 B** |
| CPU acumulada | 31,850048 ms |
| Média por verificação | 1,448 ms |
| Maior tempo entre os oito registros individualizados | 8,373 ms |

Os [contadores cumulativos](dados/contadores.csv) atingiram 22 verificações após 1,034 s e mantiveram esse valor até a última amostra, 5,076 s após a criação. O valor de bytes examinados é lógico. Não corresponde a uma leitura direta do tráfego de DRAM. O tempo de CPU exclui criação, espera da GPU e apresentação.

## 2. Como o A/B foi qualificado

A primeira rodada perdeu a janela de teste durante uma troca de Espaço. O supervisor [restaurou o ACI](dados/supervisor-parcial.csv). O único par válido dessa [rodada parcial](dados/rodada-parcial.json) ficou fora dos resultados. A mudança de visibilidade levou à [correção do cliente de coleta](codigo/VISIBILIDADE.md). O binário do candidato foi preservado para a repetição.

No Acer A515-57, i5-12450H, 20 GiB, PCI físico `8086:46A3`, macOS 26.7.3 (25G342), painel 1920 × 1080 a 60 Hz, bateria, escala 1, aparência escura e redução de transparência desligada, cada fase teve dois blocos de fundo móvel e dois com aberturas dos Ajustes. Cada bloco durou aproximadamente oito segundos.

| Fase | Componente | Evidência |
|---|---|---|
| A | ACI original | [Controle antes e depois de cada bloco](dados/mapeamento.csv) |
| B | R2 instrumentada | [Marcador no WindowServer e identidade do arquivo carregado](dados/ativacao.json) |
| C | ACI restaurado após o login | [Controle adicional de quatro blocos](dados/blocos.csv) |

O supervisor conferiu a cópia de recuperação, a assinatura e a troca atômica com trava. Conferiu o processo e o arquivo mapeado antes e depois das oito cenas A/B. A [sequência em segundos](dados/supervisor.csv) registra o término dos blocos em +191 s, a volta ao disco em +192 s, a confirmação do original no WindowServer em +202 s e a limpeza da proteção em +212 s. O prazo de recuperação independente era de 330 s após a preparação. A fase C teve verificações antes e depois do conjunto, sem nova troca.

## 3. Liquid Glass, transparências e composição

A cena SwiftUI de 720 × 420 px usa `.glassEffect(.regular)`, material `.regularMaterial` na região chamada Vibrancy e dois retângulos com opacidades de 42% e 46%. Há listras, linhas finas, gradiente e cantos arredondados. A janela é opaca e contém seu próprio fundo. A medição não cobre a transparência entre janelas independentes do sistema.

Cada versão produziu três capturas por bloco, no início, com o fundo deslocado 72 px e após voltar à origem. As duas primeiras antecedem a animação cronometrada. Nos blocos com os Ajustes, a última vem depois de ocultá-los. A captura é limitada à janela do processo de teste. Não há imagem interna dos Ajustes, amostra contínua dos quadros em movimento ou prova de que a textura 6 compõe o material de vidro.

| Comparação | Pares RGB idênticos | Diferença máxima em 255 |
|---|---:|---:|
| ACI inicial × R2 | 11/12 | 1 |
| ACI inicial × ACI após login | 11/12 | 1 |
| R2 × ACI após login | 12/12 | 0 |

A diferença da primeira imagem também apareceu entre os dois controles ACI. Nas três regiões, o erro absoluto médio máximo A/B foi 0,0216 para Glass, 0,0179 para o material translúcido e 0,0179 para a sobreposição. Todos os blocos responderam ao deslocamento do fundo. As [comparações por região](dados/pixels.csv) e os [resultados das 36 imagens](dados/pixels.json) não sustentam ganho ou regressão visual reproduzível. A repetição não registrou quadros ocultos.

## 4. Cadência no painel de 60 Hz

As taxas abaixo dividem o incremento global de `iop_xe_flip_ok` pela duração somada dos dois blocos de cada condição. Os percentis reúnem os intervalos brutos dos dois blocos, sem contar a pausa entre eles. O comparador exibe a taxa de cada bloco pela janela da primeira à última observação da sondagem, que tem cobertura ligeiramente menor. O limite de 25 ms é uma vez e meia o período nominal de 60 Hz.

| Condição | Flips/s | Chegadas p95 / p99, ms | Chegadas > 25 ms | Flips p95 / p99, ms | Flips > 25 ms |
|---|---:|---:|---:|---:|---:|
| A · fundo | 59,76 | 16,81 / 16,87 | 0/967 | 18,78 / 20,40 | 2/963 |
| B · fundo | 59,65 | 16,80 / 16,87 | 0/967 | 18,79 / 20,19 | 4/961 |
| C · fundo | 59,58 | 16,78 / 16,84 | 0/960 | 17,55 / 18,32 | 6/953 |
| A · Ajustes | 49,28 | 18,85 / 47,28 | 30/889 | 34,13 / 71,46 | 99/779 |
| B · Ajustes | 48,07 | 23,43 / 51,31 | 41/885 | 36,86 / 82,65 | 113/760 |
| C · Ajustes | 46,67 | 27,05 / 53,91 | 49/892 | 49,89 / 82,54 | 120/744 |

Os registros separam o relógio do CADisplayLink, a chegada da chamada à aplicação e a sondagem do contador global. Houve saltos de contador em algumas sondagens. O contador de VBL perdido ficou em zero nos doze blocos. Isso não garante atualização de conteúdo a cada VBL. Não há medida de latência até a emissão de luz pelo painel.

A carga média de um minuto no primeiro bloco foi 2,89 em A, 146,84 em B e 131,79 em C. O login e a restauração de processos dificultam atribuir diferenças ao plugin. A R2 ficou entre os dois controles durante as aberturas e teve uma pausa relevante na segunda delas.

| Segunda abertura | A · ACI | B · R2 | C · ACI |
|---|---:|---:|---:|
| p99 entre chamadas, ms | 26,54 | 41,09 | 23,77 |
| Maior pausa entre chamadas, ms | 297,12 | **389,34** | 61,75 |
| Maior intervalo na sondagem dos flips, ms | 303,03 | **367,81** | 67,45 |
| Chamadas > 25 ms no segundo após a janela vir à frente | 4 | 7 | 2 |

A pausa mais longa em B começou cerca de 445 ms após a criação da textura. A proximidade temporal e os 31,85 ms de CPU acumulados ao longo de várias verificações não explicam uma pausa de 389 ms entre duas chamadas. O número de operações acima de 33 ms registradas pelo ACI permaneceu em 20 antes e depois do bloco. O contador não cobre pausas entre operações. A amostra foi curta e a ordem das fases foi fixa.

[Doze blocos A/B/C](dados/blocos.csv) · [Distribuições das três fases](dados/cadencia.json) · [Eventos alinhados à janela](dados/eventos.json)

## 5. Correção dos pixels na GPU

O cliente de teste cria a vista, lê o padrão inicial e muda os quatro canais em três padrões novos. A referência é calculada na CPU e a leitura passa pela GPU em blit ou shader de fragmento, seguida de leitura de volta. Conferimos cada pixel atualizado, a origem, os metadados e a área de preenchimento do destino. Os números da tabela são divergências por método nas três atualizações com escrita da CPU. A primeira imagem estava correta em todos os casos.

| Dimensão | ACI | Managed R1 | Managed R2 |
|---|---:|---:|---:|
| 10 × 10 | 300 | 0 | 0 |
| 36 × 21 | 2.268 | 0 | 0 |
| 1180 × 862 | 3.051.480 | 0 | 0 |
| 1180 × 863 | 3.055.020 | 3.055.020 | 0 |
| 1180 × 1180 | 4.177.200 | 4.177.200 | **0** |

Com os 5.570.560 bytes exatos do WindowServer, tanto a escrita pela CPU quanto uma escrita pela GPU já concluída, seguidas de leitura por blit ou shader, deram 4.177.200 pixels antigos por combinação no [ACI](dados/texturas.csv) e na [R1](dados/texturas.csv), contra zero na [R2](dados/texturas.csv) e no [build do A/B isolado](dados/texturas.csv). O campo `dst` do CSV é o passo de leitura de volta de 4.864 B. A linha da vista interna realinhada tem 4.736 B.

A [matriz de 123 casos](dados/texturas.csv) inclui controles negativos. Desligar as opções reproduziu o ACI, habilitar somente o caminho anterior reproduziu a R1 e a opção R2 sozinha não acionou a correção. A textura grande com descritor **Shared** continuou desatualizada, embora a origem da textura Managed também seja um buffer Shared. A correção se restringe ao descritor Managed elegível. As vistas nativas com linha de 4.736 e 4.864 B passaram.

## 6. Ordenação, memória e custo

[Resumo das medições de custo](dados/perfil.json) · [Ensaios de ordenação](dados/ordenacao.csv)

A R2 lê os dados antes do envio. Se um blit da GPU modifica a origem dentro do mesmo `MTLCommandBuffer`, essa comparação é antecipada demais. O problema foi medido **depois** da rodada de interface. Nos casos `inline` e `split`, os 22.278.400 bytes das quatro leituras em cada caso correspondiam à versão anterior. A variante experimental emite uma transferência do buffer para a imagem na ordem dos blits. Ela não foi carregada no WindowServer.

| Escrita seguida de leitura, linha de 4.720 B | ACI / R1 | R2 | R2 com opção de blit |
|---|---|---|---|
| Espera pela conclusão do produtor | Antigo | Correto | Correto |
| Dois comandos na mesma fila | Antigo | Correto | Correto |
| Filas distintas com evento explícito | Antigo | Correto | Correto |
| Dois codificadores no mesmo comando | Antigo | Atraso de uma escrita | Correto |
| Sinal e espera no mesmo comando | Antigo | Atraso de uma escrita | Correto |

Os controles nativos de 4.736 B passaram nas cinco sequências. A [R2](dados/ordenacao.csv), a [opção desligada](dados/ordenacao.csv) e a [opção ligada](dados/ordenacao.csv) reproduzem a diferença. Em [24 ensaios de cor](dados/cores.csv), a opção corrigiu os casos desalinhados por blit e shader, inclusive com origem deslocada. Em três configurações, 30 modificações parciais de buffer, preenchimento ou textura para buffer passaram em duas vistas sobrepostas. Cada configuração verificou 83.544.000 pixels e três ciclos de liberação. [Resultado das regiões](dados/regioes-blit.csv)

- **Concorrência.** Duas filas, quatro comandos pendentes por etapa e seis etapas totalizaram 24 leituras e 33.417.600 pixels por configuração. Seis atualizações foram completas e dezoito não exigiram cópia. Passaram o [padrão](dados/memoria/concurrent.txt), a [submissão antecipada desligada](dados/memoria/sync.txt) e a [opção de ponteiros da origem](dados/memoria/lift.txt).
- **Memória.** O limite adicional é 8 MiB por textura e 16 MiB por processo. Três vistas consumiram 16.773.120 B contabilizados. A quarta voltou à cópia inicial. A altura 1771 passou e 1772 caiu na alternativa. O acionamento explícito do mecanismo de descarte ACI também impediu uma nova reserva. O contador voltou a zero em cinco ciclos. O teto não mede RSS, outras texturas ou o custo de todas as alocações da GPU. [Orçamento](dados/memoria/budget.txt)
- **Testes de regressão.** [Quatro compilações](dados/regressao.csv) passaram em 59 verificações de limites, metadados, sete testes de composição e 13.440 pixels amostrados. A [suíte ACI](dados/regressao-host.txt) passou. O código de orçamento, com oito threads e 80 mil tentativas, passou com [ASan/UBSan](dados/regressao-host.txt) e [TSan](dados/regressao-host.txt) em execuções separadas. Os testes de CPU não demonstram aceleração gráfica.

A [sonda de cópia](dados/memoria/copia.json) mediu 24 leituras por padrão, após aquecimento. Em origem estática, uma linha alterada e quadro inteiro alterado, as medianas de CPU foram 0,759, 0,704 e 0,742 ms. As medianas de tempo de GPU informado pelo driver foram 0,409, 0,424 e 0,483 ms. Os bytes copiados foram respectivamente 0, 4.720 e 5.569.600 por atualização. Evitar cópias não elimina o custo de procurar mudanças.

Outro ensaio intercalou três séries de 22 leituras com três aquecimentos por série. As [66 observações por variante](dados/perfil.csv) abaixo medem o intervalo do envio à conclusão, fora da tela. A imagem estática dá à cópia inicial do ACI um caso favorável. Ela não avalia a correção após mudanças.

| Caso | Mediana, ms | p95, ms |
|---|---:|---:|
| ACI, estática, 4.720 B | 1,339 | 1,813 |
| R2, estática, 4.720 B | 1,673 | 2,730 |
| R2 com opção de blit, estática, 4.720 B | 1,476 | 2,738 |
| R2, vista nativa estática, 4.736 B | 0,935 | 1,223 |
| Opção de blit com escrita e leitura, vista nativa, 4.736 B | 1,529 | 1,896 |
| Opção de blit com escrita e leitura, 4.720 B | 2,642 | 4,294 |

## 7. Energia e limites

Os [perfis de bateria e tomada](dados/energia.json) mantiveram `hibernatemode 0`, `standby 1` e os atrasos de 10.800 e 86.400 segundos. Nas primeiras rodadas o painel apagou e voltou. O framebuffer do boot vetou o repouso e o contador de suspensão permaneceu em zero. Na R2, a política de energia, o boot e o repouso foram preservados. **Suspensão completa e retomada continuam sem validação.**

A cena não mede o conteúdo dos Ajustes, a transparência entre janelas, o Dock, o Mission Control ou a emissão de luz do painel. O estudo não identifica um componente de Liquid Glass associado à textura. A variante de blit ainda não cobre todos os produtores de compute, vistas tardias e falhas de alocação. A frente foi encerrada sem integração.

[Índice das 27 referências](REFERENCIAS.md) · [Histórico](HISTORICO.md)
