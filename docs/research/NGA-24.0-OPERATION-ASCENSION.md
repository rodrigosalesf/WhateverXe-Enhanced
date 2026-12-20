# NGA-24.0 — Operation Ascension

## O que entrou no candidato

Base cumulativa `7f26c00ace29fd4cd5f79544a545db95e37d2ff5`. O Acer confirmou Tahoe 26.7.3 (25G342), Xcode 26.5, Swift 6.3.2, Lilu 1.7.3 e a mesma WhateverXe NGA-23. O binário local de referência continuou com UUID `95D512AC-8560-3CC2-990A-D2F5EB6E95E5`. A build foi mantida em espaço de usuário. [Branch Ascension](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/nga24-operation-ascension)

| Capacidade | Prometheus | Genesis | Ascension |
|---|---|---|---|
| Render tipado e especialização | Contrato tipado de compute. Havia sondas de render | Modelos de requisitos | Contrato de render verifica estágio, binding, formato e alvo. Na GPU, duas especializações RGBA8 renderizaram 256 pixels por modo direto e indireto. Depth-only conferiu 256 amostras. N5 |
| Heap e sincronização | Fora da integração entregue | Modelos de lifetime | Dois buffers privados em heap untracked. Duas fences ligam upload, compute e readback. Foram verificadas 256 palavras. N5 |
| Mipmaps e texture views | Sem componente reutilizável | Fora da integração | Biblioteca gera quatro níveis e cria views do mesmo objeto de textura. Verificou 85 pixels na pirâmide e 16 pela view. N5 |
| Reutilização de PSOs | Qualificador de Binary Archives. Criação nativa bloqueada | Persistência era um modelo | Cache de processo por biblioteca/dispositivo e combinação de constantes, LRU, invalidação e publicação única. 5.440 palavras conferidas. N6 no tempo de obtenção da PSO |
| Recursos planares | Controles IOSurface e vídeos anteriores | Sem novo caminho físico | Importação por identidade da IOSurface, cópia GPU das duas plane views e readback. NV12 e P010 pares e ímpares, duas filas. N5 |
| Estado de 216 bytes | Capturador limitado e comparação offline | `Codable` aceitava estado de tamanho incorreto | `GenesisCapture` valida o comprimento na decodificação e lê arquivos com limite. XCTest Swift chamou a implementação real. Um controle de um bit foi detectado. N3 |

Em render, os controles recusaram parâmetros incompatíveis com a reflexão e o formato do attachment. O argumento de draw indireto veio de um kernel GPU. A variante com a flag ICB nativa recebeu `CompilerError 2` de fragmento. A qualificação atual usa draw indireto convencional. [Reflexão de render](https://developer.apple.com/documentation/metal/mtlrenderpipelinereflection/vertexbindings)

No heap, os dados foram copiados para memória privada, transformados e copiados de volta. O caminho exige comprimento alinhado e recusa cópia com origem ou destino sobrepostos. O caminho de textura usa blit nativo de mipmaps e confirma a relação pai–view. [Geração de mipmaps](https://developer.apple.com/documentation/metal/mtlblitcommandencoder/generatemipmaps%28for%3A%29) · [Texture views](https://developer.apple.com/documentation/metal/mtltexture/maketextureview%28pixelformat%3A%29)

## Medições

| Workload | Base p50 / p95 | Candidato p50 / p95 |
|---|---:|---:|
| Obter PSO especializada, 80 amostras | 1,034 / 1,653 ms por nova chamada às APIs Metal | 0,012 / 0,027 ms por consulta ao cache quente |
| Cópia P010 1080p, 24 pares | 1,861 / 2,471 ms por CPU com CoreVideo | 0,912 / 1,140 ms pelo blit GPU |
| Cópia NV12 1080p, 24 pares | 0,774 / 1,164 ms por CPU com CoreVideo | 0,786 / 2,679 ms pelo blit GPU |

O tempo do cache exclui dispatch e GPU. O controle continua sujeito aos caches internos do Metal. O teste planar mede do início do trabalho à conclusão, reutiliza as importações e confere 6.220.800 posições por formato. O blit transfere entre duas alocações distintas. A identidade do IOSurface é verificada na importação, sem atribuí-la à transferência. P010 mostrou ganho no ensaio. NV12 ficou próximo na mediana e perdeu no P95.

## Preservação e limites

A matriz do XePlayer publicado passou em sete reproduções com H.264, HEVC Main 10/P010, controles nativo e WEX Motion, 24/30/60 fps e corte. O candidato desta operação manteve o player anterior nesta medição. Os quatro replays obrigatórios mais o replay de host passaram. A tela interna reportou 1920×1080. HDMI, retomada, energia, WindowServer e estabilidade prolongada ficaram fora da validação desta etapa.

A regressão local concluiu 302 testes com sucesso e zero falhas. Outros 91 exigiam entradas opcionais ou outra plataforma. A execução separada com os insumos disponíveis passou nos quatro replays obrigatórios e no replay de host. As duas compilações Intel no GitHub passaram em macOS 15 e 26. [Execução de CI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/50658534524)

Developer 11.1.2 e Swift Playground 4.7 foram localizados. O inventário AEKB e os headers públicos dos SDKs 15.4, 26.0 e 26.5 foram consultados. A revisão da Genesis rejeitou endereços placeholder, reset que alterava cópias locais e a classificação de dados quaisquer como archive serializado. Nenhuma mudança de EFI, kext ou framework foi necessária.

O roadmap prioriza integrar a biblioteca planar em um consumidor existente, manter a rota CoreVideo para formatos não qualificados e adquirir um controle físico positivo para a alocação ICB e para a serialização nativa de archives. O cache de processo, as listas convencionais e o contrato de render não implementam essas interfaces nativas.
