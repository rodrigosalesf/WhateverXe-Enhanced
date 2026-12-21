# Architectural Ascension Phase II — changelog experimental

## 0.9.0-phase2-exp1 — fail-closed, qualificação pendente

- **Recuperação:** preserva ambos os PRs abertos e traz a reprodução das dependências oficiais sem stub para build main, Debug e Release. Evidência e passes CPU ficam separados da build instalada 0.9.0.
- **Fontes de aplicações:** incorpora de forma seletiva as fontes autorais de GPE 52690b8 (Motion/Core/XePlayer), licenças e scripts. Não é uma nova aplicação instalada, não é um novo decoder dedicado nem promete Metal 3.
- **WEXGraphics:** adiciona biblioteca dinâmica de comandos/pools/cache PSO/tickets e probe compiláveis. O quad direct simples foi executado com preenchimento correto; instâncias e outros backends permanecem não qualificados. Isto é implementação em progresso, não as cinco evoluções funcionais prometidas.
- **Motion Core/XePlayer:** há construtor/branch opt-in e ligação dinâmica verificada por scripts. A instrumentação do pool reportou reaproveitamento e devolução, mas o teste A/B não demonstrou saída idêntica. Observe claramente o vazio em módulos, falhas de A/B e a ausência de validação UI/vídeo.
- **Driver:** sem patch Phase II, sem modificação de memória/validação/assinaturas. Reprograma apenas evidências históricas, não aplica novos binários ao sistema. Nenhuma melhoria de frame pacing, energia, OS ou kernel deve ser atribuída a este experimento.

**Aviso:** não selecionar como RC, não incluir numa nova build “qualificada” do kext, não ativar a opção pooled em production media. O trabalho remanescente está em [arquitetura](ASCENSION-PHASE-II-ARCHITECTURE.md) e [limitações](ASCENSION-PHASE-II-LIMITATIONS.md).
