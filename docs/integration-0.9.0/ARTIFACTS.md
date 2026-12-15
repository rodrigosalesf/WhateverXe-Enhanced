# Artefatos auditados — CI844 e rollback CI829

## Estado e seleção

Os pacotes desta página foram baixados e auditados sem carregar a kext. **CI844 corresponde exclusivamente a `dc5825b6af74cbba98bd9956e4feedb929987208`**. Não contém as correções de `ce93817a1` nem o complemento transacional posterior. A fonte consolidada precisa dos próprios artefatos; esta tabela não a declara compilada ou aprovada.

- [CI844 — arquivo Artifacts original](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49472204153/artifacts/16849085718).
- [CI829 — arquivo Artifacts original para rollback](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913/artifacts/16827116192).
- [Instalação/rollback](INSTALL-ROLLBACK.md), [matriz](TEST-MATRIX.md) e [relatório](FINAL-REPORT.md).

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

CRC, nomes/membros seguros, identidade `org.b00t0x.WhateverXe`, versão, arquitetura `x86_64`, Mach-O kext e UUID/dSYM foram conferidos em ambos os pacotes. Os manifests foram confrontados com 165 entradas de fonte/header rastreadas por configuração. A auditoria registra `physical_validation=not_executed`.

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

CRC, nomes/membros seguros, identidade `org.b00t0x.WhateverXe`, versão, arquitetura `x86_64`, Mach-O kext e UUID/dSYM foram conferidos em ambos os pacotes. Os manifests foram confrontados com 162 entradas de fonte/header rastreadas por configuração. A auditoria registra `physical_validation=not_executed`.

## Manifest de compilação e binário distribuído

Os manifests `build-manifest-RELEASE.json` e `build-manifest-DEBUG.json` identificam configuração, fontes e input do empacotador. O arquivo `source-commit.txt` e o campo `WhateverXe.source_revision` devem acompanhar a mesma entrega. `SHA256SUMS` no artifact contém os hashes dos ZIPs, não substitui os hashes dos executáveis.

O RELEASE passa pelo `strip -x` já previsto em [tools/package.py](../../tools/package.py), removendo símbolos locais depois da verificação do input. Por isso seu hash empacotado difere do input do manifest. **Na CI844, a comparação com o executável RELEASE usado nos replays confirmou o mesmo UUID e as dez seções de runtime**, preservando conteúdo/layout; os hashes dos dois estágios permanecem registrados separadamente acima. DEBUG manteve o mesmo hash de executável do manifest.

Os ZIPs contêm `WhateverXe.kext` e seu `WhateverXe.kext.dSYM`; o dSYM serve para simbolização e não vai em `EFI/OC/Kexts`. AppleIntelTGLCompat foi compilado/auditado como 0.8.1, mas não integra esses ZIPs. A versão nominal `0.9.0` não identifica sozinha uma RC1.

## Compatibilidade e validação que falta

[Graphics 0.4.6 / Compat 0.8.1](COMPATIBILITY.md) mantêm contratos de fonte/ABI, com piso Compat 0.5.0 e árvore preservada. Isso não comprova que esses componentes ou a candidata foram carregados no Acer. Conferir o UUID efetivamente carregado antes da [comparação física A/B/A](ACER-PHYSICAL-VALIDATION.md).

Esta auditoria não altera EFI, OpenCore, áudio ou proteções. A CI829 continua sendo o rollback identificado. Uma nova correção de produção exige nova compilação, manifests, UUIDs e SHA-256 próprios; os pacotes históricos não serão renomeados para sugerir outra origem.
