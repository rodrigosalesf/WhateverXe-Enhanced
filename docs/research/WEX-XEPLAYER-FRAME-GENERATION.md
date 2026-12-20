# Frame Generation colorido e cadência no XePlayer

A branch `experiment/wex-player-color-pacing` parte de `5bf64db`. A rota experimental usa a luma NV12 para estimar fluxo bidirecional, converte os dois originais com a mesma rotina de cor do XePlayer e usa os vetores para reconstruir BGRA. O kernel avalia consistência nas duas direções, usa blending local quando a confiança cai e segura o quadro anterior quando a classificação indica corte. As duas direções reutilizam as pirâmides de luma.

## Executar

```sh
tools/motion/build-player.sh build/player-fg
build/player-fg/XePlayer --frame-gen build/player-fg/Motion.metallib --trace arquivo.mp4
python3 tools/motion/check-player-fg.py build/player-fg build/acer-player-evidence
```

O smoke físico requer FFmpeg, uma sessão gráfica e tela de 60 Hz. Ele abre sete reproduções curtas e registra PTS, tempos do drawable, tipo de apresentação e contagens. Os casos incluem controle nativo, 24 e 30 fps, fonte de 60 fps, 1080p30, P010 e corte brusco. A compilação antiga de `tools/player/main.swift` continua disponível sem o flag de build `WEX_MOTION`.

## Contrato de apresentação

- Um midpoint por par de originais SDR até 1920×1080. O primeiro original é imediato. O início da geração exige intervalos recentes compatíveis e taxa de fonte compatível com a da tela.
- O XePlayer agenda o original seguinte com meia duração de quadro após o midpoint. Há no máximo um original pendente. A janela de validade é limitada a um intervalo da fonte. Seek, pausa, troca de arquivo ou de tela reinicializam a cadência.
- O áudio continua no AVPlayer. O trace compara a posição apresentada com o relógio do item que aciona o áudio. Essa medida não inclui a latência do dispositivo de áudio. Captura acústica/visual ainda é necessária para qualificar sincronismo percebido.
- P010, HDR, Rec.2020 e geometrias fora do limite seguem a rota nativa. Um erro no command buffer de geração desativa o experimento e conserva a próxima apresentação original. Um hold de cena aparece como categoria separada nas contagens.
- Os timestamps são confirmados por `MTLDrawable.presentedTime`. O alvo solicitado e a apresentação confirmada têm colunas separadas. Duas apresentações por par não equivalem a dois quadros originalmente decodificados. [Metal — apresentação programada](https://developer.apple.com/documentation/metal/mtlcommandbuffer/present%28_%3Aattime%3A%29)

## Validação

Os testes Metal verificam as quatro componentes BGRA contra um midpoint de translação inteira em dimensões ímpares, e verificam a retenção integral do primeiro quadro em um corte de cor. Os testes de cadência cobrem 24/30/60, duplicatas, intervalos perdidos, seek, pausa e veto por taxa nominal. A matriz no Acer usa clipes sintéticos e monitora PTS crescentes por apresentação.

A cadência a 30 fps se aproximou de um ciclo de refresh no Acer, com melhora sobre o controle nativo. A latência adicional e a dispersão em 24 fps ainda são visíveis. O classificador de cortes ainda precisa de dados naturais diversificados. O ponto seguinte é reduzir a latência do par mantendo a ordem de apresentação e qualificar A/V com medição externa.

A validação de boot continua [separada](WEX-ACER-BOOT-VALIDATION.md). A execução do XePlayer ocorreu no driver já carregado.
