# Ascension Phase II — reprodução do build do kext

## Escopo e conclusão

Recuperação em 21/12/2026: o checkout compartilhado tinha `main` em `d0065a4eeb30aa97c4c4746b271c9255458bb317`. A reprodução usou um worktree destacado dessa base, não mudou o código-fonte do plugin nem o checkout compartilhado, e produziu **WhateverXe 0.8.5** e **AppleIntelTGLCompat 0.8.1** em DEBUG e RELEASE. Os dois pacotes compilam e linkam com `tools/build.py`; validação de CPU e leitura do artefato não são qualificação de carregamento ou de hardware. Não houve instalação, alteração de EFI, `/Library/Extensions`, boot arguments ou assinatura de kext.

`origin/codex/next-release`, lido de novo por `git ls-remote`, permaneceu em `c6a947fe7a203683ed87cc0d86246d526f9725dd` (09/12/2026). Essa ponta não é ancestral de `main`; o CI de `main` d0065a4 já fixava as versões abaixo. A base escolhida é a correção reproduzível do baseline Copilot. A tag histórica `v0.9.0-enhanced-acer.1` é `b63fc37f4eb38b862ca1247ed6f5e43a93af9ee8`; não é a identidade confirmada do kext 0.9.0 informado como carregado, e a saída abaixo não certifica que os artefatos de release distribuídos foram reconstruídos byte a byte.

## Entradas fixadas e ferramentas

Os dois repositórios oficiais da Acidanthera foram baixados por HTTPS diretamente para as dependências locais ignoradas do worktree de reprodução. O `tools/build.py` recebe `--sdk MacKernelSDK` e `--lilu Lilu.kext`. Acentuação e paths relativos abaixo pressupõem a raiz do workspace. O recorte do Lilu é `Lilu.kext/Contents/Resources`; **não havia** `WhateverXe/kern_patcher.hpp` no baseline. O preprocessor inclui `kern_patcher.hpp` a partir do Lilu oficial, e `plugin_start.cpp` também vem desse checkout. Não foi criado stub substituto, fork de SDK ou patch de build.

| Componente | Revisão/versão fixada | Origem/contrato |
| --- | --- | --- |
| WhateverXe-Enhanced | `d0065a4eeb30aa97c4c4746b271c9255458bb317` | `main` e `.github/workflows/ci.yml` naquele commit |
| MacKernelSDK | `05094e5e88cec7caedbfb35e8449ed0db94bf95b` | `acidanthera/MacKernelSDK`, `ref` do CI |
| Lilu | `1.7.2`, `e4748cc081bf060302c7d3c44a643ce1d11b7e1d` | `acidanthera/Lilu`, `ref` do CI |
| Lilu (`kern_patcher.hpp`) | `e4748cc081bf060302c7d3c44a643ce1d11b7e1d` | Arquivo, não repositório, é o import direto; a URL abaixo é o conteúdo imutável |
| Host | macOS 26.7.3, build `25G342`, x86_64, espaço de usuário | `sw_vers`, `uname -a` |
| Compilador/linker | Xcode 26.5, build `17F42`; Apple clang 21.0.0 (`clang-2100.1.1.101`); ld 1267 | `xcodebuild -version`, `xcrun clang --version`, `xcrun ld -v` |
| Python de host | 3.16.0a3 | `python3 --version`; satisfaz o contrato Python 3.13+ do README |

Fontes oficiais: https://github.com/acidanthera/MacKernelSDK/tree/05094e5e88cec7caedbfb35e8449ed0db94bf95b e https://github.com/acidanthera/Lilu/tree/e4748cc081bf060302c7d3c44a643ce1d11b7e1d . Verificação direta do cabeçalho: https://raw.githubusercontent.com/acidanthera/Lilu/e4748cc081bf060302c7d3c44a643ce1d11b7e1d/Lilu/Headers/kern_patcher.hpp . O arquivo na cache local do checkout experimental resolve, via links, ao mesmo Lilu 1.7.2. O checkout antigo de 0.9.0 aponta para uma fonte também com o mesmo commit Lilu; não houve motivo para trocar o SDK.

