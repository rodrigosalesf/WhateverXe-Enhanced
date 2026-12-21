# Phase II — limitações e critérios de promoção

**Estado: experimental, não RC.** O código existe e algumas partes foram executadas na GPU física. O bloqueio de pixels invalida declarar esta versão pronta para instalar ou publicar como candidata.

## Resultado científico

A faixa N4 está demonstrada para o quad direct trivial na interface WEXGraphics, e N3/N4 para os hosts baseline e linkage opt-in. A N5 de igualdade para o conjunto de comandos NÃO está satisfeita: o primeiro teste instanced usa clear azul como referência e desenha duas instâncias esperadas verde/azul; a leitura exibe somente a cor do clear. As mesmas imagens MTL direto bruto de controle mostraram vermelho, verde e azul, portanto não é ausência de Metal. Um shader usou parâmetros constantes alocados corretamente para tirar o direct do estado de imagem em branco. A causa da falha instâncias permanece aberta: cor da instância, validação de layout e vários reinterpret casts foram investigados, sem resultado suficiente para promoção. Não existe prova de equivalência do conjunto de cores, índice, indirect, GPU arguments e compactação.

O host A/B Motion retirou recursos, com contadores do pool distinguindo alloc/reuse, mas dois output hashes diferiram (BGRA índice 1) e repetições do baseline parecem variar. Não está isolado se o motivo é lifecycle/fence, readback, staging/cut ou bug de backend. A variação não serve nem para afirmar melhoria nem para descartar como “fixture”. O protocolo de fixtures e releases deve ser revisto antes de outra rodada.

Não foi produzida nenhuma medição intercalada válida de P50/P95/P99 para a família completa de estratégias. Não há prova de desempenho de encoder, cadeia GPU, escolha adaptativa, supressão de comandos redundantes, energia ou frame pacing nesta fase. O driver e os aplicativos instalados não mudaram. Não há ganho mensurável Phase II sobre a baseline (N6), nem estabilidade prolongada N7.

## Riscos / trabalho antes de uma RC

- **Carregamento/alocação de PSO e sincronização:** não está qualificado sob concorrência; completion não certifica a correção dos pixels; retenção de recursos deve durar até o consumo apresentar ou o copy-back ser confirmado.
- **Validação:** politica de re-entradas, offsets alinhados, dimensões extremas, contas de budget, width×height×format, `indexCount` e a conversão para layouts, empacotamento nativo 20 B indirect são ainda necessidades; estrito/overflow não está demonstrado.
- **Evicção e retenção:** reuso observado em contadores não certifica o conteúdo; falta um teste de pressão de memória e de execução prolongada antes de prometer baixas alocações. Não usar `release` manualmente enquanto GPU ainda referencia.
- **Persistência/arquivos:** `MTLBinaryArchive` continua inválido nesta máquina; cache in-memory não é archive. `MTLIndirectCommandBuffer` continua não usado.
- **WEX Motion:** o core e API opt-in compilam; o executor A/B falhou equivalência. Processar source NÃO prevê captura automática; a captura exige autorização Screen Recording do usuário e não foi iniciada. FrameGen e upscaling preservam implementações históricas mas não foram re-qualificados no ciclo Phase II, especialmente P010 e HDR: a rota P010 é SDR, saída BGRA8, corte mantém hold.
- **XePlayer:** decodificação AVFoundation/stream CPU, não encoder por hardware. Build/linkagem sem prova de sessão com players, YUV→RGBA e apresentação. O acesso a display, sleep/resume, monitor externo não foi regressado nesta fase.
- **Kext:** build reproduzível do main sem patch; `tools/build.py` gera nominal 0.8.5. A build instalada é 0.9.0 e não deve ser substituída por artefato reprodutível nominal mais antigo. Não houve nova kext Phase II; não se deve exportar um símbolo divergente e anunciar upgrade.

## Procedimento de instalação segura (até existir RC qualificada)

**Não há pacote de instalação experimental aprovado.** A preparação local para executar os executáveis é reversível: extrair em pasta nova fora de `/Applications` e `/Library/Extensions`; manter o XePlayer baseline e o WEX Motion baseline separados. Não ativar `--wex-graphics` num uso de vídeo normal por enquanto. Para testes preliminares no lab, o motor está carregado via `@loader_path`, mas os executáveis opt-in continuam ligados a fonte preliminar e os outputs não são equivalentes.

Se o usuário optar por validar uma futura RC experimental somente depois dos testes: fotografar o estado com hashes (já presentes em `work/logs/baseline/efi-sha256.txt`), copiar a EFI para uma pasta de backup identificada, usar mídia de arranque separada, aplicar alterações em Diretório/LibraryS/E sobre cópia reversível sem tocar a EFI principal, gerar hashes antes/depois; uma ativação só após boot positivo pode ser proposta em operação separada. Reverter no caso de boot/Metal/ecrã vermelho restabelecendo árvore original verificada ou arrancando a EFI de backup; não copiar binários históricos por cima de um kexe superior. Nada deste procedimento foi executado.

Para reverter apenas a validação local, eliminar a pasta experimental produzida no workspace, remontar checkout base `d0065a4` ou descartar `native/` novo. A instalação continua intacta sem ação. Nenhuma reinicialização foi necessária. A impossibilidade de testar boot/fisicamente o driver novo é um bloqueio constatado, não um resultado de performance.
