# Architectural Ascension Phase II — acervo textual e handoff de 21/12/2026

**Estado: experimental, sem RC ou novo driver.** Esta adição ao PR #118 publica as evidências desta sessão em Texto no Git, não os executáveis do ZIP de laboratório. O branch foi publicado em `56a07581c0cb70df81edb66aee2ca767844f08b4`; o run do workflow **Test and build terminou com sucesso**. O run `50886488062` (Job `157071405129`) é de build/teste de CPU, não de boot do kext nem de validação gráfica.

## Localização e escopo

O índice é uma navegação do acervo: `docs/research/evidence/ascension-phase-ii-2026-12-21/`.

| Conteúdo | Localização | O que permite conferir |
|---|---|---|
| Registros de validação nativa e das apps | `validation/`, `validation/apps/` | Direct simples PASS; instanced FAIL; A/B BGRA divergente e dívida de scheduler; logs de ligação a WEXGraphics |
| Toolchains e saídas do baseline | `build-logs/` | Debug/Release relativos ao `main` reproduzido; compilação do WEXGraphics; warnings e tratamentos não ocultos |
| Evidências CPU/binários | `validation/baseline-cpu-results.json`, `baseline-*-build-manifest.json`, `baseline-*-boot-stack.json` | 221 passes, 74 seleções opcionais omitidas; orçamento de stack não é teste de boot |
| Estudo R13 | `validation/r13-revalidation.json`, `archive-r13-*`, `r13-source-*` | readback RGBA original; contagens e contradição de cobertura documentadas; nenhum novo replay R13 foi executado |
| ICB, Binary Archives, private heaps | `recovery/CAPABILITIES.md`, `capabilities/` | rota pública bloqueada, diferenciação desses bloqueios e hipótese ainda não comprovada de causa-raiz |
| Handoff | `recovery/HANDOFF.md`, `recovery/phase2-status.md`, `recovery/RELATORIO.md` | fontes autorais, commits do acervo, critérios de promoção e lacunas |

As fontes estão versionadas nas pastas `native/` do repositório, os testes CPU em `tests/wex_architecture.py`, e os estudos anteriores em `docs/research/` (PRs #116/#117 preservados).

## Limites da acervo de texto

- O arquivo de evidência substitui caminhos pessoais absolutos por `<home>`, `<workspace>`, `<repository>` e `<local-archives>`; original bruto do ambiente permanece apenas local. Os JSONs foram reinterpretados por JSON para essa normalização; as linhas e os demais registros foram conferidos contra os valores e campos relevantes, não como prova criptográfica de stdout intacto.
- **Sem ZIP, sem binários universais do build, sem `.kext`, `.dylib`, `.a`, `.metallib`, Xcode `.build`, EFI, kexts de Apple, SDK/Lilu completos, credenciais ou chaves.** O pacote local integral citado no texto de handoff e o laboratório de testes não são homologados para uso em sistema. Extrair somente as fontes ou reproduzir em área nova.
- Logs de carregamento/dylib foram limpos apenas nos percursos locais; RUN timestamps não são certificação de continuidade em hardware. Quaisquer desempenhos e contagens permanecem restritos aos cenários originais.

## Prova de equivalência que ainda falta

Ambas instâncias devem desenhar regiões independentes com cores e geometria corretas. Com os dados originais, a primeira passa o direct trivial, a verificação instanced continua vermelha (cor do clear), e o A/B do Motion tem hashes diferentes. Sem resolver essas integralidade/sincronização/layouts e validar repeats intercalados, **não há benchmark Phase II válido nem N6 para o motor**. O código de GPU indirect/compactação existe apenas como trilho experimental sem qualificação e nunca ICB nativo. A ausência de Binary Archives, ICB e Metal 3 integral não deve se transformar numa alegação de suporte.

O baseline de main recompilou em 0.8.5/Compat 0.8.1, enquanto o ambiente instalado informa 0.9.0/Compat 0.8.1. Não substituir componentes instalados, não aplicar os artefatos do baseline, não executar um merge ou uma promoção automática. O procedimento de reverter está descrito em [limitações](ASCENSION-PHASE-II-LIMITATIONS.md); neste ciclo, a alteração foi só no Git, embora o usuário possa estar tratando da efetivação do PR separadamente.
