// Independent AppKit/AVKit source for a controlled capture replay.
import AppKit
import AVKit
import QuartzCore

@MainActor
private final class Pattern: NSView {
    private var tick = 0

    @objc func advance(_ link: CADisplayLink) {
        tick += 1
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        NSColor(calibratedRed: 0.10, green: 0.14, blue: 0.20, alpha: 1).setFill()
        bounds.fill()
        for index in 0..<16 {
            NSColor(hue: CGFloat(index) / 16, saturation: 0.7, brightness: 0.9, alpha: 1).setFill()
            let x = CGFloat((index * 31 + tick * 4) % 500)
            NSBezierPath(roundedRect: NSRect(x: x, y: CGFloat(index % 5) * 51 + 10, width: 32, height: 36),
                         xRadius: 5, yRadius: 5).fill()
        }
        ("Independent AppKit · 30 fps" as NSString).draw(at: CGPoint(x: 14, y: bounds.height - 30),
            withAttributes: [.foregroundColor: NSColor.white, .font: NSFont.systemFont(ofSize: 16)])
    }
}

@main
struct CaptureFixture {
    @MainActor static func main() {
        let app = NSApplication.shared
        app.setActivationPolicy(.regular)
        let rect = CGRect(x: 100, y: 100, width: 540, height: 300)
        let window = NSWindow(contentRect: rect, styleMask: [.titled, .closable],
                              backing: .buffered, defer: false)
        window.title = "WEX Independent Source"
        window.isReleasedWhenClosed = false
        var clock: CADisplayLink?
        var loop: AVPlayerLooper?
        if CommandLine.arguments.count == 2 {
            let playerView = AVPlayerView(frame: rect)
            playerView.controlsStyle = .none
            let player = AVQueuePlayer()
            let item = AVPlayerItem(url: URL(fileURLWithPath: CommandLine.arguments[1]))
            loop = AVPlayerLooper(player: player, templateItem: item)
            player.isMuted = true
            playerView.player = player
            window.contentView = playerView
            player.play()
        } else {
            let pattern = Pattern(frame: rect)
            window.contentView = pattern
            clock = window.displayLink(target: pattern, selector: #selector(Pattern.advance(_:)))
            clock?.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 30, preferred: 30)
            clock?.add(to: .main, forMode: .common)
        }
        window.makeKeyAndOrderFront(nil)
        app.activate(ignoringOtherApps: true)
        withExtendedLifetime((window, clock, loop)) { app.run() }
    }
}
