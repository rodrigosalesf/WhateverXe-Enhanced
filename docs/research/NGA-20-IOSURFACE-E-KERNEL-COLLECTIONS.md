# NGA-20 — IOSurface e inventário de Kernel Collections

## Origem e alvo

A base é a tag Acer 1, `b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`. Ela inclui
`c6a947fe7a203683ed87cc0d86246d526f9725dd` de `codex/next-release` e mais
205 commits. A revisão atual de WhateverXe-Graphics consultada foi
`85767abfcebaa200b4fee22a1a198d08c9bdb1b0`. A sessão executou no Acer
A515-57, i5-12450H, Intel 8086:46A3, Tahoe 26.7.3 (25G342), Xcode 26.5,
WhateverXe 0.9.0 carregado, Compat 0.8.1 e Lilu 1.7.3.

## Integração em espaço de usuário

O conversor Planar709 passa a aceitar planos de NV12 e P010 diretamente por
`MTLDevice.makeTexture(descriptor:iosurface:plane:)`. O adaptador valida
geometria, tamanho do elemento, stride, identidade da alocação e seleção do
plano. Mantém o pixel buffer e as texturas vivos até a conclusão do
command buffer. A verificação da entrada usa o mesmo MSL 2.3 e a mesma
conversão BT.709 do caminho Core Video padrão. Os modos experimentais são explícitos e registram incompatibilidades
antes do encode. `--video709-direct-reuse` reaproveita views de uma mesma
alocação IOSurface. O cache LRU guarda até quatro alocações e 64 MiB por
conversor. Cada slot retém o pixel buffer apenas até a conclusão do comando. O ensaio sintético
preenche o destino antes de cada dispatch para detectar saída ausente.

Use a árvore da branch de desenvolvimento para compilar e testar no Acer.

```sh
xcrun swiftc -O tools/metal_probe.swift -o /tmp/metal_probe
bash tests/nga_planar_direct.sh /tmp/metal_probe <registry-id> <h264.mp4> <hevc-main10.mp4>
```

Os clipes devem ser BT.709 limitado, progressivos, com 24 ou mais quadros.
Os testes com clipes gerados localmente usaram 1920×1080, 30 fps, sem B-frames.
Para cada clipe e caminho, 24 quadros completaram decode de hardware segundo
VideoToolbox, conversão Metal e verificação de 5.832 canais RGB amostrados
(nove por nove posições, três canais por quadro). O sistema informou decode
por hardware sem fornecer o ID de registro do decodificador. A GPU do
consumidor Metal foi selecionada pelo ID de registro e vinculada ao PCI 46A3.
A validação lê o resultado para conferência, fora do WindowServer. Todos
os ensaios com vídeo checado tiveram erro RGB amostrado zero. O cache fez
21/24 acertos no H.264 e 20/24 no HEVC Main10 a 1080p. Em HEVC Main10 4K,
com quatro superfícies circulando e cerca de 24,9 MB por alocação, o cache
reteve duas e registrou 24 misses. Os 24 quadros também passaram na
verificação RGB. A classificação é N5 para a integração neste conversor.

## Comparação física

Medianas de três execuções por modo e codec, 180 quadros em 1080p, depth 3,
com ordem rotacionada e a suíte de CPU em andamento. Tempo no host é a
duração acumulada de preparação e submissão Metal por quadro. A vazão
inclui demux, decode e conversão. A coleta temporizada dispensa verificação
de pixels, realizada em execuções separadas.

| Codec | Importação | Tempo no host por quadro, ms | Quadros convertidos/s |
| --- | --- | ---: | ---: |
| H.264 | Core Video | 0,486 | 256,1 |
| H.264 | Direta | 1,266 | 218,4 |
| H.264 | Direta com cache | 0,381 | 254,3 |
| HEVC Main10 | Core Video | 0,517 | 209,0 |
| HEVC Main10 | Direta | 1,489 | 193,3 |
| HEVC Main10 | Direta com cache | 0,472 | 205,3 |

