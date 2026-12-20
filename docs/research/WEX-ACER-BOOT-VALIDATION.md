# Validação de boot experimental no Acer 46A3

O kit usa o build GPE Release de `9a81370`. `candidate/` contém os dois bundles Intel e `candidate.json` registra SHA-256 do executável e do Info.plist, versão e UUID x86_64. O JSON também registra a sessão de boot de referência.

| Bundle | UUID do candidato |
| --- | --- |
| WhateverXe 0.9.0 | `DC745998-3E54-3209-A02A-BFF1776263D0` |
| AppleIntelTGLCompat 0.8.1 | `9A8B4650-A5AC-3C42-9DF7-53398A459BEC` |

## Antes do boot

1. Reserve uma EFI de recuperação testada, mantenha uma cópia integral da EFI ativa e identifique previamente no menu de boot a opção de recuperação.
2. Use uma cópia experimental da EFI para o candidato. Preserve o Lilu e o restante da configuração de referência. Configure os dois bundles como teste único. Mantenha os experimentos de boot-args no mesmo estado da baseline para atribuir os resultados ao binário.
3. Guarde `candidate.json` no volume de dados, junto do kit. Para outras compilações, registre a identidade antes de reiniciar.

```sh
python3 tools/physical/acer-boot.py prepare candidate novo-candidate.json
```

## Preparar uma EFI de teste

    python3 tools/physical/acer-boot.py stage /copia/EFI candidate candidate.json /staging/teste --ocvalidate /caminho/ocvalidate

O destino precisa ser novo e externo à EFI de origem. O comando verifica o config.plist com o ocvalidate da versão correspondente, a ordem do Lilu, as entradas dos candidatos e os hashes. Gera Original-EFI, Test-EFI e staging.json na pasta nova. Use a Test-EFI somente após o comando concluir com sucesso.

## Depois do boot

```sh
python3 tools/physical/acer-boot.py validate candidate.json validacao-pos-boot
```

Se a pasta usada pelo OpenCore estiver montada para leitura, acrescente `--deployed /caminho/EFI/OC/Kexts` para comparar seus hashes. O verificador registra a sessão nova, o build do macOS, os UUIDs carregados, Lilu e os drivers Intel. As sondas só rodam quando os dois candidatos correspondem. O relatório inclui compute e render offscreen, readback por IOSurface e pixels NV12/P010.

## Controles de regressão

- Verifique o painel interno, HDMI e áudio HDMI como controles separados.
- Repita reprodução curta nativa e com Frame Generation usando o mesmo clipe e monitor. Salve os JSONs, especialmente falhas GPU, quadros perdidos e cadência.
- Registre primeiro cold boot, depois repouso e retomada, mantendo as mesmas telas. Para ensaio sem display, registre separadamente o estado dos conectores e a capacidade de executar um comando Metal.
- Se ocorrer tela preta, panic ou regressão consistente, inicialize pela EFI de recuperação e preserve evidências do boot anterior, o horário e os UUIDs. O retorno à EFI de referência encerra o ensaio experimental.

O controle negativo executado no Acer rejeitou a própria sessão e os UUIDs atualmente carregados. A qualificação positiva depende do boot efetivo com o par candidato. A preparação e a coleta são somente leitura sobre a pilha instalada.
