# XeMediaLab

Sonda de seleção e conformidade do VideoToolbox para macOS Intel. Execute
`./run.command FULL` no pacote pré-compilado. O laboratório usa apenas mídia
gerada para testes, escreve numa pasta nova na Mesa e preserva logs, status e
resultados parciais de cada processo. Para escolher outro diretório, defina
`XE_MEDIA_OUTPUT`. As ferramentas que executam no Acer vêm com o macOS.
`shasum -a 256 -c SHA256SUMS` verifica o pacote extraído.

`./run.command VP9` começa pelos perfis 0 e 2, incluindo o mesmo keyframe com
registro suplementar desligado e solicitado em processos distintos, depois dez
quadros em modos síncrono e assíncrono. O fluxo Profile 0 com alt-ref
é entregue agrupado e separado, com cargas codificadas equivalentes e
contagem de quadros ocultos. `APPLEGVA` e `VPX` fazem o recorte do Profile 0. `DISCOVERY` e `IOGVA` fazem apenas inventário. `FORMATS` compara
MP4, WebM, Matroska e IVF, registrando rejeições do contêiner à parte da criação
da sessão. `H264`, `HEVC`, `AV1` e `VP8` focam um codec.
`VIDEOTOOLBOX`, `HARDWARE` e `CONFORMANCE` incluem controles positivos.

Um resultado de hardware exige o modo obrigatório, a propriedade de hardware
na sessão e a comparação dos três planos. O relatório registra separadamente o
ID de GPU informado e a presença de IOSurface. Correlacione o quadro correto com
o Acer e os registros do driver antes de atribuí-lo a um motor VDBOX.

## Reprodução do build

No Linux, gere o corpus com `python3 fixtures.py fixtures`. O FFmpeg precisa
dos encoders libvpx, libaom, libx264 e libx265 e do decoder libdav1d. Cada
remux é validado por SHA-256 dos pacotes. O manifesto preserva a ordem e as
marcas de keyframe. `*.packets` contém a concatenação das cargas IVF para
inspeção elementar. O probe recebe unidades completas via IVF ou AVFoundation.

No macOS Intel, execute `./build.sh /caminho/XeMediaLab RELEASE` a partir desta
pasta, depois copie `fixtures/` para dentro de `XeMediaLab/`. Também há a
configuração `DEBUG`. Os artefatos têm assinatura ad hoc, UUID e origem Git. O
probe usa as APIs do SDK e funciona por processo, sem instalar uma extensão.

O controle opcional Linux executa
`python3 intel_vaapi.py /dev/dri/renderD128 fixtures saída --codec vp9`.
Ele exige o nó do PCI `8086:46a3`, i915 ou xe e o driver iHD. O grafo exige
quadros do tipo VAAPI para que `hwdownload` produza dados. A comparação
completa dos planos é feita depois da transferência; os resultados pertencem
à pilha Linux da máquina medida.
