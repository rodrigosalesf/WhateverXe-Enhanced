# Validação física da RC1 no Acer — CI829 / candidata / CI829

## Objetivo e estado

Este roteiro prepara a comparação **A1/B1/A2** no Acer Aspire A515-57, Intel Core i5-12450H, GPU física `8086:46A3`, painel interno N156HGA-EA3/CMN15F5, EDID `0DAE:15F5`, 1920×1080 e painel físico de **6 bits por componente**. Nenhuma execução física desta candidata é declarada neste documento.

O objetivo é confirmar que a integração preserva a qualidade visual e os usos já funcionais da CI829. A comparação usa a candidata identificada no [relatório final](FINAL-REPORT.md), com sua própria compilação aprovada, SHA-256, manifest e UUID. O número nominal `0.9.0` e a presença de um arquivo no EFI não bastam para identificar o binário carregado.

A fonte preparada para B1 é `77e94e9217e7854c480b68229769d369e4f6367b`. A [CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586) concluiu com sucesso os testes CPU/E6, builds DEBUG/RELEASE, 13 replays selecionados de display e 1 de media; os pacotes foram [auditados](ARTIFACTS.md). A [CI853](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650140) também passou para essa fonte. Os limites do [relatório final](FINAL-REPORT.md), incluindo o WebGL não aprovado, permanecem aplicáveis. A comparação física continua **não executada**.

As verificações de fonte e de CI estão em [E6-REVIEW.md](E6-REVIEW.md), a investigação WebGL e seu coletor em [WEBGL-QUALIFICATION.md](WEBGL-QUALIFICATION.md), os contratos dos componentes e argumentos em [COMPATIBILITY.md](COMPATIBILITY.md), e a troca do bundle/recuperação em [INSTALL-ROLLBACK.md](INSTALL-ROLLBACK.md).

## 1. Preparar uma comparação válida

| Fator | Condição a preservar e registrar |
| --- | --- |
| Binários | Mesmo Lilu, WhateverXe Graphics 0.4.6, AppleIntelTGLCompat 0.8.1 e demais componentes já instalados. Somente `WhateverXe.kext` muda entre A e B. Usar RELEASE em todos os braços; DEBUG exige comparação própria. |
| Boot e sistema | Mesmo OpenCore, `config.plist`, boot-args, BIOS/DVMT, instalação e build do macOS. Registrar a EFI realmente usada. Não redefinir NVRAM nem alterar proteções para obter um resultado. |
| Painel e configuração | Mesmo painel, resolução lógica e física, escala HiDPI, refresh, perfil ICC, brilho e estado já usado de Night Shift e ajustes de cor. Evitar que uma programação automática altere esses estados entre capturas. |
| Topologia | Começar somente com o painel interno. Para cada cenário externo, repetir o mesmo monitor, cabo, adaptador, porta e posição da tampa em A1/B1/A2. |
| Alimentação e carga | Mesma fonte de alimentação e condição comparável da bateria; mesmos aplicativos e tarefas em segundo plano. Registrar aquecimento ou carga adicional que torne a comparação desigual. |
| Imagem e observação | Mesmo arquivo de padrão, aplicativo, versão e zoom. Manter ângulo de observação, distância, iluminação e, para fotografias, exposição/foco/balanço de branco fixos. |
| Probes | Usar a mesma cópia dos coletores em todos os braços e registrar seu commit. O SHA do coletor é independente do SHA da kext carregada. |

O teste principal preserva o perfil E6 que já é usado. ST1 e ST2 são perfis distintos: não trocar de ST1 para ST2 junto com a versão da kext. Se já existem dois perfis previamente qualificados, executar uma sequência A/B/A separada para cada um. Um perfil que não foi usado permanece **não testado fisicamente**; não o habilitar apenas para preencher a matriz.

Verificar a mídia/cópia de recuperação CI829 antes de substituir a kext. Manter separados os ZIPs, manifests e símbolos de A e B. Os hashes e UUIDs esperados devem vir dos artefatos auditados, e não ser copiados da saída da máquina para fazer a verificação passar.

## 2. Executar A1, B1 e A2

| Braço | Fonte da kext | UUID RELEASE esperado | O que deve ser demonstrado |
| --- | --- | --- | --- |
| A1 | CI829, `964ef8aa7017d3be99557d0f02ef5356c80413d6` | `21841A71-9303-3AE2-9245-4746501EFC61` | Referência inicial, carregamento confirmado e observações dos cenários já funcionais. |
| B1 | CI854, `77e94e9217e7854c480b68229769d369e4f6367b` | `61B3D7D2-276E-36FF-8F89-EDA0B4AD1DAF` | Mesmas condições de A1; registrar também qualquer falha ou resultado incompleto. |
| A2 | O mesmo bundle CI829 usado em A1, após novo boot | `21841A71-9303-3AE2-9245-4746501EFC61` | Retorno à condição de referência; distingue uma diferença da candidata de uma mudança do ambiente. |

