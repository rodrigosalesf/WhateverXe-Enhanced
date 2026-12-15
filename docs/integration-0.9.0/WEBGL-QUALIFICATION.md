# WebGL — comparação Tahoe e roteiro A/B/A no Acer

## Conclusão e limite atual

A [qualificação 19, run 49484650023](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023), na fonte candidata `77e94e9217e7854c480b68229769d369e4f6367b`, concluiu a comparação com a CI829 exata (`964ef8aa7017d3be99557d0f02ef5356c80413d6`) no mesmo runner. Os dois braços reproduzem WebGL1 e WebGL2 com `context-lost`, erro `37442`, estágio `context`, antes de clear ou readback. Canvas 2D passa. `webgl.stdout` e `summary.json` são idênticos byte a byte entre os braços. As qualificações 14, 16, 17 e 18 permanecem registradas abaixo, com suas próprias identidades.

O resultado confirma os controles anteriores preservados abaixo: a [qualificação 12](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49465121262), em `46a3dd929e02a2b98e6b84e18318400933377cf7`, e o [controle histórico, qualificação 7](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48453222499), em um ancestral da CI829, já produziam o mesmo `webgl.stdout`; a qualificação 13 acrescentou o primeiro controle exato da CI829. Isso sustenta uma limitação preexistente da combinação VM/WebKit/probe; não identifica qual desses componentes provoca a perda de contexto. A VM apresenta `Apple Paravirtual device`. O workflow apenas compila e executa programas de usuário: não instala nem carrega WhateverXe ou AppleIntelTGLCompat. Não há execução da candidata no kernel à qual atribuir esse resultado.

**WebGL continua reprovado nesse ambiente; o gate permanece ativo. A qualificação no Acer físico está pendente.** Nenhuma alteração no driver, nos critérios do probe ou nas proteções do sistema é justificada por essa observação de VM. Um resultado comum aos dois braços também não excluiria uma diferença física de comportamento ou de incidência.

Os resultados permanecem vinculados às respectivas fontes: CI843/CI844 e Tahoe14 correspondem a `dc5825b6af74cbba98bd9956e4feedb929987208`; CI845/CI846 correspondem à revisão intermediária `ce93817a1cebeaf2edb623c8df6b4c81efffa454`; CI847/CI848 e Tahoe16 correspondem a `bc6e2ab25730dc0642bfabb0de71568c1df6ca6b`; CI849/CI850 e Tahoe17 correspondem a `9d1713246b1862a76c06913cff7c91efbf34d85d`; CI851/CI852 e Tahoe18 correspondem a `660a5f2561040d6985144e6f47511271527a33f4`; CI853/CI854 e Tahoe19 correspondem a `77e94e9217e7854c480b68229769d369e4f6367b`. A conclusão de Tahoe19 não substitui os gates de compilação, replays ou artefatos dessa fonte. A validação física A/B/A permanece necessária para a promoção da candidata.

## Evidência comparável

| Referência | Fonte realmente executada | Ambiente e resultado |
|---|---|---|
| [CI829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913) | `964ef8aa7017d3be99557d0f02ef5356c80413d6` | CI original de CPU/build em macOS 15.8.3/24H241. Os controles exatos em Tahoe foram executados posteriormente como checkouts separados nas qualificações 13, 14, 16, 17, 18 e 19. |
| [Tahoe 7](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48453222499) | `863bdd4a47bd7c30ef742fd7c37d22e7f6dfb198`, ancestral da CI829 | Canvas 2D passa; WebGL1/2 perdem o contexto. Controle histórico com fontes equivalentes, não um run do SHA exato da CI829. |
| [Tahoe 12](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49465121262) | `46a3dd929e02a2b98e6b84e18318400933377cf7` | Mesmo resultado WebGL do controle histórico. Job `152271550162`, tentativa 1, reprovado. |
| [Tahoe 13](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49471164283) | `8cff4cb3b349e8865f6bf1771a92cd07fec40dee` e CI829 exata | Primeiro controle exato no mesmo runner; ambos reproduzem a perda de contexto. Job `152291621589`, tentativa 1, reprovado. |
| [Tahoe 14](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150) | `dc5825b6af74cbba98bd9956e4feedb929987208` e CI829 exata | Controle concluído da fonte da CI843/CI844; ambos reproduzem a perda de contexto. Job `152295046153`, tentativa 1, reprovado. |
| [Tahoe 16](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593542) | `bc6e2ab25730dc0642bfabb0de71568c1df6ca6b` e CI829 exata | Controle concluído da fonte CI847/CI848; ambos reproduzem a perda de contexto. Job `152316184778`, tentativa 1, reprovado. |
| [Tahoe 17](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262844) | `9d1713246b1862a76c06913cff7c91efbf34d85d` e CI829 exata | Controle concluído da fonte CI849/CI850; ambos reproduzem a perda de contexto. Job `152325061132`, tentativa 1, reprovado. |
| [Tahoe 18](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611356) | `660a5f2561040d6985144e6f47511271527a33f4` e CI829 exata | Controle concluído da fonte CI851/CI852; ambos reproduzem a perda de contexto. Job `152332900307`, tentativa 1, reprovado. |
| [Tahoe 19](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023) | `77e94e9217e7854c480b68229769d369e4f6367b` e CI829 exata | Controle concluído da fonte CI853/CI854; ambos reproduzem a perda de contexto. Job `152336281744`, tentativa 1, reprovado. |

