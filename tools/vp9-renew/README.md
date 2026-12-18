# WhateverXe Enhanced · Renovação local VP9

Patch de migração para o driver de teste Acer 1 já instalado no Tahoe 26.7.3, Graphics 0.4.6, com AcerVP9Anchor e AMFIAnchor. Exige a versão assinada de teste exata. Para preparar uma instalação nova, use o modo --fresh descrito abaixo.

## Instalação do patch local

1. Guarde uma EFI USB de recuperação. Feche navegadores e apps de vídeo. Extraia o ZIP no mesmo Mac em que o patch foi gerado.
2. Abra **Instalar.command**, autorize no Terminal e aguarde a confirmação. Não desligue durante a troca.
3. Reinicie pelo SSD. Confira VP9 no Safari e no Chrome e repita os testes de hardware do pacote Acer 1. A validação de assinatura offline não garante que o macOS aceitará o driver em execução.
4. Para voltar à assinatura anterior, execute **Restaurar.command** do mesmo pacote e reinicie. Isso recupera a versão de teste, com a validade original. O backup fica em /Library/GPUBundles/.vp9-backup- seguido do identificador do patch.

O instalador verifica a EFI interna disk0s1, a âncora anterior e os hashes do driver. Troca apenas o Info.plist do AcerVP9Anchor e o bundle VA. Preserva config.plist, WhateverXe, SimpleHDA, TGLDmic e o backup do driver original. A troca entre EFI e APFS não é atômica entre volumes. Guarde o patch para reversão.

## Geração a partir do código no GitHub

Use macOS Intel com as ferramentas do Xcode. Obtenha [rcodesign 0.29.0](https://github.com/indygreg/apple-platform-rs/releases/tag/apple-codesign%2F0.29.0) para x86_64-apple-darwin. Na pasta tools/vp9-renew, execute como usuário normal:

```sh
/usr/bin/python3 -I generate.py /caminho/para/rcodesign ~/Desktop/Patch-VP9
```

O gerador confere o SHA-256 do assinador e dos arquivos de origem. Cria uma cadeia RSA exclusiva com raiz de 30 anos, intermediário de 25 anos e folha de 20 anos. A âncora concede confiança de plataforma em todo o sistema. Por isso as chaves privadas são temporárias e não entram no patch. O processo remove os arquivos temporários ao terminar normalmente. Guarde a pasta gerada em local privado. Ela contém um delta de assinatura e o identificador da partição. Não a publique.

Referências e créditos: [b00t0x/AMFIAnchor](https://github.com/b00t0x/AMFIAnchor/blob/main/Docs/Signing.md), [WhateverXe](https://github.com/b00t0x/WhateverXe), [rodgod-rr/XeVP9](https://github.com/rodgod-rr/XeVP9), [apple-codesign](https://github.com/indygreg/apple-platform-rs).

## Instalação nova · preparação offline

Extraia o [pacote Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/releases/tag/v0.9.0-enhanced-acer.1) e mantenha o driver original Graphics 0.4.6 em /Library/GPUBundles. Execute na pasta do gerador:

```sh
/usr/bin/python3 -I generate.py /caminho/para/rcodesign ~/Desktop/VP9-local --fresh ~/Downloads/WhateverXe-Enhanced-0.9.0-Acer1
```

Este modo cria um bundle assinado localmente, os dois arquivos G15VP9 e a AcerVP9Anchor.kext correspondente. Não instala nada. Não distribua a pasta de saída. Use uma EFI de teste e mantenha a âncora oficial do Graphics. Registre a nova AcerVP9Anchor.kext após AMFIAnchor.kext com ExecutablePath vazio e PlistPath Contents/Info.plist. Siga a [ordem do OpenCore](https://github.com/b00t0x/AMFIAnchor#install-with-opencore) e as [instruções de instalação e reversão Acer 1](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/v0.9.0-enhanced-acer.1/docs/ACER1.md), usando o bundle já assinado pelo gerador em vez de executar preparar-vp9.py novamente. A validade do certificado não garante compatibilidade com versões futuras do macOS.
