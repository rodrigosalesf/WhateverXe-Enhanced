# Phase III — renderização e compute fora da tela

Acer 46A3 no boot existente, WhateverXe 0.9.0 com UUID 95D512AC-8560-3CC2-990A-D2F5EB6E95E5. Nada aqui qualifica uma kext nova. Os testes usam Metal público em espaço de usuário.

```sh
cd native/EngineProbe
swift build -c release
.build/release/EngineProbe --verify
.build/release/EngineProbe --bench --large --reps 12 --out-dir /tmp/engine-results
swiftc -O MetalContracts.swift -o .build/MetalContracts
.build/MetalContracts
```

Em 19e90cc, a amostra da esquerda ficou vermelha. O shader avançava 56 bytes por instância e lia a cor no byte 24. O escritor Swift usa 64 e 32. O draw sem índices também usava seis vértices com coordenadas para uma tira de quatro. A comparação nova verifica os quatro canais de cada pixel contra retângulos calculados em CPU, inclusive fundo, cores puras, lista mista com offsets, cache reutilizado e após expurgo. O índice 12 foi mantido como caso negativo de leitura além dos seis índices disponíveis. Os produtores compute/blit terminam antes do encoder de renderização. Os resultados não demonstram falha de reutilização de PSO no driver.

MetalContracts confere a leitura dos três argumentos privados produzidos pela GPU, 256 palavras de saída e sentinela. A espera CPU antes do segundo command buffer protege contra falha do produtor. O teste não mede concorrência entre filas. Com `MTL_DEBUG_LAYER=1` ambos os executáveis falharam na criação de PSO com `Xe compiler unsupported serialized request`. Sem a camada, os dois passaram.

O benchmark usa 1920×1080, duas rodadas de aquecimento com comparação integral contra draws individuais e doze cronometradas por configuração em ordem alternada. Os tempos totais incluem submissão até conclusão, excluem a construção da lista de comandos e leitura de pixels. A mediana em summary.csv usa a média dos dois elementos centrais. P95 e P99 por posto mais próximo coincidem com o máximo para doze amostras. A linha no console usa posto mais próximo também para P50. O caminho direto emite um draw indexado por instância com deslocamento explícito. A compactação serial da GPU divide a entrada em grupos de até 4096, sem ICB. Cenário de quads uniformes com cores distintas, sem oclusão. Comparação entre estratégias no mesmo motor corrigido. Na Phase II o caminho direto desenhava só a primeira instância e o indireto a repetia.

O computador estava ligado à tomada, sem alerta térmico em pmset, mas com compilações paralelas e carga de um minuto acima de 80. As durações são exploratórias e não permitem inferir ganhos estáveis ou de sistema. O teste não estabelece estabilidade prolongada, pressão de memória ou energia. Contadores não instrumentados de evicção no CSV não comprovam ausência de evicções.
