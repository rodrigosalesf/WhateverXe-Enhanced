# Acervo especial — macOS 26 Tahoe Intel
Consolidação da conversa de pesquisa de 09/12/2026. Projeto WhateverXe-Enhanced. Objetivo: usar um ambiente Tahoe x86_64 como referência comparativa para Xe-LP, sem confundir GPU virtual com hardware físico. Branch de pesquisa independente da kext principal.
## Como navegar
- [Acer 46A3 · XeGfx Shared, Managed R1, R2 e blit · 29/12/2026](evidencias/acer-xegfx-46a3/README.md) — [27 referências de estudo](evidencias/acer-xegfx-46a3/REFERENCIAS.md) · encerrado sem integração
- [Acer físico · kit CI894 sobre kext CI885 · 16/12/2026](evidencias/acer-ci894/README.md)
- [Catálogo comentado de fontes sobre GPUs Intel, Metal e vídeo](INTEL-METAL-REFERENCIAS.md) — 66 links organizados por pergunta de engenharia
- [GPUs Intel nos Macs e Metal](INTEL-GPUS-METAL.md) · [Protocolo Xe-LP 46A3 e análise de código](INTEL-METAL-VALIDACAO.md) — 16/12/2026
- [Histórico e decisões](HISTORICO.md)
- [Acervo HDMI — áudio digital Intel Xe-LP no Acer](HDMI-AUDIO-ACER.md) — pesquisa arquivada, desenvolvimento pausado (10/12/2026)
- [Resultados e interpretação](RESULTADOS.md)
- [Matriz de regressões e validação física](REGRESSOES.md)
- [Índice das execuções e artefatos](EXECUCOES.md)
- [Evidências extraídas dos logs](evidencias/)
- [Código do observatório original](../../../research/tahoe-intel-observatory/)
- [Testes funcionais](../../../research/tahoe-graphics-functional/)
- [Matriz de referência](../../../research/tahoe-regression-matrix/)
## Regra de evidência
Metadados instalados != drivers carregados != serviços ativos != capacidade anunciada != resultado funcional != confirmação no Acer. A GPU do GitHub é Apple Paravirtualized Graphics Device (não Intel Xe-LP física). Nenhum resultado autoriza declarar uma correção na kext sem validação física. Artefatos Actions têm retenção limitada; o acervo guarda JSON selecionado dos logs para consulta durável. Os ZIP originais e respectivos hashes permanecem na página de cada execução enquanto disponíveis.
