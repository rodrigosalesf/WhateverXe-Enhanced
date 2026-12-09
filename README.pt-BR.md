# WhateverXe-Enhanced

[English](README.md) · [日本語](README_ja.md)

**Uma experiência gráfica mais agradável, fluida e confiável para o seu Hackintosh Intel Xe-LP.**

Uma evolução independente e de código aberto do [WhateverXe original](https://github.com/b00t0x/WhateverXe), pensada para quem quer aproveitar o macOS no dia a dia com gráficos Intel compatíveis.

[![Baixar CI739 Community Preview](https://img.shields.io/badge/Baixar-CI739%20Preview-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview) [![Versão estável em desenvolvimento](https://img.shields.io/badge/v1.0.0-Em%20desenvolvimento-orange?style=for-the-badge)](docs/TECHNICAL-GUIDE.pt-BR.md#roadmap-v100)

[Download e instalação](#download-e-instalação) · [Compatibilidade](#compatibilidade) · [Guia para programadores](docs/TECHNICAL-GUIDE.pt-BR.md)

![WhateverXe-Enhanced — project concept](docs/images/WhateverXe-pagina-inicial.png)

*Visão do projeto — arte conceitual, não captura da página real. A CI739 é a versão pública; a CI741 permanece um candidato de desenvolvimento separado.*

## Novidades — CI739 Community Preview

**WhateverXe-Enhanced 0.8.7 · Versão pública experimental.** Consolida correções selecionadas do original 0.8.7 e melhorias Enhanced posteriores à CI486.

| Área | O que esta versão inclui |
| --- | --- |
| Degradês e cores | Dithering e proteções de display conscientes do painel; testes curtos anteriores relataram melhora visual subjetiva. |
| Interface e HiDPI | Correções Display13 de scaling, MBUS, CDCLK e temporização física dos watermarks. |
| Estabilidade gráfica | Histórico CSB/submissões limitado, proteções GGTT e qualificação RPS e scanout. |
| Safari e WebGL | Admissão restrita da dependência CS do Graphics 0.4.6; WebGL 2 ainda requer validação física. |
| Multimídia | Candidato opt-in SurfacePitch do encoder H.264, para configurações Tahoe elegíveis. |
| Diagnósticos | Coleta de memória limitada e medições de latência de callback mais precisas (não comprovam ganho de FPS). |

**[Baixar CI739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)** · [CI739 aprovada](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48184776050) · [Engineering Quality #668](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48184780733) · [Referência de recuperação CI486](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-ci486)

A CI741 ForceWake CCS0 **não está incluída**; o [PR #75](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/75) continua em revisão. Metal avançado permanece suspenso. Estabilidade prolongada, repouso, áudio HDMI e desempenho ainda exigem qualificação. Não há comparação óptica calibrada nem ganho de FPS ou bateria comprovado nesta build exata.

## Qualidade visual: degradês, cores e transparências

![Illustrative comparison of gradients, colors and transparency](docs/images/WhateverXe-degrades-cores.png)

*Ilustração gerada das melhorias visuais investigadas, não capturas reais comparativas nem medições de desempenho. Os resultados variam conforme o hardware e a configuração.*

## Compatibilidade

A Enhanced destina-se a GPUs integradas Intel Xe-LP selecionadas. A tabela resume a **cobertura do projeto original na referência E5**, não uma certificação independente da Enhanced v1.0.0.

| Famílias de GPU | Situação no original |
| --- | --- |
| Tiger Lake-U (48/80 EU), Alder Lake-N (16/24 EU), Twin Lake (32 EU), Alder Lake-H (96 EU), Alder Lake-S (UHD 770), Raptor Lake-U (48 EU) | Configurações testadas em hardware |
| Outras configurações com IDs suportados: Tiger Lake-U/H35/H45, Alder Lake-N/Twin Lake, Alder Lake-H/P/U/S/HX e Raptor Lake-H/P/U/S/HX | Compatibilidade esperada, ainda sem teste físico |
| Rocket Lake-S | Requer implementação adicional de display |
| Xe-LPG (incluindo Meteor Lake), Xe2 e posteriores | Sem suporte planejado |

[Versões do macOS e GPUs](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#compatibility) · [Recursos testados e limitações](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#tested-features-and-known-issues) · [Seleção de dispositivos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/device-selection.md)

**MIPI DSI (experimental):** o suporte do projeto original limita-se aos painéis internos testados do GPD MicroPC 2 e CHUWI MiniBook X N100/U300. Não espere funcionamento em outros dispositivos. Consulte a [referência de compatibilidade da preview](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#tested-features-and-known-issues).

Áudio HDMI, repouso prolongado e estabilidade da interface continuam em qualificação. Confira sua GPU e seu macOS antes de instalar.

## Download e instalação

**[Baixar CI739 — versão experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview)** · [Todas as versões](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

Requisitos: OpenCore, Lilu 1.7.2 ou posterior, [WhateverXe Graphics 0.4.6](https://github.com/b00t0x/WhateverXe-Graphics/releases/tag/v0.4.6), AMFIAnchor e seu injector. Consulte o [guia de instalação da CI739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#installation) e o [guia de configuração](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#configuration) (em inglês). Mantenha AMFI ativo. Mantenha uma EFI de recuperação inicializável e não use WhateverGreen e WhateverXe ao mesmo tempo. A branch main não é um binário estável.

## Para entusiastas

- Confira o PCI ID e o macOS na [lista de dispositivos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/device-selection.md).
- Use RELEASE para testes normais e DEBUG para investigação; verifique SHA256SUMS. Utilize EFI de teste separada e preserve a EFI funcional.
- Observe gradientes, animações, Safari e vídeo em condições iguais. Interrompa e reverta se houver artefatos ou travamentos.
- Envie relatos reproduzíveis em [Issues](https://github.com/rodrigosalesf/WhateverXe-Enhanced/issues), com build, hardware, OS, dependências, passos e logs redigidos, sem identificadores privados.

<details>
<summary>Arte de desenvolvimento — CI741</summary>

![CI741 development candidate artwork](docs/images/WhateverXe-banner-release.png)

*Esta arte representa o candidato experimental CI741, não a release CI739 disponível para download. ForceWake CCS0 e sua validação física continuam em revisão.*

</details>

## Para programadores

Quer conhecer a engenharia, acompanhar o progresso ou contribuir com o projeto?

**[Acessar detalhes técnicos →](docs/TECHNICAL-GUIDE.pt-BR.md)**

O guia reúne o histórico E1–E6, roadmap completo da versão 1.0, critérios de validação, organização em blocos, segurança, GitHub/GitLab e critérios de publicação.

<details>
<summary>Compilação e testes (avançado)</summary>

Para desenvolvedores: use a [tag de código CI739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview), não a branch da página inicial. Requisitos: macOS, ferramentas de linha de comando do Xcode, Python 3.9+, MacKernelSDK e cabeçalhos/biblioteca de desenvolvimento do Lilu 1.7.2.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Instruções completas](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#build-and-test) · [Contratos de teste](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

## Código aberto e créditos

O Enhanced é construído sobre o trabalho das comunidades WhateverXe, WhateverGreen e Lilu. Contribuições e relatos reproduzíveis são bem-vindos.

[Projeto original](https://github.com/b00t0x/WhateverXe) · [Licença BSD-3-Clause](LICENSE.txt) · [Créditos completos](docs/TECHNICAL-GUIDE.md#license-and-credits)
