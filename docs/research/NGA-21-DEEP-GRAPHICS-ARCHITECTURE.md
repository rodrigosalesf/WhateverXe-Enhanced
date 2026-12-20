# NGA-21 — integração de contratos gráficos e cache 4K

## Proveniência e escopo

A branch NGA-21 parte da NGA-20 em `a8336ad84e051831ab0078111b23d91f4553a393`.
O equipamento de teste foi o Acer Aspire 5 A515-57, Core i5-12450H,
Intel Xe-LP 8086:46A3, Tahoe 26.7.3 (25G342). Os ensaios físicos de Metal
usaram a pilha WhateverXe 0.9.0, Lilu 1.7.3 e Compat 0.8.1 já carregada.
O candidato RELEASE foi compilado localmente e preparado em uma EFI
separada para o primeiro boot experimental.

## Resolvedor vivo no WhateverXe

Os commits `3094afa`, `3d8a1cb`, `f5b5330` e `a0a0380` integram
`HostGraphicsABI::Image` no callback real de kexts de `XeHost`. O
callback de Lilu fornece identidade e faixa do componente carregado.
O resolver obtém os símbolos vivos, valida os limites por diferença
de endereços e lê os bytes com `ml_nofault_copy`. Um prefixo parcialmente
copiado só participa até o último byte confirmado. Um getter de IOSurface
precisa conter o corpo esperado, inclusive o retorno. Os contratos para
framebuffer e acelerador continuam independentes. Os recibos
`WEXHostSurfaceResolution` e `WEXHostSleepResolution` registram a fase
atingida e a admissão.

Para IOAcceleratorFamily2, a análise usa os snapshots de
`system_will_sleep(int, bool)` e `display_mode_will_change(unsigned)`.
A instalação exige os dois usos nativos do mesmo
`IOAccelDisplayMachine::getFramebufferCount() const`, a identidade dos
operandos de entrada, o campo de profundidade e o trecho original lido
novamente antes da escrita. O getter comprovado no Tahoe usa o valor
unsigned em `this + 0x108`. A rota usa essa leitura direta quando a folha
completa corresponde. Um getter legível de outra forma pode conservar a
chamada nativa quando o consumidor comprova sua identidade. Falhas antes
da instalação deixam a sequência nativa. O handler de notificação também
exige janela legível na imagem proprietária antes de chamar o roteamento
Lilu. Se o patch de suspensão falhar, o handler instalado delega diretamente
à função nativa. Falhas de readback tentam restaurar apenas substituições
reconhecidas como próprias.

O replay do callback de produção cobriu um getter compatível em prefixo
curto, um getter truncado antes do retorno, leitura ausente do contador,
callees distintos, as duas variantes aceitas de contador e readback de
patch ausente. O caso de prefixo curto válido reproduziu uma rejeição no
candidato intermediário e passou após a correção. A revisão independente
também reproduziu a admissão indevida de um contador cujo código não
podia ser lido. Os instaladores existentes de IOSurface passaram os
testes de mutação normal e NDEBUG.

A integração é N4 no replay controlado e N3 no candidato de kernel
compilado. A build experimental corresponde a `a0a0380`, com UUID
`AA599CA6-EA36-3F15-BBA5-CFDBD51F07EF` e SHA-256 do executável
`844b98d9c8b0e4709e50f605dc5aedb3177f0395d50fbfbc4fd2be713f0d309b`. A execução física desta build
depende de boot pelo caminho experimental. O resolvedor cobre estes
contratos de host. Interfaces privadas adicionais de IOGPU e novas
capabilities continuam em investigação.

## Kernel Collections

A ferramenta mapeia valores nlist para seções e offsets no arquivo.
O parser valida os limites e segmentação dos encadeamentos e suporta os
formatos 8 e 11. A coleção local usa o formato x86_64 11 nos dois
membros examinados. O nível da própria coleção é explícito. Alvos de
outras coleções mantêm nível e offset codificados. A visão de vtable
inspeciona apenas o prefixo limitado pela seção e pela próxima definição.

| System KC, nível 1 | Fixups de membro | Evidência |
| --- | ---: | --- |
| IOAcceleratorFamily2 | 10975 | 22 slots encadeados do prefixo de `IOAccelDisplayMachine` |
| IOGPUFamily | 5955 | localização dos encadeamentos, sem contrato callable novo |

Na System KC, `getFramebufferCount` mapeou para o offset 347549326 em
`__text`. O getter de matriz do IOSurface mapeou para 44634606 na Boot
KC e corroborou o acesso ao attachment `0x178` e ao byte `0x6e`.
O membro IOSurface não tem comando de fixups próprio. A análise das páginas
selecionadas do encadeamento raiz da Boot KC, nível 0, obteve 22 slots
fixados no prefixo de `__ZTV9IOSurface`. O parser trata em complemento
de dois os deslocamentos relativos negativos de segmentos como `__HIB`
e restringe a travessia da raiz às regiões e páginas relevantes para os
símbolos solicitados. `llvm-objdump` e `otool` confirmaram o cabeçalho e a
posição dos fixups da coleção raiz, uma verificação independente dos
metadados do envelope. N4 para a ferramenta e N2 para o contrato binário
extraído por símbolo.

## Cache 4K e execução física

