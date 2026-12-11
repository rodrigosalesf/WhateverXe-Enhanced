# IntelMediaBridge

Componentes de mídia Intel para uma integração DriverKit independente no
**macOS Tahoe Intel, x86_64**, especializada inicialmente na **Xe-LP Alder Lake-P,
PCI 8086:46A3**.

**Fase III: DarwinMediaKPI integrado à produção, cabeçalhos comprimidos VP9 e
preparação temporal de vídeo AV1 implementados. Nenhuma decodificação física
VP9/AV1 qualificada.** O cliente autorizado transfere frames completos à dext,
prepara estado transacional e consulta requisitos selecionados de recursos iHD.
O KPI gerencia alocações CPU reais, quotas e validação compartilhada de layouts
lineares. A execução GPU própria iHD/MOS continua bloqueada pela ausência de uma
interface autorizada com o proprietário gráfico.

O backend NativeVideoToolbox da Fase II permanece como executor condicional
separado para o suporte nativo VP9 P0 já existente. Ele não acrescenta VP9 quando
o decoder instalado recusa o codec; sua saída não qualifica execução iHD.
Não há fallback para CPU. Veja o [contrato KPI](Documentation/DARWIN-MEDIA-KPI.md)
e a [análise cooperativa](Documentation/COOPERATIVE-BACKEND.md).

## Componentes implementados

| Componente | Comportamento implementado | Limite |
| --- | --- | --- |
| DarwinMediaKPI | Alocação/ciclo de vida CPU, quotas atômicas, aritmética e layouts verificados, tamanhos selecionados Gen12 VP9/AV1 e estado explícito do proprietário ausente | Sem alocação/import GPU, VM, submissão, fence ou reset |
| IntelMediaCore | Estado VP9 P0/P2 e atualizações dos cabeçalhos comprimidos; AV1 still/vídeo com referências sintáticas, IDs/order hints, dependências CDF e reutilização de grain | Não decodifica tiles, não mantém feedback de entropia inter ou referências com pixels e não sintetiza grain; global motion AV1 não identidade é recusado |
| IntelMediaHAL | Transporte ABI 1 preservado, estado KPI, planos de recursos, preparação AV1 e consulta do contexto VP9 key antes dos tiles; NativeVideoToolbox P0 no macOS | Hardware-open da dext continua recusando submissão iHD; caminho nativo exige suporte real |
| IntelMediaBridge.dext | Serviço sem associação PCI; frames de 32 MiB por blocos de 2 KiB; quotas de 64 MiB/cliente e 128 MiB/processo | Não abre o dispositivo PCI e não declara execução dos motores de mídia |
| IntelMediaSurface | Layouts lineares NV12/P010; pool CoreVideo/IOSurface, limite de memória, retenção validada de buffers nativos concluídos, locks RAII e CRC32C | IOSurface não comprova tiling Intel, mapeamento GPU ou zero-copy |
| IntelMediaBench | Inspeção e preparação com estado de IVF VP9/AV1, comparação exata de frames e gerador de referência software independente | Não é reprodutor, decoder software nem medição física de desempenho |
| Host/cliente | Ativação/remoção por SystemExtensions e CLI com acesso restrito ao serviço | Exige assinatura e perfis legítimos da Apple; pacotes unsigned do CI não ativam |

IntelMediaExtension permanece **sem registro**. O backend consome um decoder
existente do sistema; não registra um codec novo nem declara integração em browsers.
O [estudo de integração nativa](Documentation/NATIVE-INTEGRATION.md) registra
MediaExtension, requisitos de sandbox e limites de adesão dos aplicativos.

## Compilação e testes

Os contratos portáveis exigem CMake 3.24+, compilador C++17 e Python 3.9+:

```sh
cmake -S IntelMediaBridge -B build/imb -DCMAKE_BUILD_TYPE=Debug
cmake --build build/imb --parallel
ctest --test-dir build/imb --output-on-failure
python3 IntelMediaBridge/Tools/check_licenses.py
```

No macOS Intel, CMake também compila o pool, o transporte IOKit e o backend
NativeVideoToolbox condicional.
Os testes nativos exercitam alocação e ciclo de vida das superfícies; a conexão
bem-sucedida com uma dext ativada ainda não foi testada. A dext usa SDK DriverKit
e projeto Xcode separados:

```sh
bash IntelMediaBridge/Tools/build_darwin.sh Debug build/darwin-Debug
bash IntelMediaBridge/Tools/build_darwin.sh Release build/darwin-Release
```

O CI fixa Xcode 26.3 em `macos-26-intel`, gera x86_64, executa testes nativos de
superfícies, análise de código e auditoria dos imports, e publica pacotes
DEBUG/RELEASE `SDK_ONLY`, com SHAs, manifestos e checksums.
Compilação e testes no runner não demonstram instalação nem decode no Acer.
O [relatório de qualidade](Documentation/QUALITY.md) registra os resultados de
builds Debug/Release, suítes nativas e análises por commit e execução de CI
exatos, com SDKs e limites de execução.
A Fase III tem **onze suítes portáveis aprovadas localmente com ASan/UBSan**, usando
`detect_leaks=0` pela limitação do executor. Não se declara aprovação local de
leak checking. A dext ativada, o pipeline real do cliente e a execução no Acer
continuam sem qualificação; a CI da Fase II não qualifica os novos fontes.

