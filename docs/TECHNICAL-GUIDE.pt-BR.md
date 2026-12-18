# WhateverXe-Enhanced — Guia técnico

[← Voltar à página inicial](../README.pt-BR.md)
[English](../README.md) · [日本語](TECHNICAL-GUIDE.ja.md)

## Som por HDMI e reprodução VP9 por hardware

**[Baixar 0.9.0 · Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1)** · [SimpleHDA 66](https://github.com/rodrigosalesf/SimpleHDA-Enhanced/releases/tag/v1.0.3-acer66.1) · [Código](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/v0.9.0-enhanced-acer.1)

O Acer Aspire 5 A515-57 reproduziu vídeo 4K60 no Safari e no Chrome. A TV recebeu áudio pelo HDMI. Os alto-falantes e o fone funcionam com a atualização separada do SimpleHDA no layout 66.

**Intel 8086:46A3 · 1025:1616 · macOS Tahoe 26.7.3 · Graphics 0.4.6**

Prévia experimental para esta configuração. O VP9 exige o complemento XeVP9 e assinatura local confiável. A kext sozinha não ativa o recurso. Sem novo suporte a AV1 ou VP8.

Guarde uma EFI de recuperação em USB e mantenha o AMFI ativo. Use OpenCore, Lilu 1.7.2+, Graphics 0.4.6 e seus componentes AMFIAnchor. Não carregue WhateverGreen junto com WhateverXe. Confira SHA256SUMS antes do teste.

Teste primeiro o HDMI. Ative o VP9 só depois de preparar o driver assinado. Mantenha o TGLDmic separado e use SimpleHDA sem AppleALC externa. Para reverter o VP9, restaure o bundle VA e os arquivos de configuração originais além da EFI.

| Componente | OpenCore · boot-args |
| --- | --- |
| HDMI · Intel 8086:281C | `-wex-hdmi-audio -wex-audio-wake -wex-audio-pinbuf` |
| VP9 · XeVP9 717b5d1 | `-wex-acer-vp9` |
| SimpleHDA · ALC256 | `shdaid=66` |

### VideoToolbox · hardware obrigatório

| Codec | Quadros verificados |
| --- | --- |
| VP9 P0 / P2 · 640×360 | 30/30 + 30/30 · MD5 |
| VP9 P0 · 3840×2160 60 fps | 60/60 · MD5 |
| H.264 / HEVC Main10 | 30/30 + 30/30 · decode |

Os clipes curtos não comprovam desempenho sustentado nem HDR.

```sh
git clone --branch v0.9.0-enhanced-acer.1 https://github.com/rodrigosalesf/WhateverXe-Enhanced.git
cd WhateverXe-Enhanced
python3 tools/build.py --release
python3 tools/test.py
ioreg -lw0 | grep -E 'WEXAcerVP9Advertised|IOGVAXDecode|SimpleHDAPlatformDelivered'
system_profiler SPAudioDataType
```

[b00t0x · WhateverXe](https://github.com/b00t0x/WhateverXe) · [Acidanthera · WhateverGreen, Lilu, AppleALC](https://github.com/acidanthera) · Kohaku & [jkbuha · HDMI](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) · [rodgod-rr · XeVP9](https://github.com/rodgod-rr/XeVP9/tree/717b5d1e182443258da5bebe6b57624fe834cb74) · [#295](https://github.com/b00t0x/WhateverXe/issues/295) · laobamac (SimpleHDA) · lgs3137 (ALC256) · TGLDmic & Enhanced contributors

<details>
<summary>Arquivo · CI739 e planos de desenvolvimento anteriores</summary>

**Confiabilidade gráfica, qualidade de imagem e desempenho Intel Xe-LP no macOS.**

Fork independente do [WhateverXe original](https://github.com/b00t0x/WhateverXe), derivado do WhateverGreen, baseado no Lilu e licenciado sob BSD-3-Clause. O objetivo é superar a referência original onde testes comparativos comprovarem melhorias, com implementações reais, código legível, comunicação correta com a GPU e resultados reproduzíveis.

**Última versão pública:** [CI739 Community Preview (0.8.7)](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/enhanced-ci739-preview). **Meta:** v1.0.0, primeira versão oficial estável do fork Enhanced, ainda em desenvolvimento e não qualificada.

## Release CI739 e validação reproduzível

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

Acervo: [ACC-01–32 e inventário de fontes](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/docs/intel-macos-driver-research/docs/research). Use a [branch de integração](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/next-release) para desenvolvimento e o [código-fonte fixado](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview) para reproduzir a preview. Registre SHA/UUID, OS, PCI ID, dependências, modo do painel, energia e workload. Separe testes host, replay donor e evidência física. Veja [contratos de teste](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md), [qualidade visual E6](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/E6-VISUAL-PERFORMANCE.md) e [frame pacing](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/docs/V1-FRAME-PACING.md). PVS-Studio e OpenSSF Scorecard não foram executados; não contabilizá-los como aprovados. Pesquisa não equivale a funcionalidade publicada.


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

Integrar seletivamente as correções aprovadas na base de desenvolvimento e preservar a compatibilidade, sem incorporar regressões. As gerações anteriores fundamentam um único pacote oficial final.

## Escopo de validação

A preview CI739 pública continua experimental. Metal 2, qualidade gráfica e mídia suportada são áreas de qualificação. Travamentos, alteração de cor no desligamento, áudio HDMI, repouso prolongado e fluidez continuam pendentes. CI e testes de CPU não substituem evidência física. Registros de investigação e resultados específicos de equipamentos não fazem parte das instruções públicas.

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
- GitHub: Actions DEBUG/RELEASE, CodeQL, Clang-Tidy, Cppcheck, PVS-Studio, Ruff, SwiftLint, sanitizadores, CodSpeed, Codecov, SonarQube Cloud, DeepSource, Qodana e CodeRabbit, conforme aplicabilidade.
- GitLab: validação independente, SAST, Secret Detection, Trivy, Gitleaks, OSV Scanner, GCC Analyzer, Valgrind, AFL++, LLVM LibFuzzer, GCovr e comparação de compiladores.
- Pesquisa técnica em Intel, Linux i915, Apple, upstream e comunidade, com ferramentas de pesquisa e revisão assistida por IA. Registrar ferramentas efetivamente executadas, falhas e limitações. Respeitar licenças e créditos.
- Testes físicos em configurações de referência e, quando necessário, Linux para estudo de hardware. Linux e CI não substituem validação macOS. Usar identidade exata do binário, OS e configuração, ocultar identificadores privados da EFI e manter recuperação por mídia inicializável.

## Critérios para publicação

Nenhum congelamento, panic gráfico ou defeito crítico reproduzível conhecido sem resolução na matriz de qualificação; maçã vermelha ausente nos ciclos de teste; HDMI Audio comprovado; repouso curto e prolongado com retorno funcional; ausência de novos artefatos; qualidade E6 preservada; fluidez avaliada por tempos de apresentação e frames perdidos em A/B; Metal 2 e mídia suportada preservados; gates obrigatórios aprovados; proveniência, hashes e rollback verificados. Não há garantia absoluta de ausência de falhas futuras. Testes rápidos de desenvolvimento não substituem uso real e testes prolongados de repouso e estabilidade.

## Pacote final planejado

Tag v1.0.0 do fork Enhanced, com uma WhateverXe.kext de produção, instruções de instalação, compatibilidade, changelog, problemas conhecidos, relatório de validação, manifesto, SHA-256, SBOM e licença. Dependências externas compatíveis serão fixadas e documentadas. O lançamento depende da aceitação; não está disponível atualmente.

[Releases](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases) · [CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions) · [Licença e créditos](TECHNICAL-GUIDE.md#license-and-credits)

Use somente as instruções da versão instalada e mantenha uma EFI de recuperação. A cobertura de hardware do upstream não comprova compatibilidade do Enhanced. Não instale candidatos de desenvolvimento como se fossem uma versão estável.

## Instalação e configuração da versão pública

Referências da tag CI739 (em inglês): [instalação](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#installation), [configuração](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#configuration), [compatibilidade](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#compatibility), [recursos e limitações](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#tested-features-and-known-issues), [testes](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md). Não equivalem à qualificação da próxima versão.

## Compilação e testes (avançado)

Para desenvolvedores: use a [tag de código CI739](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/enhanced-ci739-preview), não a branch da página inicial. Requisitos: macOS, ferramentas de linha de comando do Xcode, Python 3.13+ para testes host no macOS (`tools/test.py`), MacKernelSDK e cabeçalhos/biblioteca de desenvolvimento do Lilu 1.7.2.

```sh
python3 tools/build.py --release
python3 tools/test.py
```

[Instruções completas](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/README.md#build-and-test) · [Contratos de teste](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/enhanced-ci739-preview/tests/README.md)

</details>
