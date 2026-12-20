# Qualificação de render ICB para ICL → Gen12

A entrada padrão exige a classe Metal da GPU vindo do driver Ice Lake e a imagem
do front ICL de NootedYellow carregada no processo. A seleção usa o ID de registro
informado. O ensaio passa somente depois de verificar o conteúdo produzido por um
`MTLIndirectCommandBuffer` e uma PSO compatível.

A mesma lista de dois comandos passa por quatro submissões em duas filas. São
verificados os dois slots, a execução de um intervalo parcial, o reset do segundo
slot e a regravação com uma cor diferente. Cada submissão usa um novo alvo privado
RGBA8, seguido de cópia para leitura na CPU e comparação de cada pixel. A
qualificação completa verifica 1.024 pixels.

```sh
./build.sh /tmp/wex-icl-render
/tmp/wex-icl-render/wex_icl_render 0x1000005fe /tmp/wex-icl-render/Render.metallib
```

O ID acima corresponde à GPU ativa do Acer no ensaio de referência. Consulte o
ID do dispositivo Metal no ambiente do candidato antes de iniciar. A saída 77
indica que o runtime ICL traduzido está ausente do processo. A opção
`--diagnose` testa separadamente a PSO com `supportIndirectCommandBuffers` ativo
e a criação do ICB no runtime selecionado. A execução e o reset exigem uma PSO
compatível e um ICB real com a capacidade e o dispositivo solicitados. A opção `--control` verifica o mesmo shader e readback por render
direto em uma execução independente. O teste não instala bundles nem modifica o
boot. [Codificação de ICB no Metal](https://developer.apple.com/documentation/metal/encoding-indirect-command-buffers-on-the-cpu)

## Candidate campaign

Use the same selected registry ID for the render, compute and archive tests.
The campaign stops on failed ICL admission. A positive archive campaign writes,
closes and reopens the native archive in separate processes. It reports the
serialized architecture after readback so the slice label is visible.

```sh
bash tools/physical/nga236_build.sh /tmp/wex-prometheus-native
tools/physical/nga237-icl-render/verify-candidate.sh /tmp/wex-icl-render /tmp/wex-prometheus-native 0xREGISTRY /tmp/wex-icl-evidence
```

## Contratos de render TGL e referência Ice Lake

```sh
python3 tools/physical/nga237-icl-render/compare_compiler.py /tmp/wex-render-icl --metadata-trial
python3 tools/physical/nga237-icl-render/tgl_slot_layout.py /path/to/captured-backing \
  --driver-uuid 2B849E57-AC6A-3216-A67B-38E080603585 --slot 1
```

O primeiro comando compara objetos de vértice e fragmento gerados pelo Xcode
para Ice Lake. Ele confere o AIRP de cada variante. No ensaio de metadados,
mantém a flag ICB ativa e registra também a variação entre repetições do
mesmo valor de `EnableICBIndirection`.

O segundo comando lê uma captura da alocação completa e usa o UUID fornecido
pelo coletor. Ele calcula os três intervalos usados pelo reset de CPU para
cada slot do TGL revisado. A validação cobre os limites do backing e a
sobreposição desses intervalos. Um header aprovado pelo inspetor ainda
precisa ser qualificado pelo encoder, pela residência e pela execução.
