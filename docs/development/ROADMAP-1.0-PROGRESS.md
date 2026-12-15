# Roadmap original 1.0.0 — primeiro ciclo de desenvolvimento

## Base e limites

A [CI858](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49556338165) identifica a fonte `aaaade6aa72c97315c111a542c728b38b8bbea28` do [PR 99](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/99). O GitHub associa oito artefatos a esse run. O [arquivo externo](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49556338165/artifacts/16891895472) tem digest SHA-256 informado pela API `582b713f3cd4aaf7ea5b3b6f159c29626e33a9857c42bf4b2414de45b9ae6045`. O PR registra RELEASE D2642285-F841-3345-A5AE-299355DB5348, 319/386 modos, 321 execuções aprovadas, 80 obrigatórios, 13 replays de display, um de mídia e dez diagnósticos Clang. Valores históricos, sem recertificação local dos ZIPs. A [CI854](../integration-0.9.0/FINAL-REPORT.md) precede a correção de prioridade. CI813 e CI829 estão reconciliadas no [inventário](../integration-0.9.0/BASELINE-CI829.md). CI739 continua experimental.

A branch segue a base solicitada, sem importar codex/next-release. Referências do [guia original](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/368c48ce57de5d48044b8df126e6aa3ee379603e/docs/TECHNICAL-GUIDE.md#roadmap-to-v100) e PR 97. O histórico contém docs/research nos objetos ed7d32a (visual) e e0139d8 (mídia). A busca por caminhos em todas as refs recuperadas não localizou ACER-XELP-RESEARCH-2026-12-09.md, WhateverXe-upstream-contributions.md, o TXT dos lotes 01–13 ou o adendo de 08/12. O acervo privado Tahoe de 09/12 e o plano integral E5.1–E7 não foram autenticados. Consultar também [E5.1](../E5.1-SCHEDULER-BATCH1.md), [E6](../integration-0.9.0/E6-REVIEW.md), [E7](../E7-ROADMAP.md), [HDMI](../V1-HDMI-ROUTE-EVIDENCE.md) e [SurfacePitch](../H264-SURFACE-PITCH.md).

## Inventário e escolha dos lotes

Nos diretórios WhateverXe e AppleIntelTGLCompat há 8 unidades C++, 148 headers, 12 inclusões .inc e um plist. kern_start, kern_donor, kern_dvmt e kern_firmware cobrem entrada e preparação. kern_host e kern_xe coordenam hooks, interrupções, sincronização, CSB e contexto TGL. kern_xe_data_access e data_policy separam acesso e política. Display13 separa framebuffer, IRQ, handoff e power bridge. E6 mantém cor e RPS. O caminho de mídia inclui H.264 SurfacePitch e IRQ de vídeo. Compat fornece símbolos e contratos ao cliente Graphics 0.4.6. Permanecem Lilu e4748cc081bf060302c7d3c44a643ce1d11b7e1d e MacKernelSDK 05094e5e88cec7caedbfb35e8449ed0db94bf95b. Nenhuma mudança de ABI ou dependência de runtime.

| Ordem | Oportunidade observada | Impacto | Risco da alteração |
|---|---|---|---|
| 1 | 256, 64 e 320 repetidos em tglSubmitHistoryPublish | Médio, divergência futura no formato | Baixo, layout fixado em compilação |
| 2 | Prefixo parcial no comparador pré-STOP | Alto para confiabilidade do registro | Baixo, somente cópia de diagnóstico |
| 3 | Última chave JSON vence mesmo com contadores contraditórios | Médio para energia e ownership | Baixo, entrada ambígua rejeitada |
| 4 | Épocas ELD conflitantes aceitas após resume | Médio para associação HDMI | Baixo, replay offline |
| 5 | Nova branch fora dos filtros de Tahoe e manifests | Alto para reprodução e entrega | Médio, validação no Actions necessária |

## Checkpoints

Os códigos da coluna Commit remetem aos SHAs integrais abaixo. Para **cada linha**, validação física pendente, CI da revisão a verificar nos [runs desta branch](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions?query=branch%3Adevelopment%2Fv1.0-roadmap-original). Implementado refere-se ao incremento delimitado. Nos testes sem mudança de driver, o SHA identifica o gate ou a ferramenta.

| Módulo | Prioridade | Problema e evidência | Implementação e arquivos | Commit | Testes locais | Status | Próximo passo |
|---|---|---|---|---|---|---|---|
| 1.0.01 Core Consolidation | P0 | Limites repetidos na publicação | kern_tgl_submit_history.hpp e kern_xe.cpp derivam ordem e tamanho do proprietário | A | tgl_submit_history, wrap, busy e limites | Implementado | Comparar wire schema 1 no build |
| 1.0.02 GPU Scheduler & Stability | P0 | Dois prefixos inválidos podiam divergir. #319 já tratado | kern_tgl_capture_scalar.hpp compartilhado por hang_prestop e submit_history | B, J | tgl_hang_prestop falhou antes e passou em 20 prefixos, duas passagens | Implementado | Correlacionar CSB e Display Off se houver recorrência |
| 1.0.03 Shutdown & Red Apple | P1 | #189, #131 e #282 sugerem investigar tiling | Exigir display13_shutdown em ci.yml | G | shutdown e boot_handoff host aprovados | Em investigação | Filmar shutdown, reboot e boot frio, confrontar stride, tiling e LUT |
| 1.0.04 Display Integrity | P1 | E6 aceitava 257 códigos em 8 bits | e6_qualification.py limita cada canal vermelho a 256, 1024 ou 4096 amostras distintas conforme formato | D, I | 17 testes, incluindo ambos os braços | Implementado | Comparar rampas e fotos de exposição fixa. #321 usa 46AA |
| 1.0.05 Smooth Graphics & FPS | P1 | A fração de intervalos longos confundia rajadas e eventos isolados | frame_pacing_probe.py mede max_consecutive_long_gaps | F | 11 testes e 25 de e6_ui_probe | Implementado | Medir p95, p99 e rajadas em Mission Control com vídeo |
| 1.0.06 HDMI Audio & External Display | P1 | Replay aceitava ELD de época ambígua | hdmi_hotplug_replay.py recusa colisões | E | 8 replays unitários e 33 testes de probe | Implementado | Validar EDID, ELD, codec, áudio audível e reconexão |
| 1.0.07 Sleep, Wake & Hibernation | P0 | 69 timeouts anteriores e melhora após boot frio sem causalidade | ci.yml exige display13_wake_notifications. Replay de reconexão em E | G, E | Wake host aprovado | Em investigação | Separar Display Sleep, System Sleep, DarkWake e hibernação |
| 1.0.08 Power & Thermal Efficiency | P1 | DC5, RC6 e RPSTAT1 duplicados aceitos | display_power_probe.py, gpu_rc6_probe.py e gpu_frequency_probe.py rejeitam ambiguidades | C | 7, 9 e 8 testes | Implementado | Comparar residência e energia em AC e bateria com brilho fixo |
| 1.0.09 Metal 2 & Multimedia | P1 | Precisão Metal e accounting de buffers | e6_qualification.py e gpu_memory_probe.py, sem alterar codecs | D, C, K | wxge_surface_pitch_receipt e 28 testes de memória | Em investigação | Medir Metal e VideoToolbox H.264/HEVC com conteúdo conhecido |
| 1.0.10 Build Security & Code Hardening | P0 | Campos parciais e duplicados | kern_tgl_capture_scalar.hpp e tools/capture_json.py | B, C, H, J | ASan, UBSan e Ruff | Implementado | Comparar dez diagnósticos históricos pelo caminho |
| 1.0.11 Release Integrity | P0 | Filtros não selecionavam a branch | ci.yml, engineering-quality.yml e qodana.yml selecionam HEAD do PR interno | G, K | diff --check aprovado, xcrun ausente localmente | Em investigação | Conferir manifests, dSYM, hashes e SBOM |
| 1.0.12 Final Qualification | P0 | Sem A/B/A da revisão | Três modos adicionais obrigatórios em ci.yml | G | 12 modos Python selecionados passaram, 374 não selecionados | Bloqueado | Revisão independente e A/B/A após CI |

~~~text
A a730eed0197b07639338cdf0c866c803a6fed636
B 2b738a18642e3a005c7743f9c199d8a7a241449c
C a1d9fdf25da84a32026e3b2d3eaf1b41ce7cc167
D d79bc5d7760c69720d4f79efac9545f2c0ad463a
E 5a5763614a742e2286454f4facb03c537d5f08e3
F 002878e1418b7825044a8e882fedc09f9c2204e0
G 4e6bfc320bc8fe785a7e0f80ccbf84e22db98576
H 75997b22a763f3f111be4c5029ba62818e1a6af1
I 1f68780f9e221d3df39219121511d693eee4927b
J dbbccf148a8ae51735ef781052a4236cdbe24b2a
K a77552fe47fa7a86148da19cb419aa2ef6bf59d0
~~~

## Reprodução e decisão física

GCC 14.2 C++17, ASan e UBSan em Linux. Para shutdown, wake e boot_handoff a execução suplementar trocou apenas o compilador do harness por g++ com -no-pie em memória. Sem doadores Apple locais. Os oito hashes das funções e os 16 arquivos de independent_review foram conferidos com a CI829. Para reproduzir os modos Python, instalar requirements-diagnostics.txt em venv e executar tools/test.py com --only e --require para cada nome abaixo.

~~~text
display_power_probe gpu_rc6_probe gpu_frequency_probe gpu_memory_probe
hdmi_audio_probe hdmi_hotplug_replay frame_pacing_probe e6_ui_probe
e6_visual_model e6_display_probe e6_qualification plist_safe
~~~

Não distribuir esta revisão como estável. Antes de instalar, conferir source-commit, ZIP, executável e dSYM por configuração. Usar a [rotina de conferência e cópia](../integration-0.9.0/INSTALL-ROLLBACK.md) somente com as identidades atuais. Conservar cópia inicializável da CI858, restaurá-la integralmente em caso de falha. Não misturar identidades RC1 e RC2.

No A515-57 46A3, Tahoe 25G342, 1080p60, painel 6 bpc, manter Graphics 0.4.6, Host Scheduler e -disablegfxfirmware. A1 e A2 usam CI858, B usa somente a nova revisão qualificada. Repetir em cada braço as mesmas condições de boot frio e quente, carga, temperatura, acessórios e brilho. Conferir UUID carregado, TGLPriorityBindingReady e TGLPriorityRetained. Guardar localmente somente as janelas relevantes.

~~~sh
pmset -g log | grep -E 'Sleep|Wake|DarkWake' | tail -80
ioreg -lw0 | grep -E 'TGLPriorityBindingReady|TGLPriorityRetained'
log show --last 30m --style compact --predicate 'process == "WindowServer" AND eventMessage CONTAINS[c] "timeout"'
~~~

Registrar também USB, ACPI e NVMe. Separar potência do pacote e consumo do notebook. A 60 Hz, o limiar estrito de 1,5 períodos é 25 ms. Rajadas não medem drops. Confrontar fotos, rampa e ICC. Testar reprodução prolongada, HDMI e USB-C após reconexão. Parar e restaurar A diante de congelamento, perda de painel ou regressão térmica.

## Segunda passagem do PR 100

- [CI859](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49571801805) cancelada após revisão do tratamento de status dos processos de teste. Na revisão H, [Engineering Quality 768](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49572373937) e [Qodana 80](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49572373387) passaram. [DeepSource](https://app.deepsource.com/gh/rodrigosalesf/WhateverXe-Enhanced/run/88255a8a-5809-4448-b24c-9793d7e60cd1/) reprovou C/C++ e Python, com ressalva sobre a base do PR. J explicita conversões e asserções. Preservar stdint.h e o array de layout fixo no kernel compilado com -nostdinc. Nenhuma supressão adicionada.
- [CI860](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49572373383/job/152641749377) falhou em xelp_video_irq_native aproximadamente 303 segundos após o relatório anterior. Compatível com o limite de 300 s, sem confirmação do retorno 124. K registra duração e retornos no log e executa os dois grupos independentes em diretórios separados. Mesmos doador, sanitizadores, oráculos, timeouts e critérios.
- No Linux, GCC 14.2 com ASan e UBSan, o comando direto `python3 tests/xelp_video_irq.py --compiler /usr/bin/g++ CAMINHO_DO_DOADOR` terminou em 380,204 s na sequência anterior e 203,642 s com K. SHA-256 do doador Tahoe 0.4.6 `6c8ab6cce50b9529679ee4fdf5b1c37d091677d945076f41cb4b7f8196c51449`. As 37 linhas ordenadas coincidiram, incluindo 31 detecções. As execuções compartilharam CPU em parte do intervalo. Não extrapolar tempo para o runner Intel ou para a GPU.
- I também rejeita métricas duplicadas, status booleano e linhas inválidas na comparação E6. A suíte local de 12 modos passou após os ajustes. Sem mudança nas oito funções e nos 16 arquivos protegidos.
- Conferir a última revisão e a análise por SHA no [PR 100](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/100). Os resultados de H não são transferidos a commits posteriores.
