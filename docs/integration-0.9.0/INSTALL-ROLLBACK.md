# Instalação da candidata e rollback para a CI829

## Identidade e alcance

Esta entrega é **WhateverXe-Enhanced 0.9.0-RC1**, uma candidata que requer validação física. O número interno do bundle é `0.9.0`; a identificação RC1 depende também do commit, manifest, UUID e hashes publicados no [relatório final da entrega](FINAL-REPORT.md). Use o pacote **RELEASE** para a avaliação normal. O pacote **DEBUG** contém a mesma integração com instrumentação de depuração e símbolos correspondentes. Não misture ZIPs, manifests ou símbolos de commits diferentes, mesmo quando todos informam `0.9.0`.

A fonte desta entrega é `77e94e9217e7854c480b68229769d369e4f6367b`. A [CI854](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586) concluiu com sucesso os testes CPU, builds DEBUG/RELEASE e os replays selecionados de display/media; os [pacotes originais](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49484658586/artifacts/16853089713) passaram a [auditoria](ARTIFACTS.md). O [relatório final](FINAL-REPORT.md) mantém os limites da qualificação, incluindo WebGL não aprovado e comparação física não executada. Os pacotes históricos da CI844 não incluem as correções posteriores.

| Pacote CI854 | UUID esperado do executável e dSYM | SHA-256 do ZIP |
| --- | --- | --- |
| `WhateverXe-0.9.0-RELEASE.zip` | `61B3D7D2-276E-36FF-8F89-EDA0B4AD1DAF` | `a8c3f32e290442eff19e6c3d9836c4ecb77c1abbf1d39b8e0e1cf6324b47b88e` |
| `WhateverXe-0.9.0-DEBUG.zip` | `996414F7-6289-3668-A5C8-68B99978A444` | `12d47e246ee48b7eb8a0746bf43aee0f346c6d1a25178ed0c1dbc6a3525e58df` |

Os ZIPs contêm `WhateverXe.kext` e `WhateverXe.kext.dSYM`. O diretório dSYM serve para simbolizar diagnósticos e não deve ser colocado em `EFI/OC/Kexts`.

O procedimento abaixo pressupõe que a CI829 já inicia corretamente e que WhateverXe Graphics 0.4.6, Lilu e AppleIntelTGLCompat 0.8.1 já estão configurados. A única troca prevista é o bundle `WhateverXe.kext` no caminho existente. Preserve a estrutura/configuração da EFI, o OpenCore, `config.plist`, AppleALC, TGLDmic, demais dependências e as proteções do sistema. Estes passos estão preparados para o teste físico; esta entrega não executa mudanças na máquina.

## Antes da substituição

1. Mantenha uma cópia completa da EFI que inicia a CI829, em local que continue acessível se o macOS não iniciar. Preserve também uma mídia de inicialização que permita selecionar essa configuração.
2. Guarde a `WhateverXe.kext` atualmente em uso. Registre qual partição EFI é realmente utilizada pelo OpenCore, para evitar substituir a cópia de outro disco.
3. Compare o SHA-256 do ZIP recebido com `SHA256SUMS` incluído no artefato `Artifacts` da CI. A entrega consolidada na Library também fornece um arquivo terminado em `SHA256SUMS.txt`; use o manifesto que acompanha os mesmos nomes de ZIP. No macOS, `shasum -a 256 nome-do-arquivo.zip` apenas calcula esse hash; `unzip -t nome-do-arquivo.zip` verifica a integridade estrutural/CRC do ZIP. Os dois controles têm finalidades distintas.
4. Extraia o ZIP em um diretório novo e confirme `CFBundleIdentifier=org.b00t0x.WhateverXe`, `CFBundleVersion=0.9.0` e `CFBundleShortVersionString=0.9.0` no `WhateverXe.kext/Contents/Info.plist`. Compare o SHA-256 de `Contents/MacOS/WhateverXe` com o hash do **executável empacotado** na [auditoria dos artefatos](ARTIFACTS.md). O campo `WhateverXe.sha256` do manifest de compilação identifica a entrada do empacotador; RELEASE recebe o `strip -x` já existente e seu hash final pode ser diferente, como registrado também na CI829. Não tratar esses dois estágios como o mesmo arquivo.
5. Confira `WhateverXe.source_revision` no `build-manifest-RELEASE.json` ou `build-manifest-DEBUG.json`, e o workflow/artefato no relatório. `xcrun dwarfdump --uuid` aplicado ao executável e ao dSYM deve mostrar o mesmo UUID `x86_64`, igual ao publicado. Conserve esse UUID como esperado para o boot; a versão numérica isolada não identifica a candidata.

## Substituição em uma instalação CI829 funcional

