# Architectural Ascension Phase II — estado da integração experimental

**Versão proposta: `0.9.0-phase2-exp1`. Não é um release candidate nem uma nova versão do driver.** O resultado tem componentes nativos compilados e executáveis, mas a aceitação funcional dos backends e da integração está inacabada. Nenhuma mudança da kext efetiva foi produzida nesta fase; não há build nova para instalar em `/Library/Extensions` ou EFI.

## 1. O que está verificado

| Observação | Evidência | Limite |
|---|---|---|
| PRs #116/#117 abertos; `main` em `d0065a4`, sem incorporação dos checkpoints | `gh pr view`, clone probabilizado no início da sessão | branch local preserva os dois pais |
| WhateverXe e Compat da baseline recompilam sem headers artificiais | `docs/research/ASCENSION-PHASE-II-BUILD.md`; `work/recovery/artifacts/{DEBUG,RELEASE}/` | o manifest de fonte declara 0.8.5 / 0.8.1; o sistema instalado informa 0.9.0 / Compat 0.8.1; não são o mesmo objeto |
| Baseline CPU: 221 aprovados, 0 falhas | `work/validation/baseline-cpu-results.json` | 74 seleções opcionais omitidas; `fully_executed=false`; não é de hardware |
| Fontes GPE originais e testes Color/P010 | `work/validation/baseline-motion.log`; `work/validation/apps/baseline-motion-host-final.log` | shader e core de 52690b8, não uma prova do novo motor; P010 SDR de entrada, não vídeo Main10 produzido nem encoder |
| WEXGraphics compila como biblioteca dinâmica e probe compila com API pública | commits `d11c357` e builder local; diário de build | compilação/reprodução limitada a Xcode 26.5 x86_64 desta máquina |
| Um quad direct é preenchido de vermelho `(255,0,0,255)` com 1 draw e status completed | `work/validation/lead-shader-smoke.log`, `work/validation/engine-smoke.log` | uma luz de correção, não equivalência geral entre materiais, caminhos e cargas |
| Motor de instâncias ainda não preserva duas instâncias verdes/azuis | `work/validation/lead-shader-verify3.log`, `lead-reverify.log` | falha de pixel: regiões ficam vermelhas do clear; drawCalls e `completed` não provam rasterização |
| `otool -L`, `codesign --verify --strict`, `nm -u` do XePlayer opt-in; despacho de `--help` | `work/validation/apps/verification.txt`, `work/validation/apps/wex-logs/` | confirma ligação/arranque, não uma sessão de vídeo qualificada |
| MotionCore opt-in e app WEXMotion opt-in compilaram e usam a biblioteca dinâmica | builder `native/scripts/build-apps.sh wex`, `work/build/apps/wex/` | A/B executado terminou no primeiro mismatch BGRA; pool ficou zerado no fim; sem qualificação |

## 2. Fronteira dos componentes

### Espaço de usuário e bibliotecas — implementação parcial

`native/WEXGraphics` é uma biblioteca Swift dinâmica, com APIs e objetos Metal reais: `GraphicsEngine`, fachadas `BufferPool`/`TexturePool`, `PipelineSpec`/`PipelineProxy`, `Command` e `CompletionHandle`, `DispatchRecord`. Mantém referências residenciais próprias; os planos não substituem a GPU. A descrição de APIs e cautelas está em [README nativo](../native/README.md).

- **Pipelines:** compilação de PSO real e tabela LRU em memória; constantes por `MTLFunctionConstantValues`; não há Binary Archives. Não existe uma qualificação integral de invalidação concorrente e de especialização nesta entrega.
- **Memórias:** subalocação de buffers shared em slabs, alinhamento, contadores, slots de textura private e readback. A sutileza de liberar/retomar e o estado dos blocos livres deve ser revisado antes de produção; o descarte de cache parcialmente transitado não deve ser considerado provado por testes de `--smoke`.
- **Sincronização:** entrada em fila própria e ticket baseado em conclusão/semaphore/shared event. O `wait()` não substitui expectativas de consumo assíncrono; não há ainda prova de fences/hazard decoding nem testes concorrentes prolongados. O veredito de A/B mostra que a vida útil do cut/recursos não pode ser declarada correta apenas por `inUse=0` ao final.
- **Scheduler:** policy simples de escolha por quantidade de pedidos. Não há ganho comprovado, adaptive fallback consertado, backpressure, filas paralelas, redução de overhead do kernel ou substituição do scheduler do sistema. `.automatic(.adaptive)` não deve ser vendido como medido; os backends forçados são os únicos exercitados.

