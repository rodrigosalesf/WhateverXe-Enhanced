# WhateverXe-Enhanced

[English](README.md) · [日本語](README_ja.md)

## Som por HDMI e reprodução VP9 por hardware

**[Baixar 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [Código](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

O Acer Aspire 5 A515-57 reproduziu vídeo 4K60 no Safari e no Chrome. A TV recebeu áudio pelo HDMI. Os alto-falantes e o fone funcionam com a atualização separada do SimpleHDA no layout 66.

**Intel 8086:46A3 · 1025:1616 · macOS Tahoe 26.7.3 · Graphics 0.4.6**

Prévia experimental para esta configuração. O VP9 exige o complemento XeVP9 e assinatura local confiável. A kext sozinha não ativa o recurso. Sem novo suporte a AV1 ou VP8.

**[Guia para desenvolvedores e entusiastas](docs/TECHNICAL-GUIDE.pt-BR.md)**

![WhateverXe-Enhanced](docs/images/WhateverXe-pagina-inicial.png)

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

[Compatibility / MIPI DSI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/README.md#compatibility)

## Download e instalação

**[Baixar 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [Código](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

Guarde uma EFI de recuperação em USB e mantenha o AMFI ativo. Use OpenCore, Lilu 1.7.2+, Graphics 0.4.6 e seus componentes AMFIAnchor. Não carregue WhateverGreen junto com WhateverXe. Confira SHA256SUMS antes do teste.

## Para entusiastas

Teste primeiro o HDMI. Ative o VP9 só depois de preparar o driver assinado. Mantenha o TGLDmic separado e use SimpleHDA sem AppleALC externa. Para reverter o VP9, restaure o bundle VA e os arquivos de configuração originais além da EFI.

[Guia para desenvolvedores e entusiastas](docs/TECHNICAL-GUIDE.pt-BR.md)

## Para programadores

Quer conhecer a engenharia, acompanhar o progresso ou contribuir com o projeto?

**[Acessar detalhes técnicos →](docs/TECHNICAL-GUIDE.pt-BR.md)**

O guia reúne o histórico E1–E6, roadmap completo da versão 1.0, critérios de validação, organização em blocos, segurança, GitHub/GitLab e critérios de publicação.

<details>
<summary>Compilação e testes (avançado)</summary>

Para desenvolvedores: use a [tag de código Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1), não a branch da página inicial. Requisitos: macOS, ferramentas de linha de comando do Xcode, Python 3.13+ para testes host no macOS (`tools/test.py`), MacKernelSDK e cabeçalhos/biblioteca de desenvolvimento do Lilu 1.7.2.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Instruções completas](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/README.md#build-and-test) · [Contratos de teste](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/tests/README.md)

</details>

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static code analyzer for Enterprise (C, C++, C#, Go, and Java) and Web (JS and TS) development.

## Código aberto e créditos

O Enhanced é construído sobre o trabalho das comunidades WhateverXe, WhateverGreen e Lilu. Contribuições e relatos reproduzíveis são bem-vindos.

[Projeto original](https://github.com/b00t0x/WhateverXe) · [Licença BSD-3-Clause](LICENSE.txt) · [Créditos completos](docs/TECHNICAL-GUIDE.md#license-and-credits)

[b00t0x · WhateverXe](https://github.com/b00t0x/WhateverXe) · [Acidanthera · WhateverGreen, Lilu, AppleALC](https://github.com/acidanthera) · Kohaku & [jkbuha · HDMI](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) · [rodgod-rr · XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) · [#295](https://github.com/b00t0x/WhateverXe/issues/295) · laobamac (SimpleHDA) · lgs3137 (ALC256) · TGLDmic & Enhanced contributors
