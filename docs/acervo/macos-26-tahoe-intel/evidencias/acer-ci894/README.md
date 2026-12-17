# Acer A515-57 · Xe-LP física · 16/12/2026

**Kit CI894 corrigido sobre WhateverXe CI885 RELEASE.** O ensaio mede o XePlayer e as sondas com a pilha gráfica existente. Ainda falta testar a alteração de IRQ da kext CI894 no Acer.

- Intel Core i5-12450H, 20 GB, UHD Xe-LP 8086:46A3, macOS Tahoe 26.7.3 (25G342), x86_64, Lilu 1.7.3.
- UUID carregado 607C9161-003F-39C8-8A2C-248ECD2F7004. Para a CI894 RELEASE procurar BD49F4ED-BAFB-3A96-9C8A-0475E4C4FDB3.
- [PR 111](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/111) · [CI894](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49895320920) · [kit corrigido](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49900152704) · [SHA-256 dos ZIP locais por perfil](origens.txt). Os originais permanecem privados. Dados extraídos sem caminhos pessoais ou IDs de registro.

## AV1 e VP9 híbridos

Decodificação em CPU, apresentação Metal. Janela 960×540. A resolução no nome do clipe descreve a fonte. [236 execuções](reproducao.csv). Campos vazios indicam ausência de medição. confirmedDuringDrain já está incluído em confirmed.

| Perfil | Entrada | Pulados por atraso | Submetidos | Confirmados | Timestamp inválido | Callback ausente |
|---|---:|---:|---:|---:|---:|---:|
| QUICK |1200|0|1200|1196|4|0|
| STANDARD |1920|42|1878|1873|5|0|
| EXTENDED |18912|107|18805|18689|116|0|
| TRANSPORT WXF1 |10560|195|10365|10318|47|0|
| TRANSPORT integrado |10560|219|10341|10289|52|0|

EXTENDED incluiu 32 clipes e filas 1/2/3/5. Em 113 das 128 execuções apenas o ID 1 teve timestamp inválido. A drenagem confirmou 112 apresentações. Em 4K60 com hash em linha, 179/180 confirmações por execução coexistiram com 9 a 28,32 s de execução para fontes de 3 s. Separar integridade, cadência e tempo de parede.

## Comparação de transporte

[12 cenários sem hash em linha](transporte.csv), quatro repetições por caminho. CPU em segundos de usuário + sistema, somando decoder e player no WXF1. Economia positiva = 100 × (1 − mediana integrada / mediana WXF1). Tempos são medianas, contagens são somas. CPU total de 313,17 para 270,20 s (−13,72%). A mediana caiu em 8/12 cenários. Houve 24 pulos adicionais e 29 confirmações a menos no conjunto.

- AV1 10 bits 1080p60 reduziu CPU em 15,83% e passou de 40 para 3 pulos. AV1 8 bits subiu 5,91% e passou de 6 para 70.
- VP9 10 bits 2160p60 economizou 34,44% de CPU, mas levou 5,04 s para 3 s. VP9 8 bits aumentou 11,14% e levou 6,14 s. AV1 8 bits 2160p60 passou de 40 para 84 pulos.
- Repetir com ordem alternada, segmentos de 60 s e depois 10 min, mesma alimentação, resolução de saída e conteúdo. Medir CPU por quadro confirmado, atrasos, ritmo e integridade separadamente. 4K60 sustentado segue em aberto.

## Metal e VideoToolbox

[Metal ADVANCED](metal.csv) registrou 21 verificações positivas, 4 sem validação, 2 bloqueios e 1 interrupção. MSL 2.3 solicitado, Mac2 e Tier 2 anunciados. argument, argumentSample, heap, heapTexture, SIMD e sincronização passaram nos casos exercitados. Cobertura parcial do Tier 2.

- directNV12 passou. tableNV12 falhou no pixel (1,0), obtido 2659678641 e esperado 2566323633. Manter ligação direta como controle. Isolar planos, índices e vida útil dos recursos. A interrupção deixou P010 avançado pendente.
- ICB de compute e render encontraram estados sem suporte no compilador Xe. Binary Archives retornou MTLBinaryArchiveDomain 4, sem arquitetura alvo no driver. Preservar caminho direto e avaliar cache de pipelines em memória.
- [64 sessões VideoToolbox](videotoolbox.csv). H.264 e HEVC, incluindo Main10 e fontes 4K60, passaram em 16/16 sessões com hardware obrigatório, 2.520 quadros e 483.840 amostras exatas contra FFmpeg. Automático 16/16, builtin 7/16, software 0/16 com os demais inconclusivos. A identidade específica do decoder continua em aberto. O teste híbrido de AV1/VP9 não comprova decodificação física desses codecs.

## Potência e próximos controles

[Resumo](potencia.csv) e [300 amostras](amostras.csv) de potência do pacote em W. Médias de 5,69 em repouso, 6,41 em AV1, 6,50 em VP9, 6,86 em H.264 e 5,16 em HEVC. Houve mudança de alimentação e as cargas H.264/HEVC excederam a janela de coleta. Repetir com alimentação fixa, amostragem cobrindo toda a carga e repouso antes/depois. Estes dados não permitem classificar eficiência por quadro.

Para atribuir ganhos, comparar primeiro os players na mesma kext. Depois manter player, boot-args e carga constantes e variar somente a kext, registrando o UUID carregado. Separar resultados de Linux, macOS virtual e Acer físico.
