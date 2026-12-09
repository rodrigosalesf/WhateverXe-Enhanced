# Matriz de regressões
Relatos do usuário: Acer Aspire A515-57, i5-12450H, Xe-LP 8086:46A3, painel N156HGA-EA3 de 6 bits, Tahoe. Histórico de melhoria de animações, Mission Control, rolagem e cores; HDMI vídeo funciona mas áudio ausente; suspensão problemática; logotipo vermelho/fragmentado ao desligar; freeze em fullscreen; 4K e apps pesados; H264/HEVC HW observados anteriormente no Acer, VP9/VP8/AV1 não; Metal e DRM em pesquisa. Relatos históricos, não estado atual verificado.
| Frente | Issues upstream (relatos) | Evidência VM | Validação futura |
|---|---|---|---|
| Boot/desligamento | #189 #282 #311 #281 #122 | staged pixels, stride, logs | foto do logo e modos/estado real |
| Cores/banding | #105 #128 #285 #74 #268 | RGB/P3, quantização | gradientes/painel e dithering |
| UI/watchdog | #230 #130 #280 #259 #126 | Canvas, compute, readback | frame pacing e logs de travamentos |
| HEIC/CoreImage | #234 | 1080p/4K roundtrip | Preview/Quick Look reais |
| Vídeo | #290 #75 #168 #262 #235 #314 | flags VT e sessões | playback claro, seek, fullscreen, codec e qualidade |
| HDMI áudio/vídeo | #124 #181 #283 #268 #297 | AppleGFXHDA e CoreAudio | sink físico, EDID, áudio e estabilidade |
| DRM | #48 | EME/AVFoundation | reprodução autorizada; sem inferência de HDCP |
| Energia/suspensão | #87 #269 #316 #299 #279 #292 | pmset, topologia AGPM | consumo real e ciclos sleep/wake |
| Metal/filas/memória | #47 #239 #293 #309 | MSL, staging, eventos | cargas limitadas, duração e estabilidade |
| WebGL | #276 | contexto perdido VM | Safari/Chrome reais |
Issues: https://github.com/b00t0x/WhateverXe/issues/ (acrescentar número). Busca temática, não revisão exaustiva. Não aplicar patches somente por coincidência de sintomas.
