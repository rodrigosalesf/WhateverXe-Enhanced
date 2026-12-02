# WhateverXe-Enhanced — Guia técnico

[← Voltar à página inicial](../README.pt-BR.md)
[English](../README.md) · [日本語](TECHNICAL-GUIDE.ja.md)

**Confiabilidade gráfica, qualidade de imagem e desempenho Intel Xe-LP no macOS.**

Fork independente do [WhateverXe original](https://github.com/b00t0x/WhateverXe), derivado do WhateverGreen, baseado no Lilu e licenciado sob BSD-3-Clause. O objetivo é superar a referência original onde testes comparativos comprovarem melhorias, com implementações reais, código legível, comunicação correta com a GPU e resultados reproduzíveis.

**Última versão pública:** [E5 0.8.6 experimental](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.8.6-enhanced-e5). **Meta:** v1.0.0, primeira versão oficial estável do fork Enhanced, ainda em desenvolvimento e não qualificada.

## Consolidação E1–E6

| Etapa | Fundação |
| --- | --- |
| E1 | Estabilidade básica, temporização e proteção do painel. |
| E2 | Identidade física, limites MMIO, memória e topologia. |
| E3 | Framebuffer, DVMT, DDI, AUX, brilho e diagnóstico. |
| E4 | Estabilidade gráfica, GGTT e validação Compute/Render. |
| E5 | Telemetria, frequência, energia, frame pacing, memória e instalação. |
| E5.1 | Scheduler, CSB, sincronização, diagnóstico e regressões. |
| E6 | Profundidade de cor adaptativa, dithering espacial, gradientes e responsividade. |

A base documentada é a [CI #322](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/e6/ci322-baseline), commit 7eb568c767879434701fc30b54d967adec1b8cd1. A CI #328 foi rejeitada por degradação visual; não incorporar suas mudanças indiscriminadamente. As gerações anteriores são estudos para um único pacote oficial final, não seis produtos separados.

## Evidência física

Acer Aspire A515-57, i5-12450H, Xe-LP 8086:46A3, painel interno 1920×1080 com 6 bpc reportados, HDMI 1080p e 20 GB de RAM. Testes em Sequoia 15.8.3 e Tahoe 26.7.3 (25G342) são evidências separadas.

No Sequoia, 20.000 operações Compute e 20.000 Render tiveram saída verificada e zero falhas observadas. São workloads pequenos de correção, não medições de FPS; o UUID exato da versão E4 não foi confirmado nesse relatório. No Tahoe, configurações selecionadas da E6 apresentaram melhora percebida em gradientes, banding e interface. Um teste sustentado reproduziu rejeição CSB12 e congelamento; corrigir uma condição de corrida distinta não resolve automaticamente esse incidente. HDMI com imagem foi observado; áudio HDMI e repouso prolongado seguem sem qualificação completa.

## Roadmap v1.0.0

Todos os módulos abaixo são planejamento, não alegações de conclusão.

| Módulo | Escopo |
| --- | --- |
| 1.0.01 — Consolidação | Inventariar E1–E6, unificar correções comprovadas, reconciliar commits, dependências e boot-args, preservar referência e rollback. |
| 1.0.02 — Estabilidade | Investigar congelamentos, WindowServer, CSB12, HWSP/MMIO, contextos, filas, interrupções, memória e recuperação; testes de regressão dos incidentes reais. |
| 1.0.03 — Maçã vermelha | Reproduzir desligamento, reinicialização e boot frio; investigar restauração de gamma/LUT/dithering/framebuffer e corrigir causa comprovada. |
| 1.0.04 — Integridade do display | Prevenir artefatos, cintilação e corrupção; preservar gradientes, cores, ICC, brilho, transparência e fallback seguro; testar telas interna e externa. |
| 1.0.05 — Fluidez e FPS | Medir frame times e frames atrasados ao arrastar/redimensionar janelas, usar Dock, Mission Control, Safari e Liquid Glass; investigar VBlank, RPS, filas e pressão de memória. |
| 1.0.06 — HDMI Audio | EDID, ELD, framebuffer, HDA, codec e integração de áudio; validar som real, reconexão e retorno sem prejudicar áudio interno. |
| 1.0.07 — Repouso | Investigar falha após repouso prolongado e HibernationFixup; comparar logs e configurações, recuperação de imagem/brilho/HDMI e separar ACPI de GPU. |
| 1.0.08 — Energia | Validar telemetria, RPS, RC6, DC5/DC6 e ForceWake; medir temperatura e consumo em cargas equivalentes. |
| 1.0.09 — Metal 2 e mídia | Verificar Compute/Render, texturas, heaps, memória, H.264/HEVC, codificação suportada, vídeo 1080p/4K, OpenGL/OpenCL quando disponíveis. |
| 1.0.10 — Segurança | Revisar sintaxe, tipagem, limites, concorrência, memória, erros e avisos; analisar dependências, workflows, sanitizadores, fuzzing e análise estática. |
| 1.0.11 — Integridade da versão | Fixar commit, toolchain, dependências e ABI; conferir UUID, Info.plist, SHA-256, SBOM, proveniência e rollback; distribuir exatamente o binário testado. |
| 1.0.12 — Qualificação final | Testes automatizados e físicos, correção de bloqueios, documentação, compatibilidade e publicação de uma única versão estável. |

## Execução por blocos

A — fundação (01); B — correção de falhas (02–04, 06–07); C — otimização (05, 08–09); D — auditoria e integridade (10–11); E — qualificação final (12). Segurança e testes de regressão são contínuos em todos os blocos. Cada bloco terá critérios de aceitação, evidência, implementação, revisão, testes e decisão registrada.

## Política de engenharia

- Comunicação com a GPU fundamentada em documentação, ABI exata, propriedade de recursos e estados observados. Código tipado, claro, com limites, tratamento de erros e fallback nativo; sem alterações especulativas nem capacidades artificiais.
- GitHub: Actions DEBUG/RELEASE, CodeQL, Clang-Tidy, Cppcheck, PVS-Studio, Ruff, SwiftLint, sanitizadores, CodSpeed, Codecov, Codacy e CodeRabbit, conforme aplicabilidade.
- GitLab: validação independente, SAST, Secret Detection, Trivy, Gitleaks, OSV Scanner, GCC Analyzer, Valgrind, AFL++, LLVM LibFuzzer, GCovr e comparação de compiladores.
- Pesquisa técnica em Intel, Linux i915, Apple, upstream e comunidade, com ferramentas de pesquisa e revisão assistida por IA. Registrar ferramentas efetivamente executadas, falhas e limitações. Respeitar licenças e créditos.
- Testes físicos no Acer e, quando necessário, Linux para estudo de hardware. Linux e CI não substituem validação macOS. Usar identidade exata do binário, OS e configuração, ocultar identificadores privados da EFI e manter recuperação por mídia inicializável.

## Critérios para publicação

Nenhum congelamento, panic gráfico ou defeito crítico reproduzível conhecido sem resolução na matriz de qualificação; maçã vermelha ausente nos ciclos de teste; HDMI Audio comprovado; repouso curto e prolongado com retorno funcional; ausência de novos artefatos; qualidade E6 preservada; fluidez avaliada por tempos de apresentação e frames perdidos em A/B; Metal 2 e mídia suportada preservados; gates obrigatórios aprovados; proveniência, hashes e rollback verificados. Não há garantia absoluta de ausência de falhas futuras. Testes rápidos de desenvolvimento não substituem uso real e testes prolongados de repouso e estabilidade.

## Pacote final planejado

Tag v1.0.0 do fork Enhanced, com uma WhateverXe.kext de produção, instruções de instalação, compatibilidade, changelog, problemas conhecidos, relatório de validação, manifesto, SHA-256, SBOM e licença. Dependências externas compatíveis serão fixadas e documentadas. O lançamento depende da aceitação; não está disponível atualmente.

[Releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases) · [CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions) · [Evidências E6](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/e6/advanced-display-quality/docs/E6-DEVELOPMENT.md) · [Licença e créditos](TECHNICAL-GUIDE.md#license-and-credits)

Use somente as instruções da versão instalada e mantenha uma EFI de recuperação. A cobertura de hardware do upstream não comprova compatibilidade do Enhanced. Não instale candidatos de desenvolvimento como se fossem uma versão estável.