O cache mantém até quatro alocações e testa orçamentos explícitos de
32, 64, 96 e 128 MiB. O modo adaptativo começa em 64 MiB e aumenta o
limite após um miss de uma alocação recentemente expulsa. O teto do
adaptativo é 96 MiB. A política não inscreve novos buffers do
decodificador, retendo apenas as superfícies e as views em cache. Todas as
variantes converteram e passaram no teste RGB de 24 quadros Main10 a 4K.
32 e 64 MiB tiveram zero acertos. 96 e 128 MiB tiveram 20/24 acertos
e o adaptativo teve 18/24 acertos. Os quatro buffers somaram
99.567.616 bytes de backing. Também passaram os controles H.264 e
HEVC Main10 em 1080p.

Em quatro rodadas por modo, 120 quadros, depth 3, clipe HEVC Main10 4K
sintético a 24 fps e ordens rotacionadas. A máquina estava na tomada,
carregando, sem alerta térmico registrado no início ou fim.

| Modo | FPS mediano | Intervalo de FPS | Preparação/submissão Metal, ms por quadro |
| --- | ---: | ---: | ---: |
| Core Video | 137,61 | 129,83–144,51 | 0,441 |
| 64 MiB | 128,57 | 106,04–141,21 | 1,273 |
| 96 MiB | 146,08 | 135,07–146,80 | 0,376 |
| Adaptativo | 130,37 | 115,81–141,38 | 0,518 |

O fixo de 96 MiB teve mediana de vazão 6,2% acima do Core Video nesse
clipe. Os intervalos observados se sobrepõem. O adaptativo teve 114/120
acertos em cada rodada e a vazão mediana ficou abaixo do controle.
A seleção padrão continua sendo Core Video. A medição é uma comparação
curta de um único clipe, com integração física N5 no probe.

Os controles físicos do stack instalado verificaram execução e resultado
de heaps de buffer e textura, eventos, fence, shared event e dispatch
indireto por buffer de argumentos. ICB de render e de compute pararam
na compilação com estados fragment e compute não aceitos pelo compilador.
O compilador rejeitou archives com MTLBinaryArchiveDomain 4, por ausência
de arquitetura-alvo no driver legado. A serialização e a reutilização em
processos distintos ficaram bloqueadas antes da gravação. O probe de
janela submeteu 90 comandos e obteve 88 recibos de apresentação.
Intervalos P50/P95/P99 foram 16,67/33,35/99,98 ms, sob carga concorrente da
suíte local. Trata-se de uma observação da instalação atual, sem
comparação entre kexts ou atribuição ao WindowServer.

## Regressão e revisão

A suíte padrão registrou 296 aprovações, zero falhas e 91 modos
opcionais omitidos. Depois do bloqueio encontrado na revisão final,
cinco modos focados passaram com a correção já aplicada, incluindo o
callback host, os instaladores IOSurface, a recuperação de console e
o parser. A revisão independente reproduziu o caso de notificação
fora da imagem e confirmou a delegação nativa após falha da rota.
Com os bytes originais de IOGraphicsFamily e IOAcceleratorFamily2
das coleções locais e o HDE da versão de Lilu fixada, passou o replay
dos operandos, duas chamadas ao contador, relocação e rejeição de ABI.
Ele identificou o registrador de dono RBX e o flag R14.

Passaram também os replays com doadores fixados de `tgl_heap_depth_native`,
`tgl_blit_copy_native`, `tgl_push_wait_native` e `tgl_h264_surface_pitch`.
Os fixtures de verificação de CPU usaram ASan e UBSan segundo o modo do
repo. O Clang Static Analyzer terminou sem diagnósticos no primeiro
candidato de host. O replay de scanout com hashes privados continua
uma dependência distinta e permanece fora desta cobertura.

## Build, recuperação e energia

A build RELEASE passa na verificação de Compat e tem manifesto e
hashes. A EFI de teste é um clone da árvore EFI local, com apenas o
executável WhateverXe e o config da cópia experimental alterados.
O SHA-256 de OpenCore coincide com a distribuição X64 1.0.8.
O ocvalidate desse release rejeitou uma entrada SystemAudioVolume
do template que tinha dois bytes ASCII. A entrada inválida de Add
foi retirada exclusivamente do clone experimental, que passou na
validação. A pasta de rollback é uma cópia verificada do template local.
A ESP interna permaneceu desmontada e seu conteúdo não foi usado como
fonte. O primeiro boot deve usar mídia externa, com o caminho de boot
interno disponível para retorno. O arquivo EFI contém a configuração
local e permanece privado.

A coleta de package power requer autenticação administrativa.
`tools/physical/nga21_power.sh` concentra essa autorização e registra
idle, H.264, HEVC 4K com controle e cache adaptativo, carga Metal,
condições e dispersão. A sessão não produziu medição comparável em watts.
WindowServer comparativo, repouso e retorno e estabilidade prolongada
dependem da execução do candidato no Acer.

[Código NGA-21](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga21-deep-graphics-architecture)
· [Lilu 1.7.2](https://github.com/acidanthera/Lilu/blob/1.7.2/Lilu/Headers/kern_patcher.hpp)
· [Formato de chained fixups](https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/fixup-chains.h)
· [OpenCore 1.0.8](https://github.com/acidanthera/OpenCorePkg/blob/1.0.8/Docs/Configuration.tex)
