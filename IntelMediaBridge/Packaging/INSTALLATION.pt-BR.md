# Compilação, instalação autorizada e remoção

## Estado dos artefatos

Os artefatos `sdk-only` contêm componentes compilados para desenvolvimento. O
serviço implementa sessões isoladas, transporte de frames completos, preparação
transacional VP9 e contextos de probabilidade provenientes do iHD. O cliente
inclui o executor NativeVideoToolbox condicional, que exige suporte VP9 hardware
já exposto pelo sistema. A submissão própria iHD continua bloqueada; instalar a
dext não acrescenta esse suporte ao proprietário da GPU.

O nome exibido do produto é **IntelMediaBridge**. O bundle da extensão chama-se
`org.whateverxe.IntelMediaBridge.driver.dext`, porque o System Extensions exige
correspondência entre o nome do bundle e seu identificador.

## Compilar sem assinatura

Requer macOS, Xcode com SDK macOS 26 ou posterior, DriverKit 25 ou posterior,
e suporte à arquitetura `x86_64`. Nenhum SDK Apple é redistribuído no projeto.

```sh
bash IntelMediaBridge/Tools/build_darwin.sh Debug /tmp/imb-debug
bash IntelMediaBridge/Tools/build_darwin.sh Release /tmp/imb-release
```

O script verifica as versões dos SDKs, compila os três targets, executa análise
estática na configuração Debug e verifica que os executáveis contêm apenas
`x86_64`. Os resultados ficam em `sdk-only/`, acompanhados de manifesto,
checksums e logs. O script não instala a extensão.

Targets:

| Target | SDK | Produto |
|---|---|---|
| IntelMediaBridge | DriverKit | `org.whateverxe.IntelMediaBridge.driver.dext` |
| IntelMediaBridgeHost | macOS | Aplicativo de ativação e desativação |
| IntelMediaBridgeClient | macOS | Aplicativo que contém `intelmediabridgectl` |

O cliente de linha de comando permanece dentro de um bundle `.app` para permitir
seu próprio App ID, assinatura e provisioning profile. O host incorpora a dext
em `Contents/Library/SystemExtensions`, conforme exigido pela Apple.

## Provisionamento legítimo

Abra `IntelMediaBridge.xcodeproj` em Xcode e configure uma equipe autorizada e
perfis explícitos compatíveis para os três identificadores:

| Bundle | Identificador | Entitlements usados |
|---|---|---|
| Host | `org.whateverxe.IntelMediaBridge` | `com.apple.developer.system-extension.install` |
| Driver | `org.whateverxe.IntelMediaBridge.driver` | `com.apple.developer.driverkit`, `com.apple.security.app-sandbox` |
| Cliente | `org.whateverxe.IntelMediaBridge.client` | `com.apple.developer.driverkit.userclient-access` com o ID exato do driver |

O entitlement DriverKit precisa ser autorizado pela Apple e constar no perfil.
Os arquivos `.entitlements` do repositório expressam os recursos necessários;
não concedem essa autorização. O projeto não inclui certificados, Team ID ou
perfis de provisionamento. Uma assinatura ad hoc não satisfaz o fluxo de
ativação do host.

O proprietário precisa disponibilizar, no Mac de assinatura: **Team ID**, os
três **App IDs explícitos**, os **entitlements aprovados pela Apple**, uma
identidade **Apple Development** ou **Developer ID Application** com a chave
privada no Keychain, e **três perfis correspondentes**. Desenvolvimento exige
que o UDID de provisionamento do alvo conste em todos os perfis. Distribuição
direta exige notarização. Não envie chaves privadas, senhas ou os perfis
completos para issues ou logs públicos.

Além da configuração em Xcode, há um caminho reproduzível para assinar cópias
dos produtos já compilados. Exemplo para Developer ID:

```sh
python3 IntelMediaBridge/Tools/sign_products.py \
  --sdk /tmp/imb-release/sdk-only \
  --team YOURTEAMID --identity CERTIFICATE_SHA1 \
  --mode developer-id \
  --host-profile /private/path/host.provisionprofile \
  --driver-profile /private/path/driver.provisionprofile \
  --client-profile /private/path/client.provisionprofile \
  --preflight-only
```

Obtenha o SHA-1 da identidade local com `security find-identity -v -p codesigning`.
Depois de o preflight passar, substitua `--preflight-only` por
`--output /tmp/imb-signed`, escolhendo um diretório novo. O script verifica o
inventário completo e hashes dos bundles, IDs, versões, arquitetura, equipe,
certificado autorizado, validade e entitlements dos perfis. Assina dext,
cliente e host nessa ordem e verifica as assinaturas; os artefatos SDK originais
permanecem intactos. Para desenvolvimento, use `--mode development` e
`--device-id` com o UDID do alvo registrado. Esse identificador não aparece no
relatório.

No pacote extraído, o caminho é `Tools/sign_products.py`; não é necessário
clonar o repositório. O manifesto `signing-manifest.json` só aparece após
assinaturas e checksums concluídos, com estado
`signed-not-activated-not-notarized`. A checagem do perfil é diagnóstica;
o macOS continua responsável pela validação definitiva de autorização e DER.
O script não ativa nem notariza a extensão. Consulte
[o procedimento de assinatura](../Documentation/SIGNING-DISTRIBUTION.md)
para os passos de distribuição e validação final.

