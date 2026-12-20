# Operation Native Experience

A branch `experiment/wex-native-experience` parte de `fba99e0`. O código distribuído termina em `3fdaa734f5a05d30b847e4d2525ab8dc659a2c5f`. O app, o Core, o XePlayer e os shaders foram compilados no Acer Intel Xe-LP 46A3, macOS 26.7.3 build 25G342, painel interno 1920×1080 a 60 Hz. As medições físicas deste ciclo usaram o par estável de kexts em execução.

[GitHub Actions do código compilado](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50572559409) · [Artefato Intel](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50572559409/artifacts/17344380388) · [Referência CPU](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50572559409/artifacts/17343977913)

## Mudanças e evidências

| Capacidade | Antes | Agora | Maturidade e evidência |
|---|---|---|---|
| Frame Generation externo | Produção de pouco FG no ensaio anterior | Limite selecionável para fonte de 30 fps, prioridade para o original associado ao intermediário aceito e classes distintas para corte e amostra sem mudança | Protótipo físico. AppKit 86 → 94 e AVKit 77 → 90 intermediários em 180 apresentações, com FG ativado nos dois braços |
| Frame pacing externo | A fila de captura entregava amostras mais rápido que a prévia | A prévia mantém uma única amostra recente e só consome após obter o drawable. Em 30 fps, a fila recebeu menos amostras excedentes | AppKit 128 → 27 e AVKit 120 → 21 substituições da amostra mais recente. Resultados do modo automático e do modo para fonte de 30 fps da mesma build |
| Aplicações convencionais | Janela AppKit de ensaio | AppKit animado e vídeo AVKit em processo separado. Controles por identificador do app, seleção de janela, app e monitor | Teste físico curto. 180 apresentações nativas por app e por monitor |
| Navegador | Sem ensaio controlado | Chrome com vídeo local gerou 61 intermediários em 120 apresentações no modo 30 fps. Canvas local gerou 1, com 63 amostras classificadas como sem mudança | Compatibilidade parcial. Evidência em `Validation/ApplicationCompatibility` |
| Tela cheia e destino | Prévia em janela | Tela cheia do macOS e seletor de tela de saída quando houver mais de uma. Botões Origem e Bypass | Implementado. Teste físico em um painel. Segundo monitor e operação prolongada em tela cheia pendentes |
| Jogos | Sem matriz validada neste caminho | Sem ensaio novo em jogo | Pendente |
| Super Resolution | EASU espacial disponível | Escala e FG podem funcionar juntos na prévia com bypass imediato | Execução física conjunta. Qualidade espacial comparativa e estabilidade prolongada pendentes |
| Optical Flow | Fluxo por blocos, checagem bidirecional e corte colorido | A classificação GPU separa amostras iguais nos pontos inspecionados. O núcleo de fluxo também aceita luma de 16 bits | Testes de pixel Metal e referências CPU. Qualidade em cenas de jogo pendente |
| Latência | Telemetria limitada na captura externa | Timestamp real do drawable, intervalo e atraso a partir da chegada do frame no host | Chrome vídeo P95 135,23 ms e AVKit P95 98,25 ms no modo fonte 30 fps. Os valores excluem etapas anteriores à chegada no host e não medem input-to-photon |
| P010 | Reprodução nativa em 10 bits de entrada | `--p010-fg` opt-in para SDR, com luma R16Unorm e reconstrução RGBA16Float. Saída de 8 bits | XePlayer/HEVC SDR com 155 intermediários na matriz, PQ com zero. Teste Metal confirmou ponto médio menor que um passo BGRA8 |
| CoreAnimation, composição e fluidez do sistema | Sem mudança global validada | Sonda de apresentação compara o temporizador do MTKView com CAMetalDisplayLink | Sonda de app. Resultado insuficiente para trocar o caminho padrão. WindowServer e Liquid Glass seguem sem alteração |
| Metal headless, scheduler e energia | Linha de base existente | Mesmo par candidato GPE compilado do checkpoint 9a81370. Preservados os controles de validação offscreen | Boot positivo, gestão de energia e estabilidade prolongada pendentes |

### Original e intermediário são contagens distintas

