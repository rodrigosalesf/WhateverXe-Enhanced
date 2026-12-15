# Artefatos auditados — RC1 CI854 e rollback CI829

## Seleção da entrega

**A candidata entregue é a CI854, fonte `77e94e9217e7854c480b68229769d369e4f6367b`.** DEBUG e RELEASE foram compilados pelo workflow oficial e os pacotes existentes foram baixados, comparados e auditados. Não houve recompilação local para esta entrega. A versão interna é `0.9.0`; o nome externo RC1 identifica a candidata, sem modificar os bytes dos ZIPs.

- [CI854 — Artifacts original](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853089713). Arquivo externo: **4386969 bytes**, SHA-256 `43ef6804bfb83826530b79f04997501a4673a39c94e7e10371a925670a718d23`.
- [CI854 — RELEASE usado pelos replays](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16852654401). Arquivo externo: **728907 bytes**, SHA-256 `be4d80602043afafd6c681988eab60095aa17f897637cabf80cc4af1f4982a9d`.
- [CI829 — Artifacts original de rollback](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913/artifacts/16827116192).
- [CI844 — Artifacts histórico](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16849085718), preservado sob `dc5825b6`; não contém as correções posteriores.
- [Instalação/rollback](INSTALL-ROLLBACK.md), [matriz](TEST-MATRIX.md) e [relatório final](FINAL-REPORT.md).

A cópia disponibilizada com nome `WhateverXe-0.9.0-RC1-CI854-77e94e9217e7-RELEASE.zip` mantém os bytes e o SHA-256 do ZIP RELEASE oficial. O mesmo vale para DEBUG. O manifesto externo da entrega usa esses nomes; o `SHA256SUMS` do artifact original usa os nomes internos abaixo.

## CI854 — fonte `77e94e9217e7854c480b68229769d369e4f6367b`

| Pacote | Bytes do ZIP | SHA-256 do ZIP |
| --- | ---: | --- |
| `WhateverXe-0.9.0-RELEASE.zip` | 2392071 | `a8c3f32e290442eff19e6c3d9836c4ecb77c1abbf1d39b8e0e1cf6324b47b88e` |
| `WhateverXe-0.9.0-DEBUG.zip` | 1990598 | `12d47e246ee48b7eb8a0746bf43aee0f346c6d1a25178ed0c1dbc6a3525e58df` |

| Identidade / campo | RELEASE | DEBUG |
| --- | --- | --- |
| Versão interna | `0.9.0` | `0.9.0` |
| UUID executável = dSYM | `61B3D7D2-276E-36FF-8F89-EDA0B4AD1DAF` | `996414F7-6289-3668-A5C8-68B99978A444` |
| SHA-256 executável empacotado | `a2db037d1aa5376047cbd354ea82c01e141768fee400d92fa773d76556059f39` | `1001c54a5e74a3e94939204014ee77f5dd413aa1df219647a25b53c3c80c982f` |
| SHA-256 executável input do build manifest | `beed5a2ae81583d1eaeee229b25ee9a4bf964492ec1f6873ad89123cdc762434` | `1001c54a5e74a3e94939204014ee77f5dd413aa1df219647a25b53c3c80c982f` |
| SHA-256 build-manifest da configuração | `393ecfe773db8a6bdf30556bfeffb8efd9b39dc8ede3315f96e34b3fb6eed418` | `90979096cdde98988f3dfc94fb8d6b0891aa56c121c7aa925126c956030c4452` |
| SHA-256 DWARF no dSYM | `f13a1ee9ea5b2e4d882d7c0985aebaa983c48d41145b6e9f4adacdc19d6236c6` | `5b8d6bba9211d815be6fe62612dd0bcb601cd12959dcf134c08efb1855957527` |

CRC, nomes/membros seguros, identidade `org.b00t0x.WhateverXe`, versão, arquitetura `x86_64`, Mach-O kext e UUID/dSYM foram conferidos em ambos os pacotes. Os manifests foram confrontados com **166 entradas de fonte/header rastreadas por configuração**. A auditoria registra `physical_validation=not_executed`.

## Manifest de compilação e binário distribuído

Os arquivos `build-manifest-RELEASE.json`, `build-manifest-DEBUG.json` e `source-commit.txt` vinculam os pacotes à fonte final. As entradas de fonte rastreada dos manifests foram confrontadas com os objetos do commit exato, incluindo o instalador de painel e os headers TC corrigidos. As receitas externas permanecem identificadas separadamente; elas não são apresentadas como arquivos pertencentes à árvore WhateverXe.

O RELEASE passa pelo `strip -x` já previsto em [tools/package.py](../../tools/package.py). Seu hash empacotado difere, portanto, do input do manifest. **Na CI854, a comparação confirmou o mesmo UUID e as 10 seções de runtime idênticas, em conteúdo e layout**, entre o RELEASE dos replays e o distribuído. Os hashes dos dois estágios permanecem discriminados na tabela. DEBUG conserva exatamente o hash de executável registrado pelo manifest.

Os ZIPs contêm `WhateverXe.kext` e `WhateverXe.kext.dSYM`; o dSYM serve para simbolização e não vai em `EFI/OC/Kexts`. Compat 0.8.1 integra a receita de build/ABI, mas não é distribuído dentro desses dois ZIPs. A versão nominal `0.9.0` sozinha não identifica esta RC1: usar também SHA de fonte, hashes e UUID.

## Histórico auditado preservado

As tabelas seguintes permanecem ligadas às fontes originais. A CI844 foi auditada sem recompilação e conserva os resultados de CI843/CI844; a CI829 fornece o rollback. Nenhum desses resultados é transferido para a produção posterior.