### Preparação reproduzível

As caches persistentes da recuperação estão em `work/recovery/build-baseline-main/WhateverXe-Enhanced/{MacKernelSDK,build/dependencies/Lilu}`. Para recriar do zero, leia cada revisão fixada do CI no commit indicado e use `git init` + `git fetch --depth=1 <origem> <hash>` + `git checkout --detach <hash>` para o SDK; no Lilu, o mesmo `git fetch` seguido de `git checkout --detach`, em uma cópia própria. Não copie uma cache em cima de outro checkout. Depois:

```sh
cd work/recovery/build-baseline-main/WhateverXe-Enhanced
# HEAD destacado em d0065a4; usando a cache fixada acima como MacKernelSDK/ e build/dependencies/Lilu
mkdir -p Lilu.kext/Contents/Resources
ln -s "$PWD/build/dependencies/Lilu/Lilu/Headers" Lilu.kext/Contents/Resources/Headers
ln -s "$PWD/build/dependencies/Lilu/Lilu/Library" Lilu.kext/Contents/Resources/Library
python3 tools/build.py --output build/DEBUG
python3 tools/build.py --release --output build/RELEASE
```

O link `Library` é obrigatório para a unidade `plugin_start.cpp` incluída pelo builder. O build padrão usa `--sdk MacKernelSDK --lilu Lilu.kext`; até o `--output build/tests/...` trabalha dentro desse diretório relativo. Os comandos foram executados a partir da raiz do worktree de reprodução que efetivamente contém o código, e não de um diretório de scratch incompatível. Um primeiro worktree de trânsito não serviu à reprodução; só os hashes dos arquivos preservados abaixo são a evidência de build. Não se modificou o checkout integrado para suprir arquivos de dependência.

## Resultados reproduzidos

O script escreve `build-manifest.json`, valida imports de ABI no WhateverXe e a versão/exports do Compat. O log preserva warnings do compilador sem ocultá-los. Cada configuração emitiu 481 warnings em oito rodadas de resumo por unidade, incluindo cabeçalhos do Lilu; não houve warning atribuído por diagnóstico às fontes do WhateverXe/Compat. O build foi concluído sem erro.

| Configuração | Binário | SHA-256 |
| --- | --- | --- |
| DEBUG | WhateverXe | `464874883775cc5d07cf7024990bad048b562d8ef7151b43cc1a7086e6facd8a` |
| DEBUG | AppleIntelTGLCompat | `85d68ee247b6a032c5bc84f1c128c6f2db4e06b71b9e0094c5bd4be68cebde3a` |
| RELEASE | WhateverXe | `3604695d75975c1144bb14da5d990d2a9e949c903e80027393681c29952c8948` |
| RELEASE | AppleIntelTGLCompat | `dcab1e67ec8cd253d1c84fa479a1ef75357e3e9d058bd1423cbc5f740e434002` |

Os `build-manifest.json` preservados também são conferíveis: DEBUG `494c3d5f2c6b8f9058a607668bf645bcc8d4ff5bb94baa75dcd898040e444c09`; RELEASE `1d48e66036eea259576286b56ee9d9c83d46a0790a745dde2879ead87c4afa1c`. `work/recovery/artifacts/` guarda cópias completas dos dois diretórios de saída e `SHA256SUMS`; `work/recovery/sources/WhateverXe-Enhanced-d0065a4.tar.gz` guarda o source do commit (git archive) com `work/recovery/artifacts/SOURCE_SHA256` (`59ace98d4e292fcc928b11c44271864c73cdbb23324988cb3305fdb45c93ec4b`). O recorte de source exclui `native/`, documentos e alterações do checkout integrado. As hashes confirmam os quatro executáveis e os dois manifests. Os diretórios preservam os `.su`, o dSYM e os JSON de inspeção gerados; não incluem Lilu, SDK, credenciais ou drivers Apple proprietários.