Em cada braço:

1. Inicializar pelo caminho conhecido, confirmar o bundle carregado pelo UUID de `kmutil showloaded` e registrar as versões dos componentes compartilhados. Se o UUID divergir, parar a comparação e localizar a cópia realmente carregada.
2. Capturar identidade, build do sistema, perfil, modos e evidências E6 pelo coletor já existente. Usar um diretório novo para cada braço, sem sobrescrever tentativas anteriores.
3. Executar primeiro as observações do painel interno, gradientes e interface. Avançar para troca de modo, saídas e cargas gráficas somente se os passos anteriores estiverem estáveis.
4. Executar os mesmos cenários na mesma ordem e registrar o tempo de cada observação. Uma carga não concluída permanece falha/incompleta; não remover a amostra da comparação.
5. Depois de B1, restaurar o bundle completo CI829 e repetir A2. Não conservar arquivos internos da candidata dentro do bundle antigo.

A preparação reproduzível da cópia dos probes e os comandos de coleta de identidade estão na [seção física de WebGL](WEBGL-QUALIFICATION.md#identidades-e-fatores-fixos). O coletor `tools/e6_qualification.py collect` exige o UUID esperado e um `--arm` correspondente às flags existentes. Ele coleta metadados e gera `ramp.png`; o benchmark GPU opcional não é solicitado na coleta inicial.

Ausência de receipt, `hardware_policy_status` sem confirmação, erro de consulta ou divergência de perfil não equivalem a PASS. Conservar o diagnóstico e distinguir falta de evidência de uma regressão demonstrada. A comparação automática `e6_qualification.py compare` exige também as linhas completas do benchmark offscreen: uma coleta apenas de identidade não satisfaz esse contrato. Não habilitar o benchmark apenas para forçar uma comparação automática; a etapa visual abaixo tem seus próprios registros.

## 3. Matriz de observação física

| Área | Observação em cada braço | Critério e evidência |
| --- | --- | --- |
| Identidade e aceleração | UUID do WEX carregado, GPU física, versões Graphics/Compat e device usado por uma aplicação gráfica já funcional. Executar uma carga curta com conclusão e resultado verificável. | Mesma GPU e componentes; o arquivo instalado, a enumeração Metal ou uma flag IORegistry isolada não comprovam execução acelerada. |
| Gradientes e banding | Abrir o mesmo `ramp.png` gerado pelo coletor, em modo nativo e zoom fixo. Comparar cinza, próximos do preto, canais RGB e faixa mista. | Nenhuma nova faixa, quebra de continuidade, perda de detalhe, dominante de cor ou cintilação em B1. Conservar captura digital e fotografia comparáveis. |
| ST1/ST2 e precisão E6 | Registrar o perfil efetivamente solicitado, plano e observação existentes, DDI/pipe e identidade exata do painel. Conferir ST1 ou ST2 conforme o perfil preservado. | Planejamento/receipt compatíveis com a CI829. Os valores preservados `0x01800154`/`0x01800158` são contratos de registro, não prova óptica de dithering ou FRC. |
| Gamma e LUT | Comparar tons escuros, neutralidade e extremos RGB antes/depois de troca de modo e retorno à resolução inicial; manter ICC idêntico. | Ausência de mudança nova de gamma, canal trocado, clipping ou perda de precisão. Receipts completos, quando presentes, apoiam a observação; não substituem medição óptica. |
| HiDPI e modos | Usar apenas os modos já disponíveis: nativo → HiDPI habitual → nativo, repetindo a mesma sequência nos três braços. | Texto e composição íntegros, geometria correta, painel recuperado e mesma cor depois da volta. Não criar novos modos ou overrides nesta comparação. |
| Transparências e interface | Mesmas janelas e fundo; Finder, Dock, Mission Control e animações já usadas, na mesma sequência. | Ausência de novos blocos, sombras incorretas, flicker, artefatos ou travamentos. Uma avaliação de fluidez deve ser registrada como observação, sem convertê-la em FPS medido. |
| Brilho e painel interno | Brilho nos níveis habituais, boot com tampa aberta e recuperação de tela nos cenários previamente suportados. | Sem perda de backlight, tela preta ou alteração de cor em B1. Não modificar PWM, EDID, taxa ou temporização para corrigir a amostra. |
| HDMI | Se disponível: conectar, usar interno+externo, desconectar e verificar o painel interno, com o mesmo monitor/cabo. | Retorno consistente, imagem íntegra e sem regressão do áudio já funcional. Não alterar AppleALC/TGLDmic para qualificar este teste. |
| USB-C / DP Alt Mode | Se disponível: mesma porta/adaptador, conexão, desconexão e reconexão; se a suspensão já é funcional, repetir o ciclo suportado e a recuperação do painel. | Não manter um estado de ownership perdido após reconexão válida. Registrar sinais e tempo de recuperação; falta de equipamento permanece não testada. DP Alt Mode não comprova Thunderbolt/MST. |
| WebGL1 e WebGL2 | Executar o mesmo probe WKWebView e seus critérios no A/B/A físico; conservar stdout, stderr e summary de cada braço. | Exigir resultado, pixels e contexto válidos para cada versão. Nenhuma exceção por causa do runner. A falha reproduzida na VM continua preservada separadamente. |
| Vídeo e fullscreen | Mesmos arquivos H.264/HEVC já funcionais, player e duração; janela → fullscreen → janela. Iniciar com observação curta e, se estável, repetir uma sessão usual de pelo menos 10 minutos. | Contar frames quando a ferramenta fornecer recibos; registrar drops, corrupção, congelamentos e modo de decodificação. Playback isolado não prova hardware nem suporte novo a VP9/AV1/4K60. |
| Energia e estabilidade | Idle e a mesma carga habitual, com condições fixas; comparar consumo/CPU somente quando existirem medições equivalentes. Testar reinício, desligamento e suspensão apenas nos cenários já suportados. | Sem novos panics/freezes ou perda de recuperação. Não inferir ganho energético de uma amostra ou de frequência publicada. |

O PNG de 16 bits é uma entrada controlada; sua profundidade de arquivo não aumenta a profundidade física do painel. Capturas digitais ajudam a separar corrupção produzida antes do scanout de efeitos observados na tela. Elas não comprovam ausência de banding, dithering, FRC ou cintilação no painel. Fotografias exigem condições fixas e também têm limites de exposição, processamento e moiré.

## 4. Registro e decisão

Usar uma linha por cenário, mantendo as mesmas evidências para A1, B1 e A2:

| Campo | Registro |
| --- | --- |
| Identidade | SHA da kext, UUID carregado, SHA-256 do ZIP e executável, manifest, configuração RELEASE/DEBUG, commit dos probes. |
| Ambiente | Build macOS, versões dos componentes, boot-args atuais, perfil ICC/hash, brilho, resolução/escala/refresh, alimentação, telas/cabos e estado da tampa. |
| Resultado | `aprovado`, `reprovado`, `inconclusivo` ou `não executado`, com o comportamento observado e horário/duração. |
| Arquivos | Relatórios de identidade, resultados dos probes, fotos/capturas correspondentes e logs relevantes quando houver erro. Manter identificadores pessoais nos arquivos locais e remover esses dados antes de publicar evidências. |

| Resultado A1/B1/A2 | Interpretação |
| --- | --- |
| A1 e A2 concordam; B1 preserva os critérios | Cenário físico aprovado para esta candidata e estas condições. Não generaliza para outros painéis, GPUs, modos ou workloads. |
| A1 e A2 passam; B1 falha de modo reproduzível | Regressão da candidata a investigar; manter CI829 como configuração de uso. |
| A1, B1 e A2 falham da mesma forma | Limitação compartilhada ou condição ambiental; o critério continua reprovado, sem atribuição automática à integração. |
| A1 e A2 diferem, ou há mismatch de identidade/perfil | Comparação inconclusiva. Preservar as tentativas e corrigir o fator antes de decidir. |
| Falta hardware, receipt ou cenário não foi executado | Pendente/não executado. Não converter em aprovação. |

Tela preta persistente, panic, corrupção repetida, perda de recuperação ou falha de inicialização interrompem a progressão para cargas maiores. Usar o [rollback CI829](INSTALL-ROLLBACK.md#rollback) e conservar a evidência já obtida. Não desabilitar verificações ou proteções para concluir a matriz.

A entrega continua **0.9.0-RC1** até que a avaliação física aplicável e a revisão de qualidade sustentem sua promoção. Metal 3/4, MPS, Vulkan/MoltenVK e demais pesquisas do [PR #97](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/97) ficam em branches de pesquisa separadas e não fazem parte dos critérios de suporte novo desta candidata.