`native/MotionCore` veio de GPE 52690b8 na estrutura funcional original. O adicional `MotionCore(device:library:graphics:)` tenta reutilizar texturas e o cut pela biblioteca; a API — encode e commit — é do host. As pirâmides e compute states continuam Metal direto. A configuração não é aplicada automaticamente no caminho antigo.

`native/XePlayer` preserva baseline AVFoundation/CPU decode e opção `--stream` + protocolo WXF1; nenhum decoder/encoder H.264/HEVC dedicado da Intel foi introduzido nesta fase. `--wex-graphics` corresponde a um pool no destino final e cut do Motion; o player não é um novo backend de decodificação. `native/Motion` preserva captura/seleção externa e processamento Metal (EASU/flow) originais; a opção pooled vive no core. **Não foram exercidas sessões de captura, Chrome ou AVKit com a variante Phase II; não há prova de frame pacing, redução de latência, energia ou sistema inteiro.**

### Driver — nenhuma alteração experimental nesta fase

O driver reprodutível e os artefatos do acervo GPE/NGA não foram instalados nem ativados. A build WhateverXe 0.9.0 carregada continua com hash observado `495a3b5f…` na EFI; o binário default Release recompilado tem outro hash porque é de source main 0.8.5 e outra configuração. Não há base para atribuir a mudança a uma kext desta fase. Nenhuma melhoria de scheduler/frame pacing do macOS pode ser inferida de kernels ou de um draw offscreen.

## 3. R13, ICB e Binary Archives

R13: amostras originais e imagens foram preservadas; 240 execuções foram revistadas, e matriz e comparações RGBA reproduzem 0 divergências e hashes. Recontagem de pixels vem do número de pixels por imagem, **não** deve ser confundida com a cobertura completa de regiões: cada imagem RGBA tem 65 536 pixels. A auditoria anterior sugere ler esse valor como a amostragem, não soma de todos os pixels de cada região. `work/validation/r13-revalidation.json` registra a soma 524 288 pixels. A caixa PPM e RGBA são equivalentes para o arquivo, mas os 4 bytes RGBA inalterados do alfa também precisam ser considerados na verificação real. A baseline direct final foi mais rápida que o GPU batching na distribuição reportada; o ganho histórico 3,60× vale contra replay GPU indireto, não contra direct.

A evidência de captura tem limites: strings/erros e APIs incompatíveis em R4/R7/R8/R9/R13. Alocação ICB nil e PSO de ICB com CompilerError são fenômenos distintos; Archive Code 4 indica ausência de arquitetura-alvo para archives. Não há causa raiz completa no firmware/hardware comprovada. Os nomes, presença de métodos e shaders MSL atuais não constituem conformidade Metal 3. Ver [capacidades](../../work/recovery/CAPABILITIES.md) e candidatos negativos. Esta fase não modificou driver, validação, assinatura nem isolamento de memória para forçar ICB.

## 4. Próximo corte funcional (não declarar concluído)

1. Isolar o emissor de instâncias com teste mínimo versus PSO compilado, fixar rasterização verde/azul e cores de material; zero discrepâncias nos bytes RGBA e cada região de prova (todas as regiões, sem amostrar como certificação).
2. Validar indexação, indirect de CPU/GPU, private heap e persistência dos limites; fechar o encoder corretamente em todos os erros; propagar falhas.
3. Corrigir a residência/reutilização da Motion (cut e texturas na Presentation) com fixture de input read-only e conclusão distinta; só depois executar uma A/B intercalada controlada.
4. Só então habilitar benchmark automatizado, obter JSON/CSV e matriz anti-regressão. Sem esse portão não há resultados de desempenho (N6), estabilidade (N7) ou sistema.
