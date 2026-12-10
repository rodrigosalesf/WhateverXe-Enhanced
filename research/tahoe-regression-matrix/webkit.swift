import Foundation
import AppKit
import WebKit
@main
struct Probe {
    @MainActor static func main() {
        _ = NSApplication.shared
        let args = Array(CommandLine.arguments.dropFirst())
        let attached = args.count == 2 && args.last == "--window"
        var result: [String:Any] = ["status":"not_observed","context":"WKWebView graphics, not Safari",
                                   "window_attached": attached]
        if args.count == 1 || attached, let url=URL(string:args[0]),url.host=="127.0.0.1" {
            let config=WKWebViewConfiguration()
            config.websiteDataStore = .nonPersistent()
            let view=WKWebView(frame:NSRect(x:0,y:0,width:640,height:480),configuration:config)
            var window: NSWindow?
            if attached {
                let host = NSWindow(contentRect: view.frame, styleMask: [.titled],
                                    backing: .buffered, defer: false)
                host.contentView = view
                host.orderFrontRegardless()
                window = host
                result["window_visible"] = host.isVisible
            }
            defer { window?.orderOut(nil) }
            view.load(URLRequest(url:url))
            let deadline=Date().addingTimeInterval(25)
            var pending=false
            while Date()<deadline && result["status"] as? String != "observed" {
                if !pending && !view.isLoading {
                    pending=true
                    view.evaluateJavaScript("window.fairPlayReport || null") { value,error in
                        pending=false
                        if let value=value as? [String:Any], JSONSerialization.isValidJSONObject(value) {
                            result["status"]="observed";result["graphics"]=value
                        } else if let error=error { result["last_error"]=error.localizedDescription }
                    }
                }
                RunLoop.current.run(until:Date().addingTimeInterval(0.2))
            }
            if result["status"] as? String != "observed" {result["status"]="timeout_or_unavailable"}
        }
        if let data=try? JSONSerialization.data(withJSONObject:result,options:[.prettyPrinted,.sortedKeys]) {FileHandle.standardOutput.write(data);print()}
    }
}