- `python3 tools/check_compat_version.py build/DEBUG build/RELEASE`: PASS, compatibilidade aceita o piso de framebuffer 0.5.0.
- `python3 tools/check_boot_stack.py build/DEBUG/WhateverXe` e o mesmo para `build/RELEASE/WhateverXe`: PASS, 3334 registros de stack e máximo de 6072 B em DEBUG; 1353 registros e máximo de 3128 B em RELEASE. É orçamento por frame e registro, não uma prova de profundidade dinâmica.
- `nm` do WhateverXe nas duas configurações contém `_kmod_info`, `__realmain` e `__start`. O check de símbolos do builder rejeitou imports proibidos (`chkstk_darwin`, `*_chk`, `DispatchE5IORPC`) e símbolos locais não resolvidos. `nm -u` lista 393 imports DEBUG e 390 RELEASE para resolução dinâmica pelo kext; isso não é uma resolução de runtime verificada. O RELEASE ainda menciona `_memcpy`, `_memmove`, `_memset`, como importações de kernel, não como fortificação/ABI de usuário.
**Conferência de caminho:** `strings build/RELEASE/WhateverXe.kext/Contents/MacOS/WhateverXe | grep -F "$PWD"` retornou 0 nesta reprodução; também não se encontrou caminho absoluto da máquina em `build/RELEASE/boot-stack.json`. Este é um teste de ocorrências de strings, não uma garantia de normalização integral do arquivo de diagnóstico. A reprodutibilidade foi observada no mesmo conjunto de source, SDK, Lilu, compiler e flags fixados; não se estabeleceu normalização de build entre hosts nem reconstrução binária dos ZIPs históricos.

## Testes de CPU e limites

Na base d0065a4, `python3 tools/test.py --output build/tests/recovery-main` terminou com saída 0: **221 jobs aprovados, 0 falhas, 0 `required_skips`, `not_selected=0` e 74 jobs opcionais omitidos por entradas ausentes**, `fully_executed=false`. Entre essas omissões havia 43 condições `donor`, 24 `accelerator`, 7 `hde_source` e uma ocorrência cada de outros inputs opcionais (`host`, `ioaccel`, `ccs_records`, `linux_tables`, `pcode_donor` e chaves de versão). O comando padrão executa os checks de CPU, não os replays de drivers Apple originais. `build-tests.log` preserva o inventário `skipped`; `results.json` fica em `work/recovery/build-baseline-main/WhateverXe-Enhanced/build/tests/recovery-main/results.json`. Os logs de build/testes estão em `work/logs/build-*.log`. Nada abaixo dilui as omissões: o log é de baseline e não de hardware qualificado.

Para a implementação Ascension no checkout integrado (HEAD observado `c871952f6d4c94188a8c2303d59da1e36946088b`, branch `feat/ascension-phase2-20261221`), execute primeiro a validação CPU do repositório isolado. O teste arquitetônico do próprio repo foi executado nesse HEAD e passou (1 aprovado; 295 não selecionados; sem skips; saída em `build/tests/phase2-wex-architecture/results.json`, log da recuperação `work/logs/build-phase2-architecture.log`). Essa checagem cobre primitivas de planejamento e não as apps/swift, Metal, GPU ou o motor nativo; `fully_executed=false` continua significando recorte por `--only`.

```sh
# 1. Validação adicionada, rápida e específica
python3 tools/test.py --only wex_architecture --output build/tests/phase2-wex-architecture
# 2. Contrato CPU completo do checkout integrado, em saída exclusiva
python3 tools/test.py --output build/tests/phase2-main
```

O comando (2) é a seleção para a consolidação do Phase II; ele não substitui as verificações nativas/opcionais. Os objetos nativos de `native/WEXGraphics`, `native/Motion*` e apps não foram compilados ou auditados nesta recuperação. A tag histórica foi analisada para identificar dependências do release (os mesmos refs oficiais do CI d0065a4); seus binários não dão identidade ao kext 0.9.0 carregado, e não há alteração desta baseline decorrente disso. Não se conclui segurança de carregamento, assinatura/AuxKC, funcionamento do driver, GPU, superfície, energia ou desempenho a partir desta reprodução. O próximo passo para promoção é revisão da build/doc, CI CPU no HEAD da integração e validação real dos artefatos e do hardware sem transformar o build em instalação.
