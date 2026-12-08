# Intel no macOS — acervo de referências e estudo de aplicabilidade

**Data:** 2026-12-08. **Escopo:** pesquisa documental, sem alteração de runtime. **Base de contexto:** CI726, `9333694955601a28289cd9b961a9822bbcdb65f0`. **Alvo:** Acer Aspire A515-57, i5-12450H, ADL-P Xe-LP 8086:46A3, macOS Tahoe 26.7.3 (25G342), eDP 1080p60, painel de 6 bits.

## 1. Proveniência e limites

Fonte fornecida pelo proprietário: “Referências e Documentação - Drivers Intel no macOS.md”. É um catálogo de links, não um manual de registradores nem prova de compatibilidade. Todos os endereços fornecidos são preservados no inventário abaixo. O estudo acrescenta fontes públicas primárias, distingue documentação de hipóteses e propõe perguntas para pesquisas futuras. A verificação externa nesta revisão foi amostral: artigo Intel de suporte macOS, documentação Apple DriverKit/I/O Kit, manual WhateverGreen, documentação Linux i915/Intel Display e índice Intel PRM; não é auditoria integral de todos os projetos ou versões vinculados.

A Intel direciona usuários de gráficos macOS aos mecanismos de atualização da Apple (artigo 000022440). Isso não implica suporte nativo Apple a Alder Lake. O download de um driver Windows/Linux não produz um driver macOS compatível. A documentação pública Apple descreve interfaces e modelos de drivers, não os offsets privados do acelerador AppleIntelTGL nem um contrato completo para implementar Metal em Xe-LP.

## 2. Inventário da fonte fornecida

### Apple: arquitetura de drivers