## CI844 — fonte `dc5825b6af74cbba98bd9956e4feedb929987208`

| Pacote | Bytes do ZIP | SHA-256 do ZIP |
| --- | ---: | --- |
| `WhateverXe-0.9.0-RELEASE.zip` | 2388582 | `58e145a7e71a8a5ec3182a3fa7c6f8740b5e95388f0e3160488a1615e688190b` |
| `WhateverXe-0.9.0-DEBUG.zip` | 1987166 | `59a523d7cf59a4b61a8c1f773585553c20d40b4b1e808210484cb8857b8f592b` |

| Identidade / campo | RELEASE | DEBUG |
| --- | --- | --- |
| Versão interna | `0.9.0` | `0.9.0` |
| UUID executável = dSYM | `65A846C3-E4E3-3D4E-B87D-04127DA66DDD` | `D3E68E9C-0777-3E87-ADAF-5E05019FCA51` |
| SHA-256 executável empacotado | `88c37bb03f5597cb0e42dadd7c86de0d823981ec2ba4db98942effc787268013` | `c6b73f15bfe9a28c2a6966f0884ca815b1bda099d9c85e85e1782160828140f9` |
| SHA-256 executável input do build manifest | `40971e1acbcedf72d79bb4509dddc2db0d9bd685db2ded3cc63a7d14693e1f14` | `c6b73f15bfe9a28c2a6966f0884ca815b1bda099d9c85e85e1782160828140f9` |
| SHA-256 build-manifest da configuração | `4d4531414c85823b0f6f8ea3c457c8b8c93fb069a8ce40d10442169aa1f0127c` | `0e7f2e168540bafccdc32febaacda9f52efc2a0f27c0206e92ffba1057fb88d1` |
| SHA-256 DWARF no dSYM | `db2fe6f9d2cc29626d0ebcf51ab4115a1702773decb3cc31a5d7faf4e9cae017` | `88451bafed8c7b2083819878b940a9d45685718f79449f82ce0f080b0d0f4835` |

CRC, nomes/membros seguros, identidade `org.b00t0x.WhateverXe`, versão, arquitetura `x86_64`, Mach-O kext e UUID/dSYM foram conferidos em ambos os pacotes. Os manifests foram confrontados com **165 entradas de fonte/header rastreadas por configuração**. A auditoria registra `physical_validation=not_executed`.

## CI829 — fonte `964ef8aa7017d3be99557d0f02ef5356c80413d6`

| Pacote | Bytes do ZIP | SHA-256 do ZIP |
| --- | ---: | --- |
| `WhateverXe-0.8.7-RELEASE.zip` | 2270773 | `e9dc3f8a86eab3055d2b4974c22cfcf449814ccd6a9884980ff2f31e01de99a1` |
| `WhateverXe-0.8.7-DEBUG.zip` | 1892964 | `0f7cd7a7e284f58e14362741776efa7690c7fc14bc39bec3fa73887dedb5f7d0` |

| Identidade / campo | RELEASE | DEBUG |
| --- | --- | --- |
| Versão interna | `0.8.7` | `0.8.7` |
| UUID executável = dSYM | `21841A71-9303-3AE2-9245-4746501EFC61` | `138C8602-C267-354B-B6FF-8A430960BE26` |
| SHA-256 executável empacotado | `e117e88306e0622e3420ae8bac108f1d7290b9a7c82939e19380747a73e145c4` | `f5e475e125802c9399e1312a9f92c3202d792a724c093ab50d487081fff3e593` |
| SHA-256 executável input do build manifest | `a33c63399ae12615b6437b21c36163a14ac76a8cb55792a6d264632afb0651e1` | `f5e475e125802c9399e1312a9f92c3202d792a724c093ab50d487081fff3e593` |
| SHA-256 build-manifest da configuração | `95f97ea63b907ee4bd6fd64f36442b646a10a1c306027389952ab58a59a55322` | `13e806bc6e63f86b326d82b3f225253c8bc73b79c8c43883e273c8ec0da856d8` |
| SHA-256 DWARF no dSYM | `8e825845b963cac425dd88026c1a4e368481199fc32545486dc30a18cd48afdf` | `07ff02c5fdc54b2a917b1a39504654adc5655580e2cf42ee6632b37136f44234` |

CRC, nomes/membros seguros, identidade `org.b00t0x.WhateverXe`, versão, arquitetura `x86_64`, Mach-O kext e UUID/dSYM foram conferidos em ambos os pacotes. Os manifests foram confrontados com **162 entradas de fonte/header rastreadas por configuração**. A auditoria registra `physical_validation=not_executed`.

## Compatibilidade e validação física

[Graphics 0.4.6 e Compat 0.8.1](COMPATIBILITY.md) mantêm os contratos de fonte/ABI, com piso Compat 0.5.0 e árvore preservada. A tag oficial e os documentos de proveniência de Graphics 0.4.6 foram conferidos com o commit fixado pela CI. Essa conclusão não certifica componentes instalados nem execução física no Acer.

A instalação usa somente o bundle completo da candidata no caminho existente, preservando EFI/OpenCore, áudio, boot-args, dependências e proteções. O [roteiro A/B/A](ACER-PHYSICAL-VALIDATION.md) começa pela conferência do UUID realmente carregado e conserva a CI829 identificada para rollback. Validação visual, WebGL físico, saídas e estabilidade permanecem pendentes. Uma correção futura de produção exige sua própria compilação e evidências; uma atualização somente documental não muda a identidade dos bytes já compilados.
