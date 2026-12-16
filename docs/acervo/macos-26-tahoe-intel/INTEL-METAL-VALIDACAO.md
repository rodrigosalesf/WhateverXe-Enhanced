# Validação de Metal e vídeo na 46A3

[Estudo das famílias Intel](INTEL-GPUS-METAL.md) · [Índice](README.md) · [Matriz de regressões](REGRESSOES.md)

**Revisão documental de 16/12/2026.** Referência [CI880](https://github.com/rodrigosalesf/WhateverXe-Enhanced/actions/runs/49711988209) e fotografia do [PR #106](https://github.com/rodrigosalesf/WhateverXe-Enhanced/pull/106) em [33927c2](https://github.com/rodrigosalesf/WhateverXe-Enhanced/commit/33927c25659cf0fc8407b97443309dbc5756840d). Os testes abaixo são propostas. Os links de código apontam para a revisão analisada mesmo se a branch evoluir.

## 1. Primeira correção sugerida • identidade do dispositivo

O [launcher](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_lab.sh#L5-L16) extrai o primeiro ID listado. O [teste de recursos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L200) usa MTLCreateSystemDefaultDevice(). Já o [teste de vídeo](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_probe.swift#L1115) procura o registryID recebido. Esses critérios podem selecionar GPUs diferentes, especialmente no Mac com Radeon. Mesmo com uma só GPU, a sessão de vídeo pode selecionar software.

**Mudança de maior valor antes de novos benchmarks.** Tornar o ID obrigatório nos processos comparados. Não usar o primeiro dispositivo como substituto silencioso. Registrar a GPU efetiva do decodificador em separado. Identificadores de registro pertencem à execução do sistema, não são o PCI ID 0x46A3. Resolver de novo após reiniciar.

Exemplo de instrumentação Swift para incorporar à sonda, sem alteração da kext. Conferir disponibilidade no SDK de destino. Não compilado neste estudo.

```swift
import Foundation
import Metal
import VideoToolbox

func inspect(_ session: VTDecompressionSession, metal: MTLDevice) {
    func read(_ key: CFString) -> NSNumber? {
        var raw: Unmanaged<CFTypeRef>?
        let status = VTSessionCopyProperty(session, key: key,
                                          allocator: nil, valueOut: &raw)
        if status != noErr {
            print("property", key, "OSStatus", status)
            return nil
        }
        return raw?.takeRetainedValue() as? NSNumber
    }
    let hw = read(kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder)
    let id = read(kVTDecompressionPropertyKey_UsingGPURegistryID)
    print("Metal", metal.name, metal.registryID, "VT hardware", hw as Any,
          "VT registryID", id as Any)
    if hw?.boolValue == true, let gpuID = id?.uint64Value, gpuID != 0 {
        print("sameGPU", gpuID == metal.registryID)
    } else {
        print("GPU attribution unavailable")
    }
}
```

O tipo importado de valueOut pode variar com o SDK. No caminho já usado pelo projeto, manter a conversão de propriedade e o tratamento de ownership de [metal_probe.swift](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_probe.swift#L965-L991). Executar após o primeiro quadro válido e repetir se a sessão for recriada. Não atribuir um decoder físico pela simples presença de um ID.

- [RequireHardwareAcceleratedVideoDecoder](https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requirehardwareacceleratedvideodecoder) solicita hardware obrigatório. Se falhar, guardar OSStatus e abrir o controle de software em outra sessão.
- [UsingHardwareAcceleratedVideoDecoder](https://developer.apple.com/documentation/videotoolbox/kvtdecompressionpropertykey_usinghardwareacceleratedvideodecoder) consulta o caminho selecionado. Distinguir falso, verdadeiro e indisponível.
- [UsingGPURegistryID](https://developer.apple.com/documentation/videotoolbox/kvtdecompressionpropertykey_usinggpuregistryid) permite consultar a identidade quando exposta. Comparar com o MTLDevice da conversão no mesmo boot.
- [RequiredDecoderGPURegistryID](https://developer.apple.com/documentation/videotoolbox/kvtvideodecoderspecification_requireddecodergpuregistryid) oferece uma condição adicional de ensaio se suportada. Primeiro medir a seleção natural. Uma sessão forçada que falha não invalida a sessão natural. IDs diferentes sugerem investigar transferências, sem comprovar cópia.

## 2. Auditoria dos experimentos Metal

| Ponto observado | Lacuna e teste recomendado |
|---|---|
| [MSL explícito na sonda](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_probe.swift#L70) e [nos recursos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L46) | Rodar o mesmo kernel com versão padrão e 2.3. Salvar hash da fonte, opções, erro de biblioteca, erro de pipeline e saída. Um kernel trivial pode não exercitar nenhuma construção exclusiva da linguagem. |
| [Arquivo binário](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L54-L60) | O caminho cria e consome o arquivo em memória. Para provar persistência, serializar, encerrar, reabrir em outro processo na mesma GPU e usar [failOnBinaryArchiveMiss](https://developer.apple.com/documentation/metal/mtlpipelineoption/failonbinaryarchivemiss). Usar função diferente como controle negativo. Ver [fluxo da Apple](https://developer.apple.com/documentation/metal/creating-binary-archives-from-device-built-pipeline-state-objects). |
| [Comandos indiretos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/metal_features.swift#L102-L110) | Comparar dispatch direto e indireto com os mesmos buffers. Verificar limites, recursos referenciados e leitura dos resultados. Uma falha de ICB não encerra a investigação do dispatch direto. |
| [Nove modos](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_lab.sh#L9-L20) | Gerar uma linha por recurso com compilação, criação, submissão, conclusão, validação e motivo de ausência. Um erro anterior à submissão pode ser registrado sem reprovar a execução geral. |
| [Vídeo opcional](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_lab.sh#L21-L40) | O script permite certos erros de VP9 e AV1. Classificar separadamente arquivo, trilha, configuração, sessão, callback, pixel e apresentação. CI verde não equivale a codec aprovado. |
| [Isolamento GGTT](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/WhateverXe/kern_display13_fb_sysmem.hpp#L67) | Antes de publicar e [ao remover](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/WhateverXe/kern_display13_fb_sysmem.hpp#L124), verificar colisão com página scratch, perda de ownership e backing alterado. Medir separadamente a varredura de 16.384 entradas da janela de 64 MiB. O custo é de liberação, não necessariamente por frame. |
| [Máscaras VCS/VECS](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/WhateverXe/kern_xelp_video_irq.hpp#L105) | Medir quantas escritas foram evitadas e se o progresso se mantém. Conferir leituras ambíguas e interrupções concorrentes. Não generalizar a otimização a registradores de reconhecimento de interrupção. |

## 3. Sequência mínima para localizar a primeira falha

| Ensaio | Controle | Critério e decisão |
|---|---|---|
| A · Identidade | VM, Mac Intel, Acer em grupos separados | Guardar modelo, build, versões, registryID, famílias, hasUnifiedMemory, GPU e tela selecionadas. Sem dispositivo elegível, encerrar apenas a trilha física. |
| B · Compute e render | Padrão determinístico, CPU de referência e render offscreen | Comparar todos os elementos inteiros. Para pixels normalizados declarar tolerância e arredondamento antes do teste. Repetir 67×67 e 1920×1080 para testar bordas. |
| C · Transferência | Mesma imagem via blit, IOSurface e leitura direta quando legal | Se só uma leitura falhar, revisar storage, sincronização e stride. Para NV12/P010 usar dimensões válidas de 4:2:0. |
| D · Decode | Mesmo arquivo com software e hardware obrigatório, sem shader | Registrar hash, codec, perfil, quadros esperados, callbacks, timestamps, tipo de pixel e seleção VT. Não aceitar bytes zerados como quadro válido. |
| E · Conversão | NV12/P010 da etapa D e padrões sintéticos | Comparar Y e UV com referência e depois RGB. Medir cópias, memória e espera. Evitar usar o mesmo algoritmo defeituoso nas duas referências. |
| F · Apresentação | Janela e tela cheia, primeiro sem HDMI | Ordenar por PTS, medir quadros apresentados, atrasados, repetidos e descartados. Um arquivo marcado 60 fps processado sem relógio não comprova 4K60. |
| G · Regressão | Baseline CI880 e candidata, com os mesmos outros componentes | Testar vídeo, render, ambos e retomada. Comparar consumo, estabilidade e qualidade. Interromper em reset, corrupção ou perda de imagem. Manter EFI conhecida disponível. |

Um clipe 4K60 de 12 quadros corresponde a **0,2 s**. Serve para verificar abertura e primeiros pixels. Para desempenho, usar aquecimento separado, ao menos três repetições alternadas de 60 s e ensaio prolongado de 10 min na candidata. Distinguir 60 de 59,94 Hz. O orçamento de 16,67 ms vale para cadência de 60 Hz. Com trabalho sobreposto, latência individual pode superar um intervalo sem reduzir a vazão. No painel 1080p medir **fonte 4K e saída 1080p**. Para alegar saída 4K60, verificar o modo físico em tela apropriada.

Registrar mediana e p95/p99 dos intervalos de apresentação, memória máxima e energia por quadro apresentado. Medir CPU, GPU e duração total separadamente com [ferramentas Metal do Xcode](https://developer.apple.com/documentation/xcode/monitoring-your-metal-apps-graphics-performance) quando disponíveis. Potência de pacote inclui outros componentes. Manter brilho, energia, temperatura, resolução e aplicativos equivalentes. Não converter tempo de shader diretamente em autonomia.

## 4. Como reaproveitar código sem confundir plataformas

- [i915, documentação do kernel](https://docs.kernel.org/gpu/i915.html) e [GGTT no Linux 6.12](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_ggtt.c) ajudam a revisar mapeamento, ciclo de vida e página scratch. Uma releitura correta da tabela não demonstra invalidação de TLB.
- [Interrupções GT](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/i915/gt/intel_gt_irq.c) servem para comparar a ordem de reconhecimento, seleção e progresso. Não copiar tempos fixos entre kernels.
- [Intel Media Driver](https://github.com/intel/media-driver), [libva](https://github.com/intel/libva) e [oneVPL](https://github.com/intel/libvpl) ajudam a separar capacidade, alocação e submissão de mídia. Exigir evidência de que o backend efetivamente processou o conteúdo.
- [WhateverXe-Enhanced, testes de mídia](https://github.com/rodrigosalesf/WhateverXe-Enhanced/blob/33927c25659cf0fc8407b97443309dbc5756840d/tools/media_compare.py) é o local para conferir qual variante foi escolhida. Separar os clipes de calibração dos clipes de avaliação. Arquivar resultados ruins e falhas junto dos melhores casos.

## 5. Registro para cada execução

```text
revisão | kext e pacote gráfico | macOS e SDK | máquina física ou virtual
GPU Metal e registryID | VT hardware e registryID | MSL | família | recurso
arquivo SHA-256 | codec e perfil | formato | matriz e faixa | PTS | tela e Hz
estágio alcançado | OSStatus ou erro Metal | pixels comparados | erro máximo
quadros recebidos, apresentados, atrasados e descartados | duração | p50/p95/p99
memória de pico | cópias | energia e condições | regressões | link para log
```

Classificar cada célula como passou, falhou, indisponível ou não executada. Separar resultados de VM, Mac de referência e Acer. O critério de avanço é o último estágio reproduzível no alvo, sem regressão dos controles anteriores.
