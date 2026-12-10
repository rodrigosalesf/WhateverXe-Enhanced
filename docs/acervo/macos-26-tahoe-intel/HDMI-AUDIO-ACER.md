# Acervo HDMI — áudio digital Intel Xe-LP no macOS 26 Tahoe

**Data:** 10/12/2026 · **Estado:** pesquisa arquivada / desenvolvimento pausado a pedido do mantenedor.  
**Escopo:** HDMI físico do Acer Aspire 5 A515-57, com WhateverXe-Enhanced, AppleALC, SimpleHDA e TGLDmic-Enhanced. DP/USB-C é referência comparativa, não qualificação do HDMI nativo. Este documento não autoriza ativação, compilação ou alteração da EFI.

## 1. Evidência física do Acer (Linux)

Origem: coleta local `hardware.zip`, arquivos `Hackintosh_Kext_Tuning/codec#2`, `Hackintosh_Kext_Tuning/03_audio_codec_e_pinouts.txt` e `relatorio_hardware_maximo_sudo.txt`. Apenas fatos técnicos selecionados são registrados; o arquivo bruto, tabelas ACPI e identificadores privados não são publicados.

| Item | Observação |
|---|---|
| CPU | Core i5-12450H |
| GPU | Intel Alder Lake-P GT1, 8086:46A3 rev 0C, PCI 00:02.0 |
| Controlador HDA/SST | 8086:51C8 rev 01, classe 0401, PCI 00:1f.3 |
| Codec digital | Intel Alderlake-P HDMI, 0x8086281C, endereço 2 |
| Subsistema do codec / revisão | 0x80860101 / 0x100000 |
| Estado do AFG na coleta | D0, Clock-stop-OK |
| Conversores | Até 8 canais; PCM 32/44,1/48/88,2/96/176,4/192 kHz; 16/24/32 bits; PCM/AC3 anunciados |
| Pinos digitais | 0x04, 0x06, 0x08, 0x0A–0x0F; HDMI/DP |
| ALSA | sof-hda-dsp: HDMI1 (device 3), HDMI2 (4), HDMI3 (5) |
| HDA analógico | Realtek ALC256, endereço 0 |

Trechos técnicos da coleta:
```text
sof-audio-pci-intel-tgl 0000:00:1f.3: bound 0000:00:02.0 (ops intel_audio_component_bind_ops [i915])
sof-audio-pci-intel-tgl 0000:00:1f.3: hda codecs found, mask 5
```
Mask 5 = bits 0 e 2. Isso comprova enumeração Linux e integração HDA/i915, não reprodução HDMI audível, sink conectado, pino ativo ou funcionamento no macOS. Os formatos acima são capacidades dos conversores, não do monitor. Nenhum mapeamento físico Acer foi comprovado.

## 2. Referências com resultados experimentais

