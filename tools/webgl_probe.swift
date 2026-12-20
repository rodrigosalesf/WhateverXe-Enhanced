// Load a local, generated WKWebView page and evaluate the paired JavaScript probe.
import AppKit
import Darwin
import Foundation
import WebKit

@MainActor
final class GraphicsProbe: NSObject, WKNavigationDelegate {
    let script: String
    var result: [String: Any]?

    init(script: String) { self.script = script }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        webView.evaluateJavaScript(script) { value, error in
            guard self.result == nil else { return }
            if error == nil, let payload = value as? [String: Any],
               JSONSerialization.isValidJSONObject(payload) {
                self.result = ["status": "observed", "graphics": payload]
            } else {
                self.result = ["status": "invalid-or-failed-evaluation"]
            }
        }
    }

    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) {
        result = ["status": "navigation-failed"]
    }

    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!,
                 withError error: Error) {
        result = ["status": "navigation-failed"]
    }

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        result = ["status": "web-content-process-terminated"]
    }
}

@main
struct WebGLProbe {
    @MainActor static func main() throws {
        guard CommandLine.arguments.count == 2 else {
            fputs("Usage: webgl_probe tools/webgl_probe.js\n", stderr)
            exit(2)
        }
        let script = try String(contentsOfFile: CommandLine.arguments[1], encoding: .utf8)
        _ = NSApplication.shared
        let delegate = GraphicsProbe(script: script)
        let configuration = WKWebViewConfiguration()
        configuration.websiteDataStore = .nonPersistent()
        let view = WKWebView(frame: NSRect(x: 0, y: 0, width: 64, height: 64),
                             configuration: configuration)
        view.navigationDelegate = delegate
        view.loadHTMLString("<!doctype html><meta charset=utf-8><title>Graphics probe</title>", baseURL: nil)
        let deadline = ProcessInfo.processInfo.systemUptime + 25
        while delegate.result == nil && ProcessInfo.processInfo.systemUptime < deadline {
            RunLoop.current.run(until: Date(timeIntervalSinceNow: 0.05))
        }
        var report = delegate.result ?? ["status": "observation-timeout"]
        report["schema"] = 1
        report["scope"] = "local WKWebView clear and readback"
        let data = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
        FileHandle.standardOutput.write(data)
        print()
        if report["status"] as? String != "observed" { exit(1) }
    }
}
