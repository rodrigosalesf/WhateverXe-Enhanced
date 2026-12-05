# WhateverXe-Enhanced

> **Integração E6 (4 de dezembro de 2026):** a CI #591 passou na qualificação física inicial no Acer Aspire A515-57 de referência com ST1; a usabilidade foi relatada como normal. A estabilidade prolongada segue em observação. A E5 continua sendo o download público experimental; esta não é uma versão estável. [Qualificação e limitações atuais](docs/E6-CI591-QUALIFICATION.md).

[English](README.md) · [日本語](README_ja.md)

**Uma experiência gráfica mais agradável, fluida e confiável para o seu Hackintosh Intel Xe-LP.**

Uma evolução independente e de código aberto do [WhateverXe original](https://github.com/b00t0x/WhateverXe), pensada para quem quer aproveitar o macOS no dia a dia com gráficos Intel compatíveis.

[![Baixar E5 experimental](https://img.shields.io/badge/Baixar-E5%20experimental-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) [![Versão estável em desenvolvimento](https://img.shields.io/badge/v1.0.0-Em%20desenvolvimento-orange?style=for-the-badge)](docs/TECHNICAL-GUIDE.pt-BR.md#roadmap-v100)

[Download e instalação](#download-e-instalação) · [Compatibilidade](#compatibilidade) · [Detalhes técnicos para entusiastas](docs/TECHNICAL-GUIDE.pt-BR.md)

## O que torna a Enhanced diferente?

| | O que buscamos entregar |
| --- | --- |
| **Imagem mais bonita** | O desenvolvimento busca gradientes mais suaves e menos faixas de cor visíveis. |
| **Interface mais fluida** | Estamos trabalhando para reduzir engasgos ao arrastar janelas, alternar aplicativos e usar animações do macOS. |
| **Gráficos mais confiáveis** | Melhorias defensivas no driver e testes reais de renderização ajudam a construir uma base mais estável. |
| **Aceleração gráfica** | Foco em aceleração Metal 2 e imagem HDMI nas configurações compatíveis. |
| **Mais cuidado com cada versão** | Revisões de código, segurança, testes físicos e recuperação verificada antes de promover uma versão estável. |

O trabalho de qualidade visual da E6 não está todo incluído no download público E5. Os resultados dependem do hardware e da configuração.

## O que está disponível hoje?

- **E5 (0.8.6):** versão experimental disponível, com melhorias de confiabilidade e diagnóstico gráfico.
- **v1.0.0:** primeira versão oficial estável do Enhanced, em desenvolvimento. Reunirá os estudos da E1 até a E6 em um único pacote.
- **Em aperfeiçoamento:** travamentos, maçã vermelha no desligamento, áudio HDMI, retorno do repouso, artefatos e fluidez da interface.

A versão 1.0 só será anunciada como estável após cumprir os critérios de aceitação. Não prometemos compatibilidade universal nem ausência absoluta de falhas.

## Compatibilidade

A Enhanced destina-se a GPUs integradas Intel Xe-LP selecionadas. A tabela resume a **cobertura do projeto original na referência E5**, não uma certificação independente da Enhanced v1.0.0.

| Famílias de GPU | Situação no original |
| --- | --- |
| Tiger Lake-U (48/80 EU), Alder Lake-N (16/24 EU), Twin Lake (32 EU), Alder Lake-H (96 EU), Alder Lake-S (UHD 770), Raptor Lake-U (48 EU) | Configurações testadas em hardware |
| Outras configurações com IDs suportados: Tiger Lake-U/H35/H45, Alder Lake-N/Twin Lake, Alder Lake-H/P/U/S/HX e Raptor Lake-H/P/U/S/HX | Compatibilidade esperada, ainda sem teste físico |
| Rocket Lake-S | Requer implementação adicional de display |
| Xe-LPG (incluindo Meteor Lake), Xe2 e posteriores | Sem suporte planejado |

[Versões do macOS e GPUs](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#compatibility) · [Recursos testados e limitações](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#tested-features-and-known-issues) · [Seleção de dispositivos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/docs/device-selection.md)

**MIPI DSI (experimental):** o suporte do projeto original limita-se aos painéis internos testados do GPD MicroPC 2 e CHUWI MiniBook X N100/U300. Não espere funcionamento em outros dispositivos. Consulte a [referência de compatibilidade E5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#tested-features-and-known-issues).

Áudio HDMI, repouso prolongado e estabilidade da interface continuam em qualificação. Confira sua GPU e seu macOS antes de instalar.

## Download e instalação

**[Baixar E5 — versão experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)** · [Todas as versões](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

Requisitos: OpenCore, Lilu 1.7.2 ou posterior, WhateverXe Graphics compatível, AMFIAnchor e seu injector. Consulte o [guia de instalação da E5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#installation) e o [guia de configuração](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#configuration) (em inglês). Mantenha AMFI ativo. Mantenha uma EFI de recuperação inicializável e não use WhateverGreen e WhateverXe ao mesmo tempo. A branch main não é um binário estável.

## Para entusiastas e desenvolvedores

Quer conhecer a engenharia, acompanhar o progresso ou contribuir com o projeto?

**[Acessar detalhes técnicos →](docs/TECHNICAL-GUIDE.pt-BR.md)**

O guia reúne o histórico E1–E6, roadmap completo da versão 1.0, critérios de validação, organização em blocos, segurança, GitHub/GitLab e critérios de publicação.

<details>
<summary>Compilação e testes (avançado)</summary>

Para desenvolvedores: use a [tag de código E5](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.8.6-enhanced-e5), não a branch da página inicial. Requisitos: macOS, ferramentas de linha de comando do Xcode, Python 3.9+, MacKernelSDK e cabeçalhos/biblioteca de desenvolvimento do Lilu 1.7.2.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Instruções completas](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/README.md#build-and-test) · [Contratos de teste](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.8.6-enhanced-e5/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

## Código aberto e créditos

O Enhanced é construído sobre o trabalho das comunidades WhateverXe, WhateverGreen e Lilu. Contribuições e relatos reproduzíveis são bem-vindos.

[Projeto original](https://github.com/b00t0x/WhateverXe) · [Licença BSD-3-Clause](LICENSE.txt) · [Créditos completos](docs/TECHNICAL-GUIDE.md#license-and-credits)