1. Monte a partição EFI usada para inicializar a instalação existente.
2. Substitua somente o bundle completo `EFI/OC/Kexts/WhateverXe.kext` pela cópia RELEASE extraída. Evite mesclar arquivos de duas versões dentro do mesmo bundle.
3. Preserve a entrada existente `Kernel/Add` que aponta para `WhateverXe.kext`, sua habilitação e a ordem já funcional em relação a Lilu. O bundle mantém o nome e identificador existentes.
4. Preserve os boot-args existentes e a configuração de resolução. Nenhum novo argumento é exigido para o Acer A515-57 nesta atualização. `-wex-no-edp` pertence a um diagnóstico específico do caminho Tiger Lake e não faz parte da configuração do Acer.
5. Reinicie normalmente. Confira a linha `org.b00t0x.WhateverXe` em `kmutil showloaded`: o UUID carregado deve ser o do artefato selecionado. Se divergir, não iniciar a comparação; localizar qual EFI/bundle foi efetivamente carregado. A simples substituição de uma kext carregada pelo OpenCore não exige reinstalar o Graphics 0.4.6, copiar AppleIntelTGLCompat para outra localização ou modificar as proteções do sistema.

## Verificação física da candidata

O alvo de referência é o Acer A515-57, PCI `8086:46A3`, painel N156HGA-EA3/CMN15F5, EDID `0x0DAE:0x15F5`, resolução nativa 1920×1080 e painel físico de 6 bits. Seguir o [roteiro completo A1/B1/A2](ACER-PHYSICAL-VALIDATION.md): CI829, candidata e o mesmo bundle CI829 após novo boot, **na mesma configuração e com os mesmos perfis**:

| Área | Comparação necessária |
|---|---|
| Cores e gradientes | Gradientes RGB e cinza, sombras próximas do preto, transparências, ausência de banding novo; ST1 ou ST2 conforme o perfil já usado. |
| Modeset e HiDPI | Resolução nativa e modos HiDPI já disponíveis; retorno à nativa; preservação de gamma/LUT e do perfil depois de cada troca. |
| Boot e painel | Boot com tampa aberta, brilho, boot handoff e identificação exata do painel. |
| Saídas externas | HDMI e USB-C DP Alt Mode, conexão/desconexão, interno+externo, abertura da tampa e recuperação do painel interno. DP Alt Mode não comprova Thunderbolt completo. |
| GPU e vídeo | Metal existente, aplicações usuais, reprodução fullscreen, H.264/HEVC já funcionais, ausência de cintilação/corrupção e comparação do uso de CPU. |
| WebGL1/2 | Mesmo probe e critérios nos três braços físicos; preservar resultados `context-lost` já observados na VM e não atribuí-los automaticamente à integração. |
| Energia e estabilidade | Idle e carga comparáveis, responsividade, recuperação de tela, suspensão/retomada somente no cenário que já era suportado, desligamento e reinício. |

Essas observações ainda não foram executadas remotamente no Acer. Sucesso de CI, replay de instruções ou VM não substitui essa comparação. Não interprete o novo código VDEnc como comprovação de H.264 low-latency no i5-12450H, nem como suporte novo a VP9/AV1/4K60.

## Rollback

Se a candidata apresentar perda de qualidade visual, tela preta, falha de inicialização ou instabilidade, inicialize pela EFI/mídia que preserva a CI829 e restaure o **bundle completo** da CI829 no mesmo caminho. Mantenha os demais componentes e argumentos no estado anterior. Reinicie usando a configuração restaurada e confirme o UUID CI829 em `kmutil showloaded`. Não redefina NVRAM, altere boot-args ou reinstale outras dependências para realizar esta troca.

Referência exata de rollback:

- Branch: `fix/critical-visual-quality-regression`.
- Commit: `964ef8aa7017d3be99557d0f02ef5356c80413d6`.
- [CI829](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913) e seu [artefato original](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49422295913/artifacts/16827116192), conforme a [auditoria da baseline](BASELINE-CI829.md).
- RELEASE: `WhateverXe-0.8.7-RELEASE.zip`, SHA-256 `e9dc3f8a86eab3055d2b4974c22cfcf449814ccd6a9884980ff2f31e01de99a1`, UUID `21841A71-9303-3AE2-9245-4746501EFC61`.
- DEBUG: `WhateverXe-0.8.7-DEBUG.zip`, SHA-256 `0f7cd7a7e284f58e14362741776efa7690c7fc14bc39bec3fa73887dedb5f7d0`, UUID `138C8602-C267-354B-B6FF-8A430960BE26`.

Nenhuma mesclagem automática na branch principal faz parte desta entrega. A promoção da candidata depende da validação física e da revisão dos resultados.