Se a equipe usar outro prefixo de bundle, altere de maneira consistente os
targets, `BundleIdentifiers.h`, `Protocol.h`, `Client.entitlements` e os App IDs
registrados, incluindo as verificações de identificadores em `build_darwin.sh`
e `sign_products.py`. Recompile a revisão alterada; não renomeie bundles já
compilados. Não configure associação PCI: a personalidade permanece em
`IOUserResources` e não solicita transporte PCI.

O host verifica assinatura, identidade da equipe, identificador da extensão,
presença de perfis e entitlements antes de solicitar ativação. Essa checagem
local é preliminar: a validação definitiva de autorização, perfil e políticas
de distribuição pertence ao macOS. Distribuição pública exige notarização
ou o caminho aplicável da Mac App Store.

## Ativar e verificar o serviço

1. Compile e assine o host, sua dext incorporada e o cliente com os perfis
   autorizados, pelo Xcode ou por `sign_products.py`. O script de CI produz
   os bundles unsigned que essa ferramenta usa como entrada.
2. Copie o host assinado para `/Applications` e abra-o.
3. Use **Activate signed extension**. Se o macOS solicitar, conceda a autorização
   pela interface normal de Ajustes do Sistema.
4. Verifique o resultado de ativação no host e, opcionalmente, em
   `systemextensionsctl list`.
5. Execute o cliente assinado pelo caminho do bundle:

```sh
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl probe
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl probe --require-hardware
IntelMediaBridgeClient.app/Contents/MacOS/intelmediabridgectl hardware-open vp9 10 3840 2160
```

O `probe` informa os IDs do **alvo configurado**, não uma identificação física
obtida pela dext. Com o backend atual, `--require-hardware` e `hardware-open`
devem falhar explicitamente. Esse comportamento é um controle negativo, não
uma medição de desempenho nem uma qualificação de aceleração.

Saídas: `0` para consulta/inspeção concluída; `2` para argumentos inválidos;
`3` para backend ausente; `4` para erro de protocolo/arquivo; `5` para erro de
transporte, inclusive serviço não instalado ou cliente não autorizado.

## Operações realmente disponíveis

`inspect` aceita um único cabeçalho/pacote de 1–2048 bytes. Não trunca arquivos
maiores e não realiza decodificação. O estado retornado descreve apenas o trecho
efetivamente inspecionado. Exemplos de sintaxe:

```sh
intelmediabridgectl inspect vp9 8 1920 1080 header.vp9
intelmediabridgectl inspect av1 10 3840 2160 sequence.obu
intelmediabridgectl vp9-probabilities key vp9-key-context.bin
```

A última operação solicita ao serviço o contexto de 2048 bytes derivado da
implementação iHD e grava o resultado. Os dez bytes de probabilidades de
segmentação são enviados explicitamente como `255`, sentinela do codec para
valores não especificados. Não há submissão de comandos GPU nessa operação.

## Preparação completa e primeiro frame

Com os componentes legitimamente assinados e ativados, a sintaxe é:

```sh
intelmediabridgectl prepare-vp9 8 1920 1080 frame.vp9
intelmediabridgectl decode-vp9 1920 1080 frame.vp9 saida-nova.nv12
```

Os arquivos são frames VP9 brutos, não contêineres IVF. `prepare-vp9` aceita
vários frames e avança somente os metadados de sintaxe. `decode-vp9` exige um
key frame P0 visível com dimensões exatas, prepara-o na dext e solicita o decoder
nativo obrigatório em hardware, vinculado ao alvo observado no IORegistry.
A falta de suporte gera erro, sem fallback. O arquivo de saída deve ser novo;
um erro de gravação pode deixar arquivo parcial, sempre acompanhado de falha.

A fixture 1080p e `Tools/make_vp9_reference.py` acompanham o pacote. O helper
produz referência independente via FFmpeg software para `intelmedia-bench compare`;
não é usado pelo produto como substituto de hardware. Esta revisão não tem
execução ponta a ponta, assinatura, instalação ou primeiro frame físico
qualificados. O fluxo deve ser validado no alvo antes de qualquer alegação.

## Remover

Abra o host assinado e use **Deactivate extension**. Aguarde a confirmação do
System Extensions; o macOS pode indicar que a operação terminará após reinício.
Depois da desativação, remova o aplicativo host e o cliente. O host não remove
arquivos de sistema diretamente e não depende de comandos privilegiados para
modificar registradores ou recursos gráficos.

As sessões são encerradas pelo ciclo normal `Stop`/`free` dos user clients.
Falhas de transporte invalidam a conexão do cliente para impedir reutilização
de handles cujo estado deixou de ser conhecido.

## Referências verificadas

- [Creating a Driver Using the DriverKit SDK](https://developer.apple.com/documentation/driverkit/creating-a-driver-using-the-driverkit-sdk)
- [Communicating between a DriverKit extension and a client app](https://developer.apple.com/documentation/driverkit/communicating-between-a-driverkit-extension-and-a-client-app)
- [Requesting Entitlements for DriverKit Development](https://developer.apple.com/documentation/driverkit/requesting-entitlements-for-driverkit-development)
- [System Extensions](https://developer.apple.com/documentation/systemextensions)
- [User-client access entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.driverkit.userclient-access)
- [IOPCIDevice Open: propriedade exclusiva](https://developer.apple.com/documentation/pcidriverkit/iopcidevice/open)

O exemplo oficial Apple foi consultado para as assinaturas IIG, ciclo de vida,
empacotamento e configuração `IOUserResources`. Não foram importados seus
handlers inseguros, ações simuladas, código de exemplo ou projeto Xcode. Os
componentes desta pasta são implementações próprias sob BSD-3-Clause.
