# RC1 — correções da revisão final

## Revisões de referência

A [revisão CodeRabbit 6345160526](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#pullrequestreview-6345160526) avaliou a integração entre a CI829 e `46a3dd929e02a2b98e6b84e18318400933377cf7`. Os achados foram conferidos contra `dc5825b6af74cbba98bd9956e4feedb929987208`, que ainda tinha a mesma produção gráfica. O [comentário complementar](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#issuecomment-7724920663) contém os nove achados que excederam o resumo da revisão.

A CI844, no segundo SHA, aprovou CPU, DEBUG/RELEASE, os 13 replays nativos de display, o replay de multimídia e a auditoria dos pacotes. Essa execução confirma a correção da sobrecarga de string ausente nas fixtures AUX/equalização; não inclui as correções funcionais abaixo. A revisão posterior deve ter sua própria qualificação integral, vinculada ao SHA dos artefatos no PR #98.

## Defeitos funcionais confirmados e corrigidos

| Defeito introduzido pela integração | Correção e limites preservados |
| --- | --- |
| Encerramento de DP Alt herdado após perda de energia, sem restauração por ausência de HPD, marcava perda definitiva de ownership e retinha o modo/leases. | O estado pendente e ainda não readquirido permite descartar uma reivindicação comprovadamente ausente. Identidade, energia, quiescência, reset nativo e readback continuam obrigatórios. Um bit de ownership reaparecido é preservado, inclusive durante reset e retorno do AUX; uma perda real previamente registrada continua bloqueante. |
| Falha do hook de abertura do painel não impedia sua admissão; os pontos de chamada já redirecionados podiam alterar a contagem nativa após instalação parcial. | Uma capacidade explícita só fica pronta após todas as chamadas e o hook com delegate original. Falha mantém as saídas externas e faz os pontos redirecionados devolverem a contagem nativa, sem consultar a política de reutilização. O painel que já dirige o boot não é removido. |

As reproduções executaram a versão anterior e falharam nos efeitos esperados. A revisão independente também encontrou um caso que a primeira proposta de teardown não protegia: um bit de ownership reaparecido poderia ser apagado. Essa proposta foi descartada; a versão restrita exige ausência e conserva o bit em cinco janelas de mudança. Os testes permanecem na suíte, sem remoção de cenários válidos ou redução de assertions.

## Complemento sobre o avanço concorrente `ce93817`

A consolidação verificou o novo commit antes de publicar alterações. Foram
preservados o teardown TC, seus cinco pontos de reaparecimento de ownership,
o retry de aquisição incompleta, as melhorias de gamma/RGB8/watermark/AUX e as
correções de identidade e plataforma das fixtures. Não se substitui a ausência
comprovada do bit por uma exigência de perda sticky: uma aquisição incompleta
pode precisar repetir a restauração, mantendo os guards remotos.

Uma revisão técnica independente reproduziu dois casos ainda descobertos na
instalação do painel: um prefixo de três bytes em qualquer uma das chamadas
pode produzir um destino diferente tanto do nativo quanto do wrapper; uma rota
de lid que falha após alterar o prólogo pode deixar o probe nativo inválido.
O fallback de contagem só protege uma chamada integralmente redirecionada.

O complemento torna as duas chamadas e a rota de lid uma única capacidade
opcional. Uma falha restaura os bytes originais das chamadas reconhecidas como
próprias, em ordem inversa e com no máximo duas tentativas por site. Bytes
estrangeiros são preservados. Se a restauração não puder ser comprovada, ou a
falha de lid tiver alterado sua entrada, `display13SharedModePatchFaulted`
retira a capacidade compartilhada e impede startup/reinstalação pelo caminho
normal. O controle positivo mantém a abertura do painel e o boot eDP existente.

As reproduções, os controles independentes de startup e a identificação dos
arquivos revisados acompanham o pacote de evidências da entrega. Os novos modos
obrigatórios exercitam o produtor real e a transação em normal/`NDEBUG`; resultados
GCC/UBSan locais são suplementares. Os resultados oficiais desta fonte devem ser
consultados na matriz e no PR, sem reutilizar a aprovação CI844 para outro SHA.

## Readback após liberação de TC

A [revisão CodeRabbit 6345868761](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98#pullrequestreview-6345868761)
apontou uma falha de recuperação após o próprio clear de ownership. A reprodução
independente em `9d1713246b1862a76c06913cff7c91efbf34d85d` percorreu o wrapper,
o observador de leitura e a quiescência de produção nos quatro DDIs. Uma leitura
indisponível após o clear deixava `active` retido; o próximo teardown marcava
perda definitiva do proprietário. Se outro claim aparecesse antes do retry,
o estado antigo ainda podia autorizar um segundo clear.

A correção registra `releasePending` antes da escrita e encerra o testemunho
ativo nesse ponto. O retry só conclui se o claim estiver ausente, com identidade,
energia e quiescência ainda válidas. Um bit reaparecido é preservado; aquisição,
AUX e callbacks tardios não usam esse bit como autorização. A identidade e a
lease de acesso ficam retidas até a confirmação, sem transformar a liberação
intencional em perda real. Falhas anteriores ao clear continuam bloqueantes.
O contrato de restauração incompleta após perda de energia permanece intacto.

Os controles diretos exercitam leitura final inválida, reaparecimento de claim
e escrita não aceita nos quatro canais. O replay do caller real conserva os
negativos existentes e verifica liberação das leases e da referência do objeto.
Essa alteração funcional exige novos artefatos: os resultados CI843/844 e os
da candidata anterior permanecem históricos, sem transferir aprovação de SHA.

O outro apontamento TC dessa revisão, sobre timeout na adoção inicial, foi
avaliado pelo caller completo, não apenas pelo core `Mode`. Nos quatro DDIs,
o timeout de 500 ms mantém a recusa de startup e chama `abandonAltBoot`, que
devolve as leases extras e a referência do objeto antes da transferência.
O claim e as referências de energia originais do firmware são preservados.
Não se corroborou o vazamento nesse percurso; portanto ele não recebeu uma
alteração especulativa. A evidência registra o limite do caminho exercitado,
sem classificar qualquer timeout possível como inofensivo.

## Correções das fixtures e da cobertura

- O frontend de treinamento usa `Display13TC::Mode` real em lugar de uma estrutura parcial de dois campos. A inclusão do estado de liberação no consumidor expôs essa incompatibilidade de compilação da fixture. Os casos anteriores permanecem; 48 combinações TC verificam que a liberação pendente preserva clock/deferred/fault, seguidas pelo controle positivo. O mutante que remove somente essa recusa compila e falha na assertion de comportamento. Nenhum código de produção é alterado por esse complemento.
- O adaptador de scanout aceita os casos compartilhados da CI829 sem referenciar membros Alt inexistentes. Solicitações Alt incompatíveis falham explicitamente; `--shared-only` identifica a comparação limitada. A CI compila ambos os adaptadores com o SDK real. O replay completo continua bloqueado pelos donors originais indisponíveis.
- Os replays nativos declaram plataforma e arquitetura necessárias. O scanout não pode omitir verificações nem a instalação de patches por causa de `-O` ou `PYTHONOPTIMIZE`. O contrato CPU do patch continua importável e executável com otimização.
- O teste de gamma verifica proprietário e registrador de índice, dados e endpoints, incluindo acesso estrangeiro e outro pipe. A alteração proposital do proprietário, que sobrevivia antes, passa a ser detectada.
- RGB8 percorre o wrapper real de modoset e seu consumidor de precisão. As decisões parcial/completa, dither vivo, clock e escritas são observados; raster alterado continua exigindo modeset completo.
- Watermark usa o binding de produção, identidades distintas e valores esperados independentes. As 27 transições existentes são preservadas; 24 recusas de associação cobrem oito classes nos três pipes.
- O modelo do caller Alt propaga erro de modo antes do buffer lógico, inclusive sem marcador de rejeição. O caso de pipe ocupado conserva explicitamente owners e referências de ambas as leases.
- O teste de boot exige uma injeção AUX antes da devolução do PHY; a restauração retida preserva os dois pedidos de boot. Protocolo TC e preparação adiada têm expectativas independentes da implementação.
- Todas as execuções positivas de equalização verificam a instalação da correção. VDEnc verifica formato e largura no buffer efetivamente submetido e usa I slice explícito na fixture geométrica.
- VDEnc e IRQ utilizam os mesmos bytes que passaram pela verificação de identidade. O teste `tgl_no_edp` distingue seu marcador semântico de erros de compilação/sanitizer, sem depender da mensagem da libc.

Os resultados GCC/UBSan ou ASan suplementares no ambiente Linux não substituem os modos oficiais Clang/macOS, nem significam execução física. Os relatórios consolidados preservam as falhas anteriores, as detecções de mutantes e as limitações de cada execução.

## Documentação e auditoria

Foram corrigidos links de evidências da CI829, nomes dos arquivos da auditoria, interpretação de `patch_path` como saída intermediária não distribuída, nome do manifesto de checksums, link único das regras de testes, descrição audit-only de push-wait e a divergência de tradução entre resume e reconexão. Observações históricas GCC sem SHA deixam de aparecer como qualificação da candidata. As 141 classificações upstream, seus hashes e justificativas permanecem preservados.

A migração detalhada fica no [procedimento de instalação e rollback](INSTALL-ROLLBACK.md), mantendo as duas versões do README sincronizadas. As sugestões editoriais para retirar a auditoria, a matriz Acer e os limites de validação não foram aplicadas: esses documentos são parte explícita da entrega solicitada. Nenhum finding funcional foi encerrado apenas por preferência editorial.

Metal 3/4, MPS, Vulkan, MoltenVK e multimídia avançada permanecem como pesquisa futura isolada, conforme o [roadmap do PR #97](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/97). Esta revisão não introduz essas experiências na RC1.

## Estado de qualificação

A matriz definitiva, os links das execuções e os ZIPs/SHA-256 pertencem ao [PR #98](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/98) e ao relatório da entrega, vinculados ao commit efetivamente compilado. DeepSource global, Clang e a limitação WebGL da VM mantêm classificações próprias; sucesso de uma suíte não encerra outro gate. A validação física do Acer continua pendente e a candidata não é promovida automaticamente a estável.