| Fonte | Uso proposto |
|---|---|
| [DriverKit](https://developer.apple.com/documentation/driverkit) | Comparação de arquitetura em espaço de usuário e ciclo de vida |
| [System Extensions](https://developer.apple.com/documentation/systemextensions) | Instalação e gerenciamento de extensões |
| [I/O Kit](https://developer.apple.com/documentation/iokit) | Interfaces públicas e comunicação com objetos IOKit; complementar com guia de kernel arquivado |
| [PCIDriverKit](https://developer.apple.com/documentation/pcidriverkit) | Modelo PCI, recursos, acesso e ciclo de vida; não equivale à pilha GPU Metal |
| [NetworkingDriverKit](https://developer.apple.com/documentation/networkingdriverkit) | Referência arquitetural de rede, não de GPU |
| [USBDriverKit](https://developer.apple.com/documentation/usbdriverkit) | Referência arquitetural USB |
| [AudioDriverKit](https://developer.apple.com/documentation/audiodriverkit) | Referência de áudio; pesquisa separada |
| [Segurança DriverKit](https://support.apple.com/guide/security/seca48c92d43/web) | Isolamento e segurança das extensões |

### Intel

- [Intel Graphics Drivers for macOS, artigo 000022440](https://www.intel.com/content/www/us/en/support/articles/000022440/graphics.html): política de distribuição pela Apple.
- [Intel Download Center](https://www.intel.com/content/www/us/en/download-center/home.html): identificação de pacotes e plataformas; não usar binários de outros sistemas como drivers macOS.
- [Intel ARK](https://ark.intel.com/): especificações do processador e plataforma; não substitui documentação de GPU.

### Comunidade: gráficos

- [WhateverGreen](https://github.com/acidanthera/WhateverGreen): estudar mecanismos de diagnóstico, framebuffer, conectores, DVMT, EDID, link eDP/DP e compatibilidade. Não carregar em paralelo nem portar patches sem verificar colisões com WhateverXe.
- [FAQ IntelHD](https://github.com/acidanthera/WhateverGreen/blob/master/Manual/FAQ.IntelHD.en.md): documentação do WhateverGreen hospedada no repositório Acidanthera, não documentação oficial Apple/Intel nem prova de compatibilidade com ADL-P.

### Comunidade: Wi-Fi e Bluetooth

- [OpenIntelWireless](https://openintelwireless.github.io/)
- [itlwm / AirportItlwm](https://github.com/OpenIntelWireless/itlwm)
- [IntelBluetoothFirmware](https://github.com/OpenIntelWireless/IntelBluetoothFirmware)
- [HeliPort](https://github.com/OpenIntelWireless/HeliPort)

Aplicabilidade indireta: modularidade, firmware, identificação PCI, interface de usuário e manutenção. Não são drivers gráficos e não habilitam a MediaTek MT7921 do Acer por serem drivers Intel.

### Comunidade: Ethernet

- [IntelMausi](https://github.com/acidanthera/IntelMausi)
- [AppleIGB](https://github.com/donatengit/AppleIGB)
- [AppleIGC](https://github.com/SongXiaoXi/AppleIGC)

Aplicabilidade indireta: padrões de gerenciamento de recursos, DMA, interrupções e recuperação, condicionados à revisão do código e licença. Não são substitutos para o controlador Realtek do alvo nem para o driver gráfico.

### CPU e energia

- [CPUFriend](https://github.com/acidanthera/CPUFriend): política de energia da CPU, não RPS/RC6 da GPU.
- [Intel Power Gadget](https://www.intel.com/content/www/us/en/developer/articles/tool/power-gadget.html): referência histórica de instrumentação; suporte ao Tahoe e ao alvo não demonstrado nesta revisão. Usar medições comparáveis já existentes no projeto antes de introduzir outra ferramenta.

### Configuração e infraestrutura

- [Dortania OpenCore Install Guide](https://dortania.github.io/OpenCore-Install-Guide/): ACPI, OpenCore, kexts e diagnóstico de boot.
- [Acidanthera](https://github.com/acidanthera): projetos e documentação complementares.

## 3. Complementos prioritários de pesquisa

| Fonte | Perguntas que pode ajudar a responder | Limite |
|---|---|---|
| [Intel Graphics PRM — índice](https://www.intel.com/content/www/us/en/docs/graphics-for-linux/developer-reference/1-0/overview.html) | Registradores, engines, comandos, memória e display | Selecionar geração e revisão; disponibilidade de documentação ADL-P específica não presumida |
| [Intel — localização dos PRMs](https://www.intel.com/content/www/us/en/support/articles/000101642/graphics.html) | Acesso ao catálogo oficial | Não é manual técnico por si só |
| [Linux i915](https://docs.kernel.org/gpu/i915.html) | GGTT, GEM, sincronização, recuperação, energia, render | Sem equivalência direta com ABI macOS |
| [Linux Intel Display](https://docs.kernel.org/7.2/gpu/intel-display/index.html) | KMS, pipes, planes, display power, watermarks e clocks | Fixar revisão de código aplicável ao hardware, não depender apenas da documentação corrente |
| [Linux Xe](https://docs.kernel.org/gpu/xe/) | Comparação de gerenciamento de memória, scheduler e arquitetura compartilhada de display | Não autoriza novo backend nem migração do driver |
| [I/O Kit Fundamentals — famílias](https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/IOKitFundamentals/Families/Families.html) | Matching, dependências, serviços e famílias | Documentação arquivada; conferir contratos atuais e donor |
| [I/O Kit Family Reference](https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/IOKitFundamentals/Families_Ref/Families_Ref.html) | IOGraphics e PCI; relações de objetos | Não valida offsets privados atuais |
| [Lilu](https://github.com/acidanthera/Lilu) | Hooks, matching de versões e preflight | Referência adicional indicada para revisão; não auditada integralmente aqui |
| [Apple XNU](https://github.com/apple-oss-distributions/xnu) | Locks, workloops, atomics, mapeamento, ciclo de vida | Referência adicional; conferir versão correspondente ao Tahoe |

## 4. Matriz de aplicação ao desenvolvimento atual

| Frente | Fonte de pesquisa | Pergunta verificável | Evidência necessária |
|---|---|---|---|
| Scheduler, CSB, RCS/BCS | PRM, i915, IOKit/XNU | A propriedade, ordenação e recuperação de contextos são coerentes? | Replay do incidente real, controles negativos, donor exato e teste físico |
| Energia | PRM, i915 | RPS, RC6, ForceWake e power wells preservam a política nativa? | Leituras comparáveis, residência, consumo, ausência de regressão |
| Display13 | PRM, Intel Display, WhateverGreen | MBUS/DBUF, CDCLK, WM_LINETIME, VBlank, scaler e superfícies mantêm os contratos de hardware? | Regressões de transição e readback, sem presumir FPS |
| Suspensão/eDP | Intel Display, IOKit, Dortania | A ordem de wake respeita energia, propriedade e restauração do painel? | Logs de ciclos, distinção entre display sleep e system sleep |
| Qualidade visual | PRM/Intel Display, estudos E6 | Dithering e integridade RGB são apropriados ao painel de 6 bits? | Comparação A/B física, registros, ausência de corrupção |
| Multimídia | PRM e donor, FAQ IntelHD | Encoder, decoder e compositor preservam seus contratos? | Medição específica de encoder H.264 e decodificação separada |
| Arquitetura e segurança | Apple IOKit, DriverKit, XNU | O ciclo de vida e os limites de acesso estão corretos? | Revisão do código, análise estática, sanitizers, controles negativos |

## 5. Diretrizes para uso do acervo

1. Identificar geração, device ID, stepping e versão do macOS; mapear apenas conceitos/registradores comprovadamente equivalentes.
2. Para cada achado, registrar URL, revisão/commit, arquivo, símbolo, licença, hipótese e limitação; distinguir documentação primária, código upstream, relato comunitário e evidência física.
3. Comparar com o código já existente antes de propor alteração; não repetir as correções CI720–CI726 (RPS, GGTT, H.264, MBUS/DBUF, HiDPI, WM, histórico CSB).
4. Reproduzir falhas em fixtures e controles negativos, preservar propriedade e limites; evitar copiar rotinas Linux, offsets privados ou MMIO sem validação.
5. CI verde não comprova operação da GPU nem benefício de desempenho. Qualificar no alvo antes de promover uma build.
6. Manter escopo principal: estabilidade do scheduler, energia, suspensão, eDP e fluidez/qualidade visual. Metal avançado continua suspenso; FairPlay permanece observação técnica, sem integração. DriverKit não constitui plano de migração nem solução demonstrada para o acelerador gráfico.
7. Respeitar licenças e créditos; conservar a base CI486 e evitar mudanças na EFI, releases e branch principal durante pesquisa.

## 6. Conclusão

A maior utilidade imediata do material fornecido é organizar referências de arquitetura macOS e práticas da comunidade. Para a Xe-LP, o maior ganho potencial de conhecimento vem dos PRMs Intel e do código/documentação Intel Display e i915, em conjunto com a inspeção do donor macOS e a validação física. Nenhuma melhoria de runtime é alegada por este documento. Este acervo é uma referência para os próximos trabalhos do Codex Cloud, não um novo roadmap de implementação.


## 7. Acervo de correções upstream e backlog de aceleração

- [Pesquisa upstream de 08/12/2026 — ACC-01 a ACC-16](UPSTREAM-ACCELERATION-RESEARCH-2026-12-08.md): evidências dos e-mails GitHub, fontes, commits, prioridades, dependências e critérios de aceitação; distingue patches implementados, candidatos e estudos suspensos.


## 8. Inventário upstream e auditoria visual (08/12/2026)

- [Inventário de issues, commits, PRs e releases](UPSTREAM-INVENTORY-2026-12-08.md) — 293 issues, 523 commits da branch principal, 17 PRs, 15 releases.
- [Auditoria de desempenho perceptível e qualidade — ACC-17 a ACC-32](UPSTREAM-VISUAL-PERFORMANCE-AUDIT-2026-12-08.md) — backlog complementar, evidências, limites e critérios comparativos com upstream.