As qualificações históricas Tahoe 7 e 12 registraram os mesmos valores abaixo;
os controles exatos 13, 14, 16, 17, 18 e 19 preservaram esse ambiente:

| Condição | Valor observado |
|---|---|
| Runner / imagem | `macos-26-intel` / `macos-26`, imagem `20261208.0923.1` |
| Arquitetura | `x86_64` |
| macOS | `26.7.3`, build `25G342` |
| Xcode / SDK | `26.6` (`17F113`) / macOS SDK `26.5` |
| Swift | `6.3.3`, `swiftlang-6.3.3.1.3`, `clang-2100.1.1.101` |
| Device visto por Metal | `Apple Paravirtual device`; identificadores de registro específicos de cada VM |

Arquivos auditados em `863bdd4a…`, CI829 e `46a3dd9…` são idênticos:

| Arquivo | SHA-256 nas três revisões |
|---|---|
| `tools/ci/tahoe_graphics.py` | `a1edefdeacd294cdecbfb405d56d9d40ac6efeb261d150f5b3c665d42f725436` |
| `tools/webgl_probe.swift` | `3449b30953e93f90b47f49323cf72ad2029e8fd3468d75d2f61691ba17f030fc` |
| `tools/webgl_probe.js` | `b4170afe3e29fab35fb807ede7be1b2adbd470f3cfbf1d25c4ee084ef9310434` |
| `tests/webgl_probe.js` | `c589730230e696d5e5c32c1f78f61d979e568ba70e0b9cc4bf53ed23de574d6d` |

Também foram comparados, sem diferenças, os probes Metal, image integrity, apresentação Swift/analisador Python, coleta de memória, `plist_safe.py` e `checked_exec.py`. A diferença entre os workflows da CI829 e `46a3dd9…` é a inclusão da branch de integração no trigger e na condição do job; runner, comandos, limites e critério WebGL são os mesmos. Os valores acima podem ser reproduzidos com `git show REVISAO:CAMINHO` e SHA-256 dos bytes resultantes.

Artifacts originais, cujos ZIPs foram baixados e tiveram o digest conferido:

| Artifact | SHA-256 |
|---|---|
| [Tahoe 7 — 16356194477](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48453222499/artifacts/16356194477) | `30b131d952806bca3541adaeb617118e472bbe3ebfca69521e466ec1fceded11` |
| [Tahoe 12 — 16844257249](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49465121262/artifacts/16844257249) | `fbc942db66f03e61e88d6e4bf97185711323c39484cc8efc91c727bb0d3d8605` |
| `webgl.stdout`, em ambos | `1e113650652dd800f88c1d2f4f4c7be22ab1a1135899c4fafc05f5a9e019c020` |