No replay de janela AppKit, o modo de 30 fps passou de 27,83 a 37,04 apresentações/s, com P95 de intervalo de 83,32 a 50,01 ms. No AVKit, passou de 37,30 a 39,93 apresentações/s com P95 de intervalo de 50,03 a 50,01 ms. No Chrome vídeo local, passou de 30,91 a 37,19 apresentações/s e gerou 54 → 61 intermediários. As contagens de originais representam amostras da captura efetivamente apresentadas. O modo nativo do AVKit apresentou 26,85 amostras/s. O modo FG de 30 fps apresentou aproximadamente 18,9 amostras originais/s e 20 intermediários/s, além de amostras repetidas. Alguns originais se perdem antes da seleção do par sob pressão da fila. A prévia ainda precisa preservar mais originais e baixar o atraso antes de servir para uso interativo mais exigente.

### Regressão física do XePlayer

A matriz de nove casos passou para SDR 24, 30, 60 e 1080p30, controle de PTS crescente, cortes, P010 nativo, P010 SDR com FG e PQ com fallback nativo. O clipe estático com corte exibiu um hold de corte e zero intermediários sintéticos. O replay WXF1 confirmou 66 originais e 4 descartes tardios sem FG, 64 originais e 4 descartes na revisão anterior e 71 originais, 44 sintetizados e zero descartes no candidato. A validação offscreen em GPU Intel confirmou pixels do scaler, rejeição de aliasing, translação de blocos bidirecional, fallback de corte e importação IOSurface NV12/P010.

### Sonda de apresentação nativa

Em duas séries de 180 submissões, MTKView confirmou 178 apresentações em ambas, P95 de intervalo de 33,33–33,35 ms e P95 de callback até apresentação de 115,09–127,59 ms. CAMetalDisplayLink confirmou 153 e 160, com P95 de intervalo de 33,34–49,98 ms e P95 de callback até apresentação de 63,02–66,53 ms. A tentativa no caminho de captura também não completou o smoke no prazo do ensaio. O temporizador MTKView ficou como padrão. A alternativa de mandar o original logo após a conclusão do comando Metal não aumentou consistentemente a saída. O kit inclui a sonda para repetir `wex-native-pacing mtk 180` e `wex-native-pacing link 180`, com o mesmo painel e carga.

### Boot da kext

| Bundle | Candidato | Carregado durante os ensaios |
|---|---|---|
| WhateverXe 0.9.0 | `DC745998-3E54-3209-A02A-BFF1776263D0` | `60C21DD8-73B5-3E66-A588-13E560934558` |
| AppleIntelTGLCompat 0.8.1 | `9A8B4650-A5AC-3C42-9DF7-53398A459BEC` | `FF6D035A-A77A-30B9-A30D-0193B1018C94` |

Foram reconferidos os hashes e a arquitetura x86_64. O teste anterior em uma EFI de fixture passou no ocvalidate de OpenCore 1.0.8. O controle negativo deste ciclo rejeitou a sessão atual e os UUIDs estáveis. A EFI do SSD ficou preservada. O próximo teste requer mídia externa com Test-EFI e inicialização pelo menu de boot. Depois do boot, o verificador exige os UUIDs candidatos e executa os controles Metal. [Procedimento de validação](WEX-ACER-BOOT-VALIDATION.md)

## Reprodução

- Build do app/Core com `tools/motion/build-app.sh build/native-app`.
- Build do XePlayer com `tools/motion/build-player.sh build/native-player`.
- Matriz física com `python3 tools/motion/check-player-fg.py build/native-player build/player-evidence`.
- Capture a fixture AppKit com `python3 Validation/check-capture.py 'Applications/WEX Motion.app' Validation/wex-capture-fixture /caminho/novo` a partir do ZIP. Use `--video clipe.mp4` para AVKit ou `--source application --modes native` e `--source display --modes native` para ensaiar os outros filtros.
- Para Chrome, coloque um MP4 SDR de 30 fps com nome `chrome-30.mp4` ao lado de `Validation/ApplicationCompatibility/chrome-video/video.html`. Rode `check-chrome-local.py` com o app, o HTML e um diretório novo. O Chrome usa perfil temporário. O pacote inclui também a fixture Canvas e seu trace.

## Próxima investigação

Medir o tempo de retenção das superfícies ScreenCaptureKit e o número de originais que chegam a cada janela de apresentação. Usar pares de replays com duração fixa, mesma fonte e a fila de originais como critério de avanço antes de aumentar a quantidade de síntese.
