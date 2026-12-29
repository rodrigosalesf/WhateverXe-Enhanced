# Controle de visibilidade no A/B

A rodada parcial perdeu a janela de ensaio quando o macOS mudou de Espaço ao trazer os Ajustes à frente. Antes da repetição, duas aberturas de controle completaram sem amostras ocultas. Nos doze blocos finais, o cliente exigiu que os Ajustes começassem fechados. A cena teve o próprio fundo, tamanho e posição constantes. A comparação não mede o conteúdo de outras janelas.

Estes trechos de Swift documentam a coleta. A [vista de ensaio](ensaio/Cena.swift) está separada da lógica de abertura dos Ajustes. O cliente descartava a cena se perdesse a visibilidade em qualquer chamada ou recebesse uma oclusão durante a medição.

## Preparação da janela

```swift
    override init() {
        let screen = NSScreen.screens.first!
        let rect = CGRect(x: screen.frame.midX - 360, y: screen.frame.midY - 210, width: 720, height: 420)
        window = NSWindow(contentRect: rect, styleMask: [.borderless], backing: .buffered, defer: false)
        super.init()
        window.collectionBehavior = [.canJoinAllSpaces, .stationary, .fullScreenAuxiliary, .ignoresCycle]
        window.hidesOnDeactivate = false
        window.level = .floating
        NotificationCenter.default.addObserver(self, selector:#selector(occlusionChanged(_:)),
            name:NSWindow.didChangeOcclusionStateNotification, object:window)
        NSWorkspace.shared.notificationCenter.addObserver(self, selector:#selector(spaceChanged(_:)),
            name:NSWorkspace.activeSpaceDidChangeNotification, object:nil)
        window.isOpaque = true
        window.hasShadow = false
        window.contentView = NSHostingView(rootView: TestScene(clock: clock))
    }
```

## Mudanças de oclusão e Espaço

```swift
    @objc func occlusionChanged(_ note: Notification) {
        guard measuring else { return }
        if !window.occlusionState.contains(.visible) { lostVisibility = true }
        event("occlusion")
    }
    @objc func spaceChanged(_ note: Notification) {
        guard measuring else { return }
        spaceNotifications += 1
        event("space")
    }
```

## Relógio e entrega ao cliente

```swift
    @objc func tick(_ link: CADisplayLink) {
        arrivals.append(CACurrentMediaTime())
        if window.occlusionState.contains(.visible) { activeTicks += 1 }
        else { hiddenTicks += 1; lostVisibility = true }
        times.append(link.timestamp)
        targets.append(link.targetTimestamp)
        clock.step += 3
    }
```

Os intervalos entre valores de `timestamp` e os intervalos entre chamadas de `CACurrentMediaTime()` usam observações diferentes. A [sondagem](ensaio/analise/Poll.c) registra cada mudança observada no contador global. O [comparador](ensaio/analise/Compare.c) converte cada PNG para sRGB antes de calcular as diferenças, inclusive nas regiões de vidro, material e sobreposição.

[Blocos e visibilidade](../dados/blocos.csv) · [Imagens da cena](../imagens/) · [Índice do estudo](../README.md)
