# WhateverXe-Enhanced

[English](README.md) · [日本語](README_ja.md)

**Uma experiência gráfica mais agradável, fluida e confiável para o seu Hackintosh Intel Xe-LP.**

Uma evolução independente e de código aberto do [WhateverXe original](https://github.com/b00t0x/WhateverXe), pensada para quem quer aproveitar o macOS no dia a dia com gráficos Intel compatíveis.

[![Baixar E5 experimental](https://img.shields.io/badge/Baixar-E5%20experimental-blue?style=for-the-badge)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5) [![Versão estável em desenvolvimento](https://img.shields.io/badge/v1.0.0-Em%20desenvolvimento-orange?style=for-the-badge)](docs/TECHNICAL-GUIDE.pt-BR.md#roadmap-v100)

[Download e instalação](#download-e-instalação) · [Compatibilidade](#compatibilidade) · [Detalhes técnicos para entusiastas](docs/TECHNICAL-GUIDE.pt-BR.md)

## O que torna a Enhanced diferente?

| | O que buscamos entregar |
| --- | --- |
| **Imagem mais bonita** | Em versões de desenvolvimento selecionadas, observamos gradientes mais suaves e menos faixas de cor no notebook de referência. |
| **Interface mais fluida** | Estamos trabalhando para reduzir engasgos ao arrastar janelas, alternar aplicativos e usar animações do macOS. |
| **Gráficos mais confiáveis** | Melhorias defensivas no driver e testes reais de renderização ajudam a construir uma base mais estável. |
| **Aceleração gráfica** | Metal 2 funcional e imagem por HDMI foram observados no equipamento de teste. |
| **Mais cuidado com cada versão** | Revisões de código, segurança, testes físicos e recuperação verificada antes de promover uma versão estável. |

As melhorias visuais observadas nas versões de desenvolvimento da E6 não estão todas incluídas no download público E5. Os resultados dependem do hardware e da configuração.

## O que está disponível hoje?

- **E5 (0.8.6):** versão experimental disponível, com melhorias de confiabilidade e diagnóstico gráfico.
- **v1.0.0:** primeira versão oficial estável do Enhanced, em desenvolvimento. Reunirá os estudos da E1 até a E6 em um único pacote.
- **Em aperfeiçoamento:** travamentos, maçã vermelha no desligamento, áudio HDMI, retorno do repouso, artefatos e fluidez da interface.

A versão 1.0 só será anunciada como estável após cumprir os critérios de aceitação. Não prometemos compatibilidade universal nem ausência absoluta de falhas.

## Compatibilidade

Nosso principal equipamento de testes é o **Acer Aspire 5 A515-57**, com Intel Core i5-12450H e gráficos Intel Xe-LP UHD. Já realizamos testes gráficos no macOS Sequoia e Tahoe, separadamente.

Outros computadores podem funcionar dependendo da GPU, do macOS e da configuração. A compatibilidade do projeto original não equivale a uma validação independente do Enhanced. Consulte o [guia técnico](docs/TECHNICAL-GUIDE.pt-BR.md#evidência-física) antes de instalar.

## Download e instalação

**[Baixar E5 — versão experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5)** · [Todas as versões](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases)

Siga as instruções da versão escolhida, com Lilu e WhateverXe Graphics compatíveis. Mantenha uma EFI de recuperação inicializável e não use WhateverGreen e WhateverXe ao mesmo tempo. A branch main não é um binário estável.

## Para entusiastas e desenvolvedores

Quer conhecer a engenharia, acompanhar o progresso ou contribuir com o projeto?

**[Acessar detalhes técnicos →](docs/TECHNICAL-GUIDE.pt-BR.md)**

O guia reúne o histórico E1–E6, roadmap completo da versão 1.0, testes físicos, organização em blocos, segurança, GitHub/GitLab e critérios de publicação.

## Código aberto e créditos

O Enhanced é construído sobre o trabalho das comunidades WhateverXe, WhateverGreen e Lilu. Contribuições e relatos reproduzíveis são bem-vindos.

[Projeto original](https://github.com/b00t0x/WhateverXe) · [Licença BSD-3-Clause](LICENSE.txt) · [Créditos completos](docs/TECHNICAL-GUIDE.md#license-and-credits)