`toolchain.txt`, `summary.json`, os stdout/stderr individuais e os logs dos jobs preservam o contexto da comparação. A [triagem anterior](STATIC-ANALYSIS.md#webgl-na-vm-falha-preservada-e-comparação-histórica) registra a mesma limitação nas candidatas anteriores. A evidência histórica da revisão `46a3dd9…` permanece preservada, e os controles exatos posteriores estão detalhados a seguir.

### O gate e os outros resultados

O executável Swift retorna zero quando consegue **observar** um relatório JSON. Esse retorno não aprova WebGL. O [validador existente](../../tools/ci/tahoe_graphics.py) exige `pass` de `canvas2d`, `webgl1` e `webgl2`, converte a observação acima em `incomplete` e termina o workflow com código 1. Reaplicar esse validador aos dois artifacts reproduziu a rejeição. O self-test `node tests/webgl_probe.js` passou; ele verifica classificações e coordenadas com fixtures de CPU, não cria um contexto WebGL real.

Na qualificação 12, compilação dos quatro probes, Metal, imagens, apresentação, análise de apresentação e coleta de memória terminaram com os retornos exigidos. O alcance continua restrito: duas observações adicionais de `texture-getBytes` em texturas shared tiveram divergência em `(0,0)`, admitida pelo contrato preexistente; os readbacks obrigatórios passaram. A apresentação declara `bounded-observation-not-qualification`, com 89 apresentações confirmadas de 90 submissões, e a coleta de memória não prova ownership ou ausência de vazamento. Esses resultados não certificam a GPU Intel do Acer.

### Controle exato da CI829 no mesmo runner

A [qualificação 13, run 49471164283](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49471164283), tentativa 1, executou primeiro `8cff4cb3b349e8865f6bf1771a92cd07fec40dee` e depois um checkout separado da CI829 exata, `964ef8aa7017d3be99557d0f02ef5356c80413d6`. Ambos usaram o job `152291621589`, runner `1000008198` e o mesmo Apple Paravirtual device (`0x1000002ee`). Os arquivos de toolchain são idênticos exceto pelo SHA de cada checkout; imagem/OS/SDK permanecem os da tabela acima.

**O controle exato reproduziu a falha.** `webgl.stdout` e `summary.json` são idênticos byte a byte entre os braços: Canvas 2D passa, WebGL1/2 registram `context-lost`, `37442`, estágio `context`. Os dois coletores retornaram 1 e o workflow terminou com `failure`. Checkout, validação do ambiente, compilação e upload passaram; não houve falha de infraestrutura do controle. O critério WebGL não foi alterado.

| Artifact do controle no mesmo runner | SHA-256 conferido |
|---|---|
| [Candidata — 16847177041](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49471164283/artifacts/16847177041) | `7aa42a0d930085b5025123903b8d747042fdc4e1c82ffc8958d70634454a3c73` |
| [CI829 — 16846802229](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49471164283/artifacts/16846802229) | `2c568ac6f68cc6401676da6b0c8536db4f45b6af0f131e893032133ef28b74e4` |

Os demais contratos exigidos do coletor passaram em ambos os braços. As observações adicionais de `texture-getBytes` shared divergiram nos dois; a apresentação confirmou 88/90 frames na candidata e 89/90 na referência, dentro do alcance limitado preexistente. Essas contagens isoladas não medem uma mudança de desempenho. Este ensaio comprova repetibilidade dos probes nesse ambiente, não uma comparação entre duas kexts carregadas. O teste físico A/B/A continua pendente.

### Controle concluído da fonte CI843/CI844 — qualificação 14

A [qualificação 14](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150), tentativa 1, concluiu em 2026-12-15 com `failure`, preservando o gate. O [job `152295046153`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150/job/152295046153) executou `dc5825b6af74cbba98bd9956e4feedb929987208` e, depois, o checkout exato `964ef8aa7017d3be99557d0f02ef5356c80413d6` no runner `1000008215`. Ambos observaram o mesmo `Apple Paravirtual device`, registry ID `0x1000002ed`. A toolchain só difere na primeira linha, que identifica o SHA; OS, imagem, arquitetura, Xcode, SDK e Swift permanecem iguais.

| Evidência da qualificação 14 | Resultado confirmado |
|---|---|
| Checkout, validação do ambiente, compilação e upload | Concluídos nos dois braços |
| Canvas 2D | `pass` nos dois braços |
| WebGL1 e WebGL2 | `context-lost`, erro `37442`, estágio `context`, nos dois braços |
| `webgl.stdout` | Idêntico; SHA-256 `1e113650652dd800f88c1d2f4f4c7be22ab1a1135899c4fafc05f5a9e019c020` |
| `summary.json` | Idêntico; SHA-256 `5a803d1ea3e6abba31ccd822d17ecad0eea5cae6c71d927d61c222155d35509e` |
| Validador obrigatório | WebGL `incomplete`; os dois coletores retornaram 1, mantendo o workflow reprovado |
| Demais contratos exigidos do coletor | `pass`, dentro do alcance limitado dos probes |

Os ZIPs originais abaixo foram baixados, seus digests foram conferidos contra a API do GitHub e todos os membros passaram na verificação CRC:

| Artifact da qualificação 14 | SHA-256 conferido |
|---|---|
| [Candidata — 16847278170](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150/artifacts/16847278170) | `61e417c0416fe20af51cdffbe82b398a39f7bfb2c63b887d8a723b214033b0bd` |
| [CI829 — 16847782043](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472197150/artifacts/16847782043) | `fd86eb99a268cedf336a5cac6b6111f08de824ca83664cfc91ffa6adb818f670` |

As duas observações adicionais de `texture-getBytes` em texturas shared divergiram nos dois braços, enquanto os readbacks obrigatórios passaram. A apresentação registrou `bounded-observation-not-qualification`, com 87/90 apresentações confirmadas na candidata e 89/90 no controle. Os primeiros eventos, cache e inicialização não são controlados por um desenho A/B/A nessa VM; essas contagens e os tempos isolados não qualificam desempenho nem uma regressão do driver. Os resultados foram preservados, sem alterar os critérios existentes.

Esta conclusão aplica-se aos probes e ao ambiente observados. Ela não aprova WebGL na VM nem transfere aprovação física para o SHA da CI844 ou para revisões posteriores. Uma correção independente do driver deve ter seus próprios testes aplicáveis, sem usar esta falha de VM como evidência de causalidade. Não é necessário repetir a investigação WebGL para fechar a correção das fixtures de display.

### Controle da fonte CI847/CI848 — qualificação 16

A [qualificação 16](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593542), tentativa 1, concluiu com `failure`. O [job `152316184778`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593542/job/152316184778) executou `bc6e2ab25730dc0642bfabb0de71568c1df6ca6b` e o checkout separado da CI829 exata no runner `1000008252`. Os dois braços observaram o mesmo `Apple Paravirtual device`, registry ID `0x1000002e9`. O conteúdo de `toolchain.txt` é idêntico após a primeira linha, que identifica o SHA do checkout; o ambiente permanece o da tabela acima.

| Evidência da qualificação 16 | Resultado confirmado |
|---|---|
| Checkout, validação do ambiente, compilação e upload | Concluídos nos dois braços |
| Canvas 2D | `pass` nos dois braços |
| WebGL1 e WebGL2 | `context-lost`, erro `37442`, estágio `context`, nos dois braços |
| `webgl.stdout` | Idêntico; SHA-256 `1e113650652dd800f88c1d2f4f4c7be22ab1a1135899c4fafc05f5a9e019c020` |
| `summary.json` | Idêntico; SHA-256 `5a803d1ea3e6abba31ccd822d17ecad0eea5cae6c71d927d61c222155d35509e` |
| Validador obrigatório | WebGL `incomplete`; os dois coletores retornaram 1 e o workflow foi reprovado |
| Demais contratos exigidos do coletor | `pass`, dentro do alcance limitado dos probes |

Os arquivos ZIP foram baixados do run oficial, tiveram tamanho e SHA-256 conferidos contra os metadados da API do GitHub e passaram na verificação CRC de todos os membros:

| Artifact da qualificação 16 | Tamanho | SHA-256 conferido |
|---|---:|---|
| [Candidata — 16850084400](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593542/artifacts/16850084400) | 18.280 bytes | `1afd8af42a8d0d3443197346684c1bcc4d7c3b19ac5d7381f5aa9f2dd7a4747d` |
| [CI829 — 16850760268](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49478593542/artifacts/16850760268) | 18.243 bytes | `084e5734c77ab21a789f20c3b801390ec885249d2cbb164cb785919f34b92d29` |

As duas observações adicionais de `texture-getBytes` em texturas shared divergiram em ambos os braços; os readbacks obrigatórios passaram. A apresentação permaneceu `bounded-observation-not-qualification`, com 89/90 apresentações confirmadas em cada braço, dois intervalos longos na candidata e três no controle. Essas observações não constituem uma comparação de desempenho nem qualificam o hardware Intel.

O resultado repete a falha comum já preservada em Tahoe14, agora com a identidade da fonte `bc6e2ab…`. **WebGL não foi aprovado; o gate continua ativo e nenhum driver da candidata foi carregado no kernel da VM.** A evidência não atribui a perda de contexto à integração e não substitui a validação física A/B/A preparada abaixo. Nenhuma nova execução foi solicitada para resolver essa limitação: esta seção registra a execução automática oficial da fonte publicada.

### Controle da fonte CI849/CI850 — qualificação 17

A [qualificação 17](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262844), tentativa 1, concluiu com `failure`. O [job `152325061132`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262844/job/152325061132) executou `9d1713246b1862a76c06913cff7c91efbf34d85d` e a CI829 exata em checkouts separados no runner `1000008271`. Ambos observaram o mesmo `Apple Paravirtual device`, registry ID `0x1000002ed`, com a toolchain acima; `toolchain.txt` só difere na linha que identifica o SHA.

| Evidência da qualificação 17 | Resultado confirmado |
|---|---|
| Checkout, validação do ambiente, compilação e upload | Concluídos nos dois braços |
| Canvas 2D | `pass` nos dois braços |
| WebGL1 e WebGL2 | `context-lost`, erro `37442`, estágio `context`, nos dois braços |
| `webgl.stdout` | Idêntico; SHA-256 `1e113650652dd800f88c1d2f4f4c7be22ab1a1135899c4fafc05f5a9e019c020` |
| `summary.json` | Idêntico; SHA-256 `5a803d1ea3e6abba31ccd822d17ecad0eea5cae6c71d927d61c222155d35509e` |
| Validador obrigatório | WebGL `incomplete`; os dois coletores retornaram 1 e o workflow foi reprovado |
| Demais contratos exigidos do coletor | `pass`, dentro do alcance limitado dos probes |

Os dois ZIPs oficiais tiveram tamanho e SHA-256 conferidos contra os metadados da API do GitHub e passaram na verificação CRC de todos os membros:

| Artifact da qualificação 17 | Tamanho | SHA-256 conferido |
|---|---:|---|
| [Candidata — 16851968001](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262844/artifacts/16851968001) | 18.528 bytes | `341d6825b64088e65a9615c2c545a930a9e67d057ab794c159d5df82fcb6f346` |
| [CI829 — 16851388936](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49481262844/artifacts/16851388936) | 18.220 bytes | `5fde257d98511c5b5b604cd48832de16fda4ea5e603a9031170d8d8a162c9ae1` |

As duas observações adicionais de `texture-getBytes` em texturas shared divergiram em ambos os braços; os readbacks obrigatórios passaram. A apresentação permaneceu `bounded-observation-not-qualification`, com 89/90 apresentações confirmadas em cada braço. Foram observados três intervalos longos na candidata e zero no controle; `mode_refresh_consistent` foi `false` na candidata e `true` no controle. Esses dados permanecem no relatório original, sem promoção a evidência de desempenho, estabilidade prolongada ou regressão da kext.

Esta é outra execução automática do workflow sobre a fonte publicada, sem reexecução manual para investigar o driver. **WebGL permanece reprovado na VM; nenhuma proteção ou critério foi relaxado.** A comparação reproduz a falha comum à CI829 e conserva os limites de interpretação e o roteiro físico A/B/A.

### Controle da fonte CI851/CI852 — qualificação 18

A [qualificação 18](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611356), tentativa 1, concluiu com `failure`. O [job `152332900307`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611356/job/152332900307) executou `660a5f2561040d6985144e6f47511271527a33f4` e o checkout separado da CI829 exata no runner `1000008296`. Ambos observaram o mesmo `Apple Paravirtual device`, registry ID `0x1000002ea`. A toolchain permaneceu igual à tabela acima; os arquivos `toolchain.txt` diferem apenas no SHA de cada checkout.

| Evidência da qualificação 18 | Resultado confirmado |
|---|---|
| Checkout, validação do ambiente, compilação e upload | Concluídos nos dois braços |
| Canvas 2D | `pass` nos dois braços |
| WebGL1 e WebGL2 | `context-lost`, erro `37442`, estágio `context`, nos dois braços |
| `webgl.stdout` | Idêntico; SHA-256 `1e113650652dd800f88c1d2f4f4c7be22ab1a1135899c4fafc05f5a9e019c020` |
| `summary.json` | Idêntico; SHA-256 `5a803d1ea3e6abba31ccd822d17ecad0eea5cae6c71d927d61c222155d35509e` |
| Validador obrigatório | WebGL `incomplete`; os dois coletores retornaram 1 e o workflow foi reprovado |
| Demais contratos exigidos do coletor | `pass`, dentro do alcance limitado dos probes |

Os dois ZIPs oficiais tiveram tamanho e SHA-256 conferidos contra os metadados da API do GitHub e passaram na verificação CRC de todos os membros:

| Artifact da qualificação 18 | Tamanho | SHA-256 conferido |
|---|---:|---|
| [Candidata — 16851998846](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611356/artifacts/16851998846) | 18.295 bytes | `dc82862e26e92bf8c0a7d71ed27b86dfa75c8f98b785ea4e6fcfd1404cdb4a2d` |
| [CI829 — 16852945728](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49483611356/artifacts/16852945728) | 18.384 bytes | `b335f8f3f21edf1fd16c39825f2a3dd4642083a81ca6b8073b851bf67979209b` |

As duas observações adicionais de `texture-getBytes` em texturas shared divergiram em ambos os braços, com os readbacks obrigatórios aprovados. A apresentação permaneceu `bounded-observation-not-qualification`: 89/90 apresentações confirmadas em cada braço, zero intervalos longos na candidata e um no controle; `mode_refresh_consistent=false` nos dois. Os dados originais permanecem disponíveis, sem inferência de desempenho ou estabilidade prolongada.

**WebGL continua reprovado na VM e o gate permanece ativo.** Esta execução automática confirma a falha comum à CI829 para a identidade `660a5f2…`; ela executa probes de usuário e não carrega WhateverXe no kernel. A evidência não atribui a perda de contexto à integração, não verifica as correções do driver e não substitui os replays aplicáveis ou o A/B/A físico abaixo.

### Controle da fonte CI853/CI854 — qualificação 19

A [qualificação 19](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023), tentativa 1, concluiu com `failure`. O [job `152336281744`](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023/job/152336281744) executou `77e94e9217e7854c480b68229769d369e4f6367b` e a CI829 exata em checkouts separados no runner `1000008311`. Ambos observaram o mesmo `Apple Paravirtual device`, registry ID `0x1000002f5`. O conteúdo de `toolchain.txt` é idêntico após a linha do SHA, e os valores de OS, imagem, arquitetura, Xcode, SDK e Swift continuam os da tabela acima.

| Evidência da qualificação 19 | Resultado confirmado |
|---|---|
| Checkout, validação do ambiente, compilação e upload | Concluídos nos dois braços |
| Canvas 2D | `pass` nos dois braços |
| WebGL1 e WebGL2 | `context-lost`, erro `37442`, estágio `context`, nos dois braços |
| `webgl.stdout` | Idêntico; SHA-256 `1e113650652dd800f88c1d2f4f4c7be22ab1a1135899c4fafc05f5a9e019c020` |
| `summary.json` | Idêntico; SHA-256 `5a803d1ea3e6abba31ccd822d17ecad0eea5cae6c71d927d61c222155d35509e` |
| Validador obrigatório | WebGL `incomplete`; os dois coletores retornaram 1 e o workflow foi reprovado |
| Demais contratos exigidos do coletor | `pass`, dentro do alcance limitado dos probes |

Os dois ZIPs oficiais tiveram tamanho e SHA-256 conferidos contra os metadados da API do GitHub e passaram na verificação CRC de todos os membros:

| Artifact da qualificação 19 | Tamanho | SHA-256 conferido |
|---|---:|---|
| [Candidata — 16852632989](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023/artifacts/16852632989) | 18.282 bytes | `748b71435aa8e1563042e504a6cd68b8a7baef2ce8e0acc9c6a5a64dbcc4e020` |
| [CI829 — 16852742032](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484650023/artifacts/16852742032) | 18.123 bytes | `36fcf776f1f6faad953f51107b746f0e908bff2a0d914e019dcb1418d1f76ece` |

As duas observações adicionais de `texture-getBytes` em texturas shared divergiram nos dois braços, enquanto os readbacks obrigatórios passaram. A apresentação permaneceu `bounded-observation-not-qualification`, com 88/90 apresentações confirmadas na candidata e 89/90 no controle, zero intervalos longos nos dois e `mode_refresh_consistent=true`/`false`, respectivamente. As contagens e os tempos permanecem como observações limitadas; não qualificam desempenho nem uma regressão do driver.

**WebGL permanece reprovado na VM e o gate continua ativo.** Esta execução automática vincula a repetição da falha comum à fonte `77e94e9…`, sem instalar ou carregar a kext no kernel. O resultado não atribui a perda de contexto à integração, não aprova WebGL e não substitui os replays ou a validação A/B/A no Acer.

## Teste A/B/A reproduzível no Acer físico

Este roteiro está preparado para execução após a liberação técnica e a auditoria dos artifacts; não foi executado nesta revisão. Reutiliza [o coletor existente](../../tools/ci/tahoe_graphics.py), [o probe WKWebView](../../tools/webgl_probe.swift), [o JavaScript existente](../../tools/webgl_probe.js) e [a verificação de UUID/E6](../../tools/e6_qualification.py).

### Identidades e fatores fixos

| Braço | Kext a inicializar | Comparação |
|---|---|---|
| A1 | CI829, commit `964ef8aa7017d3be99557d0f02ef5356c80413d6`, artifact auditado | Primeira captura de referência |
| B1 | Candidata final aprovada, identificada por commit, ZIP, hash e UUID próprios | Alterar somente a kext prevista pela comparação |
| A2 | O mesmo artifact de A1, após novo boot | Verificar se a condição inicial retorna |

Conservar o mesmo Acer e GPU física `8086:46A3`, instalação/build do Tahoe, payload completo do Graphics/Compat, Lilu/AMFIAnchor, EFI, argumentos de boot, BIOS/DVMT/RAM, topologia de telas, resolução/escala, refresh, ICC, brilho e condição de alimentação. Usar sessão gráfica local iniciada e o mesmo conjunto de processos. Não alterar flags E6 ou opções do Safari para tentar obter PASS. Se a candidata exigir outra dependência, tratar essa mudança como outro fator, com controle próprio; não chamar a comparação de troca isolada de WhateverXe.

Manter o boot de recuperação existente. Conferir os manifests, hashes e UUIDs do binário e dSYM antes de cada boot. A versão nominal ou um arquivo no EFI não prova o que foi carregado: o UUID esperado deve vir do artifact auditado, e `e6_qualification.py` deve encontrar esse mesmo UUID em `kmutil showloaded`. Registrar também as versões/identidades carregadas dos componentes compartilhados. O ZIP RELEASE da CI829 auditado em [BASELINE-CI829](BASELINE-CI829.md) tem SHA-256 `e9dc3f8a86eab3055d2b4974c22cfcf449814ccd6a9884980ff2f31e01de99a1`.

### Preparar uma única cópia dos probes

Executar todos os braços com a mesma cópia de ferramentas. O commit abaixo contém os probes idênticos à CI829. O commit da ferramenta é independente do commit da kext carregada.

```sh
git worktree add --detach ../wex-webgl-harness 46a3dd929e02a2b98e6b84e18318400933377cf7
cd ../wex-webgl-harness
python3 -m venv .venv
.venv/bin/python -m pip install --only-binary=:all: --no-deps -r requirements-diagnostics.txt
pwd -P
```

### Capturar cada braço

Após cada boot correspondente, preencher os valores abaixo com o braço real. `WEX_WEBGL_HARNESS` deve conter o caminho absoluto do mesmo checkout preparado acima, exibido por `pwd -P`; cada execução volta explicitamente a esse diretório. `WEX_E6_ARM` é o nome aceito pelo coletor que corresponde às flags **já presentes**: por exemplo, `e6-off`, `e6-st1` ou `e6-st2`. Não mudar as flags entre A1, B1 e A2. Criar diretórios novos; conservar falhas e tentativas incompletas.

```sh
set -euo pipefail
WEX_WEBGL_HARNESS='/CAMINHO/ABSOLUTO/wex-webgl-harness'
WEX_WEBGL_CASE='../webgl-acer/A1'
WEX_DRIVER_SHA='964ef8aa7017d3be99557d0f02ef5356c80413d6'
WEX_EXPECTED_UUID='SUBSTITUIR-PELO-UUID-DO-ARTIFACT-AUDITADO'
WEX_E6_ARM='SUBSTITUIR-PELO-BRACO-E6-ATUAL'

cd "$WEX_WEBGL_HARNESS"
mkdir -p ../webgl-acer
mkdir "$WEX_WEBGL_CASE"
printf '%s\n' "$WEX_DRIVER_SHA" > "$WEX_WEBGL_CASE/driver-source-declared.txt"
git rev-parse HEAD > "$WEX_WEBGL_CASE/probe-source.txt"
/usr/bin/sw_vers > "$WEX_WEBGL_CASE/os.txt"
/usr/bin/xcodebuild -version > "$WEX_WEBGL_CASE/xcode.txt"
/usr/bin/xcrun --sdk macosx --show-sdk-version > "$WEX_WEBGL_CASE/sdk.txt"
/usr/bin/xcrun swiftc --version > "$WEX_WEBGL_CASE/swift.txt"
/usr/sbin/sysctl -n kern.bootsessionuuid > "$WEX_WEBGL_CASE/boot-session.local.txt"
/usr/sbin/sysctl -n kern.bootargs > "$WEX_WEBGL_CASE/boot-args.local.txt"
/usr/bin/kmutil showloaded > "$WEX_WEBGL_CASE/loaded-kexts.local.txt"
/usr/sbin/system_profiler SPDisplaysDataType -json > "$WEX_WEBGL_CASE/displays.local.json"

WEX_IDENTITY_STATUS=0
.venv/bin/python tools/e6_qualification.py collect \
  --expected-uuid "$WEX_EXPECTED_UUID" --arm "$WEX_E6_ARM" \
  --out "$WEX_WEBGL_CASE/identity" \
  > "$WEX_WEBGL_CASE/identity.stdout" \
  2> "$WEX_WEBGL_CASE/identity.stderr" || WEX_IDENTITY_STATUS=$?
printf '%s\n' "$WEX_IDENTITY_STATUS" > "$WEX_WEBGL_CASE/identity.exit"
if [ "$WEX_IDENTITY_STATUS" -ne 0 ]; then
  printf '%s\n' 'Identidade recusada; consultar identity.stdout, identity.stderr e identity.exit.' >&2
  exit "$WEX_IDENTITY_STATUS"
fi

.venv/bin/python - "$WEX_WEBGL_CASE" <<'PY'
import json
from pathlib import Path
import sys
import tempfile

from tools.ci import tahoe_graphics

output = Path(sys.argv[1]).resolve() / "graphics"
output.mkdir(exist_ok=False)
with tempfile.TemporaryDirectory(prefix="wex-acer-probes-") as directory:
    results = tahoe_graphics.collect(output, Path(directory))
report = {
    "scope": "Acer physical; bounded public graphics probes",
    "results": results,
    "physical_release_qualification": "not-established-by-this-probe",
}
text = json.dumps(report, indent=2) + "\n"
(output / "summary.json").write_text(text)
print(text, end="")
raise SystemExit(int(any(row["status"] != "pass" for row in results.values())))
PY
```

O coletor mantém compilação limitada a 90 segundos e execução de cada probe limitada a 120 segundos; o WKWebView tem ainda prazo interno de 25 segundos. A chamada direta a `collect` conserva todos os mesmos probes e critérios de CI, mas grava o alcance correto, **Acer físico**, em vez do rótulo fixo de VM do `main` de CI. A captura de identidade não solicita o benchmark E6 opcional. `identity.stdout`, `identity.stderr` e `identity.exit` preservam o diagnóstico e o retorno mesmo quando uma recusa de UUID ou flags ocorre antes da criação de `identity/report.json`. Qualquer retorno diferente de zero encerra o roteiro antes dos probes gráficos. Os arquivos `.local` e as saídas brutas de identidade ficam locais; antes de publicar evidência, remover identificadores pessoais e confirmar que cada receipt ainda corresponde ao braço documentado.

Interromper a sequência ao primeiro panic, congelamento ou corrupção visível; preservar o caso, horário e relatório correspondente. Um timeout, reboot, arquivo ausente ou coleta interrompida não é PASS. Um panic confirmado é uma falha física mesmo que o processo não tenha conseguido gravar o resumo. Não substituir a primeira falha por uma tentativa posterior bem-sucedida.

### Leitura dos resultados

| Resultado observado | Decisão sustentada |
|---|---|
| A1 e A2 passam; B1 falha, com identidades e condições conferidas | Sinal de regressão física associada à candidata; investigar antes da promoção. Uma execução por braço não mede a incidência. |
| A1/B1 falham da mesma maneira | Falha comum que exige diagnóstico; não aprova nenhum braço nem prova equivalência completa. |
| A1/B1/A2 passam | Aprova somente o clear/readback observado de Canvas 2D, WebGL1 e WebGL2 e os demais contratos limitados do coletor nesse conjunto de artifacts. |
| Ambos os braços da VM falham e os braços físicos passam | Sustenta o alcance de VM da falha retida, sem dispensar futuras observações do gate. |
| UUID, OS/build, Graphics/Compat, flags, perfil ou modo diferem; evidência falta | Comparação inconclusiva; corrigir a identificação ou repetir a condição, preservando a tentativa original. |

O probe WebGL usa uma imagem 8×8, clear com scissor e dois pixels de referência. Não é suíte de conformidade, teste de shaders/texturas complexas, estabilidade prolongada, Sleep/Wake, scanout do painel, streaming, DRM ou sessão completa do Safari. Uma observação do Safari deve ser registrada separadamente, com versão e mesma condição A/B; um PASS do WKWebView não a substitui. O roteiro também não substitui a qualificação E6 de gradientes, gamma e modeset nem os demais gates da integração.
