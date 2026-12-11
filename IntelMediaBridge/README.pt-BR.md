# IntelMediaBridge

Componentes de mídia Intel para uma integração DriverKit independente no
**macOS Tahoe Intel, x86_64**, especializada inicialmente na **Xe-LP Alder Lake-P,
PCI 8086:46A3**.

**Estado atual: componentes de software implementados; backend de decodificação
por hardware bloqueado. Esta versão não habilita aceleração VP9 ou AV1.**
O projeto DriverKit executa inspeção limitada de mídia, geração de contextos de
probabilidades do iHD e gerenciamento isolado de sessões. Falta a conexão
cooperativa com o proprietário da GPU. Requisições de hardware obrigatório
falham explicitamente; o produto não contém decoder software nem fallback para CPU.

## Componentes implementados

| Componente | Comportamento implementado | Limite |
| --- | --- | --- |
| IntelMediaCore | Inicialização e reset parcial de probabilidades VP9 portados do iHD; inspeção de superframes/prefixos VP9; inspeção de OBUs/sequências AV1 | Não é parser completo nem decoder; não submete comandos |
| IntelMediaHAL | ABI 1, validação exata de registros, sessões/quotas por cliente, handles com geração, epochs de flush, erros explícitos e transporte IOKit com RAII | Recusa sessões de hardware sem adaptador do proprietário da GPU |
| IntelMediaBridge.dext | Serviço DriverKit sem associação PCI, mensagens limitadas, isolamento por conexão, encerramento seguro e projeto Xcode x86_64 | Não abre o dispositivo PCI e não declara execução dos motores de mídia |
| IntelMediaSurface | Layouts lineares NV12/P010; pool CoreVideo/IOSurface, limite de memória, retenção e locks com RAII, CRC32C de linhas ativas | IOSurface não comprova tiling Intel, mapeamento GPU ou zero-copy |
| IntelMediaBench | Inspeção estrutural IVF, comparação exata de frames e tentativa explícita de hardware obrigatório | Não é reprodutor, decoder software nem medição física de desempenho |
| Host/cliente | Ativação/remoção por SystemExtensions e CLI com acesso restrito ao serviço | Exige assinatura e perfis legítimos da Apple; pacotes unsigned do CI não ativam |

IntelMediaExtension permanece **sem registro**: ainda não existe decoder VP9/AV1
para expor e não foi comprovado acesso ao serviço a partir de seu sandbox.

## Compilação e testes

Os contratos portáveis exigem CMake 3.24+, compilador C++17 e Python 3.9+:

```sh
cmake -S IntelMediaBridge -B build/imb -DCMAKE_BUILD_TYPE=Debug
cmake --build build/imb --parallel
ctest --test-dir build/imb --output-on-failure
python3 IntelMediaBridge/Tools/check_licenses.py
```

No macOS Intel, CMake também compila o pool nativo e o transporte IOKit.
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
O [relatório de qualidade](Documentation/QUALITY.md) registra os builds
Debug/Release aprovados e 4/4 suítes nativas por configuração na revisão de CI
identificada, com os SDKs exatos, análises e limites de execução ainda não testados.

## Ferramentas de validação

```sh
build/imb/intelmedia-bench capabilities
build/imb/intelmedia-bench inspect amostra.ivf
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
`probe`, `hardware-open`, `inspect` e `vp9-probabilities`.
Consulte [instalação e remoção](Documentation/INSTALLATION.md).

## Escopo do equipamento e da integração

Referência inicial: Acer Aspire 5 A515-57, Core i5-12450H, 20 GB de RAM,
macOS 26 Intel (build informada 25G342), painel 1080p e HDMI 1080p60.
São especificações de destino fornecidas para o desenvolvimento; não representam
uma nova coleta física. O display Full HD não limita inspeção de conteúdo 4K
nem futura validação da decodificação 4K.

Os fontes existentes de gráficos, H.264/HEVC, displays e áudio da WhateverXe
permanecem intactos. A base é `835547e1ed352aefc2eb24a508c1a39a77d8d8ea`;
as revisões posteriores AMA foram auditadas, sem integração indiscriminada.
IntelMediaBridge não é dependência da kext estável.

## Documentação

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