A reutilização reduziu em aproximadamente 22% (H.264) e 9% (HEVC) o
tempo observado nessa etapa no host frente ao Core Video. A vazão total
ficou ligeiramente abaixo do controle nos dois clipes. Trata-se de
uma medição local curta. Energia, residência, latência de apresentação,
estabilidade prolongada e benefícios para o WindowServer permanecem sem
qualificação. A coleta de package power exigiu privilégio de administrador
indisponível na sessão.

Código publicado nos commits `b03d5c9` e `a8336ad` da
[branch NGA-20](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga20-next-generation-graphics).
Contrato público da importação em [Metal](https://developer.apple.com/documentation/metal/mtldevice/maketexture(descriptor:iosurface:plane:)).

## Kernel Collections locais

`tools/kc_inventory.py` lê a coleção por mmap somente leitura. Valida
`LC_FILESET_ENTRY`, cabeçalhos, segmentos, seções, intervalos de relocação,
symtab e extents de chained fixups. Emite offsets, tamanhos, hashes de
`__text` e buscas exatas opcionais em nlist, sem materializar executáveis.

```sh
python3 tools/kc_inventory.py /System/Library/KernelCollections/SystemKernelExtensions.kc \
  --entry com.apple.driver.AppleIntelICLGraphics \
  --entry com.apple.driver.AppleIntelKBLGraphics \
  --entry com.apple.iokit.IOAcceleratorFamily2 \
  --entry com.apple.iokit.IOGPUFamily --symbol _kmod_info
```

A Boot KC apresentou 204 membros e a System KC 172, ambas x86_64. O
`otool -l` confirmou os offsets destes quatro membros da System KC. A busca
retornou uma definição em seção de `_kmod_info` por membro. Os valores
são do arquivo e não representam endereços carregados.

| Componente | Offset no arquivo | Bytes em `__text` | Entradas symtab |
| --- | ---: | ---: | ---: |
| AppleIntelICLGraphics | 336052224 | 540126 | 5440 |
| AppleIntelKBLGraphics | 340492288 | 551926 | 5232 |
| IOAcceleratorFamily2 | 347492352 | 357536 | 4707 |
| IOGPUFamily | 348721152 | 216846 | 3731 |

N4 para a ferramenta na coleção real. N2 para a evidência binária.
Fixups e relocações foram localizados por intervalo. A resolução de fixups,
reconstrução de vtables, validação de assinaturas privadas e integração de
um novo resolvedor no kernel permanecem pendentes.

## Regressão e build

A build RELEASE da base Acer 1 produziu WhateverXe 0.9.0 e Compat 0.8.1.
Os plists e o verificador de compatibilidade passaram. A alteração NGA-20
fica no probe e no inventário. EFI, kexts carregadas e boot permaneceram
intocados.

A NGA-18 informa os nomes dos testes que falharam no resumo dos jobs,
incluindo `plist_safe` e muitos replays nativos. O workflow baixava os três
doadores do Graphics e executava o Python do runner sem instalar as
dependências de diagnóstico. Os artefatos recuperados da NGA-18 contêm o resumo, sem logs individuais
para atribuir cada falha. Nesta sessão, Python 3.12 recusou 295 jobs antes do
teste por ausência de `waitid/WNOWAIT` em macOS. Com Python 3.16, 288
passaram e sete apontaram dependências. Seis passaram após instalar
`defusedxml` 0.7.1 no próprio venv do executor, cujo ambiente limpo não
herda `PYTHONPATH`. `tgl_vdenc` passou com o SDK e os headers de Lilu no
worktree, incluindo a etapa ASan/UBSan. Isso fecha 295 verificações padrão
em execuções complementares e mantém os logs individuais. A execução
padrão marcou 91 modos opcionais omitidos.

O teste novo do inventário passou. Passaram também os replays
`tgl_heap_depth_native`, `tgl_blit_copy_native`, `tgl_push_wait_native` e
`tgl_h264_surface_pitch` com o acelerador Tahoe do sistema e o VA da
revisão Graphics fixada. A build RELEASE local passou em
`tgl_combo_aux_firmware_native` e `dp_channel_equalization_native`.
`display13_scanout_native` recusou os doadores públicos 0.4.6 antes do
replay, pois exige outros dois hashes. O layout do adaptador Display13
foi compilado e o indicador da variante Alt verificado separadamente.
Essa recusa e as outras omissões continuam visíveis nos logs.