## Ferramentas de validação

```sh
build/imb/intelmedia-bench capabilities
build/imb/intelmedia-bench inspect amostra.ivf
build/imb/intelmedia-bench prepare amostra.ivf
build/imb/intelmedia-bench require-hardware vp9 10 3840 2160
build/imb/intelmedia-bench compare p010 3840 2160 referencia.raw candidato.raw
```

`capabilities` informa o **contrato compilado**, sem afirmar detecção da GPU.
`require-hardware` tenta conectar ao serviço autorizado no macOS e retorna
erro quando não pode fornecer aceleração. `inspect` examina enquadramento e
cabeçalhos. `compare` compara todos os bytes e a ordem de frames NV12/P010
sem padding; não identifica o motor que os produziu.

O aplicativo `IntelMediaBridgeClient.app`, assinado separadamente, pode portar
o entitlement restrito de cliente. Seu executável `intelmediabridgectl` oferece
`probe`, `kpi-status`, `hardware-open`, `inspect`, `vp9-probabilities`,
`prepare-vp9` / `prepare-av1` com estado e `decode-vp9` explícito para o primeiro
key frame P0 visível. A preparação recebe um pacote completo de frame por arquivo,
faz commit sintático e informa zero frames decodificados. AV1 consulta os tamanhos
de scratch selecionados sem alocar recursos GPU. Somente `decode-vp9`
solicita o backend público nativo, após preparação bem-sucedida na dext real.
Consulte [instalação e remoção](Documentation/INSTALLATION.md).

## Escopo do equipamento e da integração

Referência inicial: Acer Aspire 5 A515-57, Core i5-12450H, 20 GB de RAM,
macOS 26 Intel (build informada 25G342), painel 1080p e HDMI 1080p60.
São especificações de destino fornecidas para o desenvolvimento; não representam
uma nova coleta física. O display Full HD não limita inspeção de conteúdo 4K
nem futura validação da decodificação 4K.

Os fontes existentes de gráficos, H.264/HEVC, displays e áudio da WhateverXe
permanecem intactos. A Fase II começou na base de produção verificada
`ae26bc1aee3c27436d23c180840dbe2ce68c1e46`. A Fase III continua seu tip verificado
`e979495e7f0eefa0e46faab20f51b49d68e349b0` (CI histórica
[48720067578](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/48720067578)),
na branch `codex/intel-media-bridge-darwin-kpi`. A pesquisa anterior teve origem em
`835547e1ed352aefc2eb24a508c1a39a77d8d8ea`; as revisões posteriores AMA foram
auditadas, sem integração indiscriminada.
IntelMediaBridge não é dependência da kext estável.

## Documentação

- [Contratos DarwinMediaKPI em produção](Documentation/DARWIN-MEDIA-KPI.md)
- [Adaptação seletiva MOS/Gmm](Documentation/MOS-GMMLIB-INTEGRATION.md)
- [Cabeçalhos comprimidos VP9](Documentation/VP9-COMPRESSED-HEADERS.md) e [vídeo AV1](Documentation/AV1-VIDEO.md)
- [Estudo AMD VCN](Documentation/VCN-REFERENCE-STUDY.md), [comparação AMD/Intel](Documentation/AMD-INTEL-COMPARISON.md), [matriz Linux/FreeBSD/Darwin](Documentation/LINUX-DARWIN-COMPATIBILITY.md)
- [Integração nativa](Documentation/NATIVE-INTEGRATION.md) e [assinatura/distribuição](Documentation/SIGNING-DISTRIBUTION.md)
- [Alternativas cooperativas e backend nativo](Documentation/COOPERATIVE-BACKEND.md)
- [Arquitetura e contrato ausente](Documentation/ARCHITECTURE.md)
- [Capacidades por codec e evidências](Documentation/CAPABILITIES.md)
- [Limitações técnicas](Documentation/LIMITATIONS.md)
- [Estado de implementação e validação](Documentation/PROGRESS.md)
- [Qualidade de software e evidências exatas de CI](Documentation/QUALITY.md)
- [Acervo WhateverXe/AMA](Documentation/EXISTING-MEDIA.md)
- [Fontes Intel e licenças fixadas](Documentation/INTEL-SOURCE-MAP.md)
- [Contratos do Core](Documentation/CORE-CONTRACTS.md) e [superfícies](Documentation/SURFACES.md)
- [Validação física](Benchmarks/README.md)
- [Roadmap](ROADMAP.md), [avisos de terceiros](THIRD_PARTY_NOTICES.md), [licença](LICENSE)

Código original sob BSD-3-Clause, exceto arquivos explicitamente MIT.
Código Intel/WebM mantém seus avisos. Referências de pesquisa estão separadas
das dependências efetivamente compiladas.
