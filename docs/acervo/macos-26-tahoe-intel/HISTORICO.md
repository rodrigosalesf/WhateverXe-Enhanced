# Histórico da conversa e decisões
1. Usuário propôs estudar Tahoe Intel no GitHub e coletar evidências sobre comunicação do driver com o sistema. Criada branch research/tahoe-intel-graphics-observatory.
2. Execução 1: ambiente Intel validado, metadados e IOKit recuperados; compilação Swift falhou por assinatura antiga de Metal fill. Correção para Range<Int> e ampliação dos relatórios.
3. Execução 2: sucesso; blit, IOSurface e CoreImage CPU. Inventário virtual, sem decodificação HW anunciada.
4. Solicitação de DRM, FairPlay, Widevine, boot/desligamento (maçã vermelha), Metal 2/3/4. Execução 3: runtime MSL 9/9; erros de argumentos offline MSL 2.x e API inexistente VTIsHardwareEncodeSupported. Corrigidos argumentos e substituída consulta por sessão de encoder com hardware obrigatório.
5. Execução 4: sucesso; AIR/metallib 9/9, sessão FairPlay AVFoundation criada, encoder HW indisponível, Chrome timeout.
6. Solicitação de integração driver/sistema, áudio HDMI, HDMI, cor, energia, CPU/GPU e elementos de driver. Execução 5: sucesso; catálogo de 17 componentes, topologia IOKit, CoreAudio, conversão sRGB/P3, transferências compartilhadas, IOSurface e Widevine EME aceito no Chrome.
7. Solicitação FairPlay Safari. WebDriver executou mas não estabeleceu sessão; timeout; resultado inconclusivo. Execução geral 6 repetida por trigger existente e concluída.
8. Testes funcionais separados: renderização Metal BGRA/RGBA, IOSurface, CoreVideo NV12/BGRA, eventos compartilhados, WKWebView. Texturas comuns retornaram zeros na leitura direta, IOSurface correta; EME WebKit timeout.
9. Cruzamento com issues do upstream e relatos do usuário, priorizando Acer i5-12450H 8086:46A3. Matriz de regressões publicada. Teste staged readback confirmou renderização correta nos pontos amostrados; CoreImage HEIC 1080p/4K gerou e decodificou; Canvas 2D passou, WebGL 1/2 contexto perdido.
10. Usuário solicitou guardar a conversa em acervo especial. Esta é uma consolidação técnica, não uma transcrição literal. Nenhuma alteração na kext principal durante o laboratório.

## 29/12/2026 · XeGfx no Acer 46A3

O [histórico em 12 etapas](evidencias/acer-xegfx-46a3/HISTORICO.md) cobre a auditoria de 13 projetos, a reprodução da recusa BGRA8, o supervisor, as variantes Shared e Managed e o experimento de blit. A frente foi encerrada com o XeGfx ACI original restaurado. [Índice do estudo](evidencias/acer-xegfx-46a3/README.md)
