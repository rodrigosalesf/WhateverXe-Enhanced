# Architectural Ascension Phase II — handoff de engenharia (21/12/2026)

## Estado (não é RC)

PR aberta: https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/118 (head remoto 56a07581c0cb70df81edb66aee2ca767844f08b4). PRs #116/#117 continuam abertos; history local e PR #118 derivam de ambos. ZIP `dist/WhateverXe-Enhanced-0.9.0-phase2-exp1.zip` é um snapshot de diagnóstico experimental, CRC e manifesto validados, não um instalador. SHA256 `a985c7c3d676cbdfb7af86e595d1ae6861e196bb95b60aef9afad007d7288823` (22.414.153 bytes, 207 arquivos no SHA256SUMS interno). A cópia e seu `.sha256` estão também em `work/recovery/`. NÃO recomendar instalar no EFI ou /Library/Extensions.

## Código / execução

- Recompilação reproduzível main d0065a4 (Debug e Release): baseline de artefatos em `work/recovery/artifacts` e `docs/research/ASCENSION-PHASE-II-BUILD.md`; teste CPU 221 pass, 74 opcionais omitidos; `wex_architecture` do HEAD final 1 pass.
- Engine compilado (Swift Package + bibliotecas build directo), mas **o primeiro teste de direct simples passou (`SMOKE OK`); verificação de duas instâncias falhou: ambas regiões ficam vermelhas do clear, esperado verde/azul**. Também há crash de encoder sem endEncoding num probe de shader customizado. Erro está aberto; não reutilizar o recém-corrigido shader como qualificado.
- O último fonte engine em `native/WEXGraphics` tem mais tentativas de correção não assinadas que o binário que passou smoke; usar `git show <hash>:caminho` para avaliar integralmente. Os logs da execução têm nomes/datas que distinguem estados.
- Apps opt-in compilaram e ligam a dylib real (Motion e XePlayer), assinados ad hoc, `@loader_path`; A/B Motion executado mas mismatch BGRA pair1 e repetições direct variaram. Não há identidade de pixels/sincronização comprovada e não há garantia dos pools. Nenhuma captura/UI/vídeo completo nesta fase (não afirmar XePlayer accelerated decoding/encoding ou Motion speedup). O script de build baseline falhou localmente em log antigo; recompilá-lo do zero antes de promoção. Os logs do último build opt-in (16:29) foram bem-sucedidos.

## Recuperação / CI nativa

Fontes originais de aplicações: work/recovery/gpe-52690b8 (área correto `tools/motion`, `tools/player`), GPE commit 52690b8f...; não copiar kexts externos. Outros estudos NGA só auditados a partir dos artefatos, sem importação driver nova. Origem do R13 em Downloads, ZIP sem trio Kernel/binário; manifesto de R13 textual tem caixa obsoleta e mismatches, raw RGBA/PPM hashes verificados independentemente. A recontagem 524.288 no audit de RGBA não deve ser lida como cobertura do readback real de cada região: 240 amostras × 65.536 pixels; a 64×64 de cada região só foi usada como amostra de asserts; relatório antigo 15.728.640 referiu leitura de todas regiões mas arquivo RGBA não permite recontagem completa sem novo readback. Corrigir antes de publicar meta-análise.

## Próximo incremento sugerido

1. Resolver emissão/render instâncias com teste minimal e **readback de bytes esperados**, usar cópia independente do shader de teste para isolar PSO/corpo de material.
2. Fechar encoder em throws, tests para sync/dependências e A/B de Motion em inputs imutáveis, hashes repetidos; não aceitar `inUse==0` como correção visual.
3. Fora de RC até fixar. Sem driver modificado nesta fase, não declarar nova kext. Baseline EFI estava montada no início e fora de /Volumes às 20:00 UTC; estado observado não mudou no meio pela equipe. Comparar hash da EFI quando montada com `work/logs/baseline/efi-sha256.txt`; não montar ou alterar automaticamente.

## Evidência de estado

`Evidence/validation` no ZIP, `dist/.../Matriz-antirregressao.csv` e `RELEASE-STATUS.json`; arquivo local `work/validation` completo. `work/logs/package-experimental.log` e stderr (corrigidos incrementalmente) não são evidência de build; CRC/manifesto verificados por Python. PR #118 inclui só fontes e documentação de estado, não binários desses experimentos.