| Fonte | Plataforma | Resultado relatado | Limites |
|---|---|---|---|
| [Issue #124, atualização funcional](https://github.com/b00t0x/WhateverXe/issues/124#issuecomment-6916043364) | Dell XPS 17 9720, ADL 46A6, **281C**, Tahoe | Áudio audível USB-C/DP, display sleep/wake | Replug exige reboot; outro conector, outra máquina |
| [Commit jkbuha 94b8fb6](https://github.com/jkbuha/WhateverXe-contrib/commit/94b8fb60da84079d33e33ace2134d4a9d28cc88a) | Mesmo XPS | Módulo opt-in, 682 linhas, 225/225 testes CPU relatados | Não é qualificação do Acer; ABI e rotas específicas |
| [Issue #283](https://github.com/b00t0x/WhateverXe/issues/283) e [requisitos](https://github.com/b00t0x/WhateverXe/issues/283#issuecomment-7394025016) | Dell G15 5530, RPL-HX A78B, **2818**, Tahoe | Vídeo e áudio USB-C→HDMI, replug e reboot relatados | Um adaptador/TV; PG3 mantido ativo; não testado extensivamente |
| [Issue #181](https://github.com/b00t0x/WhateverXe/issues/181) | TGL-H35 9A49, 2812 | Wells ativos, clock aparentemente correto, ELD inválido, sem codec registrado | Contraexemplo: energia ou propriedades IORegistry sozinhas não bastam |

O commit 94b8fb6 é a referência primária por usar o mesmo codec 281C e controlador 51C8. O trabalho de gupaixao (#283) complementa com gerenciamento de energia, eventos e recuperação. Não transplantar offsets, pinos, DDI, políticas de modeset ou binários do Dell para o Acer sem validação. A primeira versão da issue #124 descrevia falha; a atualização posterior relata sucesso parcial. A cronologia importa.

### Observações do caminho upstream
- Inicialização do codec antes da sondagem AppleHDA; a ordem real varia entre plataformas.
- O framebuffer doador pode deixar a indicação de áudio desativada apesar de EDID válido; a propriedade audio-codec-info não substitui inicialização física nem ELD.
- AppleHDA pode não reconhecer os codecs Gen12 em seus caminhos específicos; descoberta de widgets, conversores, pinos e capacidades precisa ser validada.
- Seleção de porta/pino pelo estado gráfico real; não usar o índice do framebuffer como identidade física.
- ELD derivado do EDID validado e InfoFrame adequado ao transporte.
- O caso XPS não prova hotplug; o G15 demonstra uma solução diferente, não generalizada.
- [Discussão #124 sobre energia](https://github.com/b00t0x/WhateverXe/issues/124#issuecomment-6957386526): no XPS os wells já estavam ativos; a etapa determinante relatada foi habilitação antecipada do buffer de áudio. Em outra plataforma, manipulação dos wells fora do driver provocou travamentos e reprobe derrubou áudio analógico. Não assumir PG3 permanente como solução universal.

## 3. Linux como referência de semântica

- [i915 intel_audio.c](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/i915/display/intel_audio.c): interação display/HDA, ELD, clocks, energia e ciclo de vida.
- [i915 intel_display_power_map.c](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/i915/display/intel_display_power_map.c): domínios de energia por geração.
- [Linux HDA HDMI, referência histórica fixada](https://code.googlesource.com/linux/torvalds/linux/+/425af483523b76bc78e14674a430579d38b2a593/sound/pci/hda/patch_hdmi.c): descoberta, pinos, capacidade e pacotes.
- [Intel High Definition Audio Specification](https://www.intel.com/content/www/us/en/standards/high-definition-audio-specification.html): protocolo e semântica HDA.

O mapa de referência Intel TGL/ADL citado nas discussões é porta 0–8 → pinos 04, 06, 08, 0A, 0B, 0C, 0D, 0E, 0F. Todos os NIDs existem na coleta, mas o HDMI físico Acer ainda precisa ser correlacionado com VBT/DDI/transcoder e ELD real. Domínios lógicos Linux não equivalem automaticamente aos escopos PG do doador Apple. Verificar versão/semântica da fonte antes de implementar. Respeitar licenças: referência Linux para compreensão, não copiar código GPL para o módulo BSD sem análise de compatibilidade.

## 4. Estado real do nosso projeto em 10/12/2026

Branch de desenvolvimento consultada: [codex/ama-4k-next-generation-codecs](https://github.com/rodrigosalesf/WhateverXe-Enhanced/tree/codex/ama-4k-next-generation-codecs).

- [Importação original, documentação e limitações](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/codex/ama-4k-next-generation-codecs/upstream/jkbuha-hdmi-audio/README.md): código original preservado, não compilado/registrado como módulo ativo.
- [Payload HDMI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/codex/ama-4k-next-generation-codecs/WhateverXe/kern_hdmi_audio_payload.hpp): EDID/ELD e preparação de áudio em contrato offline.
- [Probe somente leitura](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/codex/ama-4k-next-generation-codecs/tools/hdmi_audio_probe.py) e [auditoria ABI](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/codex/ama-4k-next-generation-codecs/tools/hdmi_audio_abi.py).
- Documentação também registra admissão de rota, época de conexão, preparação DIP e transação/rollback em backend simulado. Não são hardware ativo.
- [CI #85](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/46006632188): símbolos framebuffer encontrados em doador fixado, AppleHDA/Controller indisponíveis ou não suportados; audit exit 1, kernel_activation_authorized=false.
- O README de importação ainda aponta Sequoia 15.8.3. A meta atual é Tahoe 26.7.3 (25G342). Não presumir compatibilidade ABI.
- [Power bridge](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/main/WhateverXe/kern_display13_power_bridge.hpp): contabilização de referências nativas hierárquicas, a ser respeitada caso haja integração futura.

## 5. Relação com TGLDmic e áudio analógico

A [TGLDmic-Enhanced](https://github.com/rodrigosalesf/TGLDmic-Enhanced) usa Intel SST/SOF IPC3 e captura DMA para expor o microfone via HAL CoreAudio. AppleALC/SimpleHDA atendem áudio analógico. O áudio HDMI requer coordenação entre framebuffer, codec digital 281C e AppleHDA. Compartilham o controlador 51C8, mas o caminho HDMI não é o caminho DMIC e não pressupõe novo firmware SOF.

Aproveitar experiência com inicialização sob demanda, propriedade de recursos, sincronização, liberação de energia, isolamento de DMA e coexistência. Não reinicializar indiscriminadamente o controlador compartilhado nem interromper os engines ALC256/DMIC. A versão do SimpleHDA e AppleHDA efetivamente carregada no Acer precisa ser inventariada na retomada.

## 6. Plano arquivado para retomada (não executar agora)

1. Baseline somente leitura: EDID/ELD do sink HDMI com áudio, mapa PCI/VBT, DDI/pino/transcoder, sequência de enumeração, versões/hashes dos binários efetivamente carregados, consumo e áudio interno/DMIC.
2. Qualificar ABI e propriedade dos recursos no Tahoe alvo. Diferenciar presença de codec, respostas válidas, descoberta e publicação do engine; registrar bloqueios reais.
3. Integrar módulo opt-in ao WhateverXe respeitando gerenciamento de energia nativo e ciclo de vida. Inicialização antecipada, descoberta do codec 281C, rota e capacidades verificadas. Não forçar power wells por fora do driver, nem manter PG3 indefinidamente por padrão.
4. Conectar contratos EDID→ELD, rota, payload HDMI e DIP existentes a backend real somente após validação. Não reutilizar pacote DP como HDMI.
5. Primeira meta física: PCM estéreo 48 kHz, som audível via HDMI nativo, sink capaz de áudio. Depois testar boot conectado/desconectado, repetidos replugs, mudança de modo, sleep/wake, reprodução prolongada e coexistência ALC256/DMIC.
6. Verificar regressões: painel interno, aceleração/Metal existente, vídeo HDMI, consumo idle/playback/desconectado, estabilidade e recuperação por EFI de backup. Só ampliar canais/formatos após o primeiro marco.

### Critérios de conclusão
- Codec 281C responde no endereço confirmado; rota física única, ELD coerente com sink, engine de reprodução real, som audível confirmado no Acer.
- Sem regressão no áudio interno, microfone, gráficos, energia e suspensão; sem panic em reconexão.
- Build DEBUG/RELEASE e testes host são necessários, mas nunca equivalem à reprodução física.
- Propriedades, flags, mocks, logs positivos ou CI verde não contam como correção de áudio.
- Se falhar qualquer requisito, registrar separadamente evidência, hipótese e bloqueio, não declarar funcionalidade concluída.

## 7. Decisão

Pesquisa preservada; desenvolvimento HDMI **pausado**. Nenhuma alteração em kexts, EFI, releases ou prioridades correntes é solicitada por este registro. Recomendação futura: módulo dedicado dentro de WhateverXe-Enhanced, não uma nova kext independente por padrão. Reutilizar o estudo do codec 281C e os contratos já existentes; preservar a base funcional do Acer. Créditos: b00t0x, jkbuha, gupaixao, skmaiti2050, xhc07, colaboradores do WhateverXe, Intel, Linux DRM/ALSA, Acidanthera e projeto TGLDmic.
