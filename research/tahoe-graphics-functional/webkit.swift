import Foundation
import AppKit
import WebKit
@main
struct Probe {
    @MainActor static func main() {
        _ = NSApplication.shared
        var result: [String:Any] = ["status":"not_observed","context":"WKWebView, not Safari","licensed_playback":"not_tested"]
        if CommandLine.arguments.count == 2, let url=URL(string:CommandLine.arguments[1]),url.host=="127.0.0.1" {
            let config=WKWebViewConfiguration()
            config.websiteDataStore = .nonPersistent()
            let view=WKWebView(frame:NSRect(x:0,y:0,width:640,height:480),configuration:config)
            view.load(URLRequest(url:url))
            let deadline=Date().addingTimeInterval(25)
            var pending=false
            while Date()<deadline && result["status"] as? String != "observed" {
                if !pending && !view.isLoading {
                    pending=true
                    view.evaluateJavaScript("window.fairPlayReport || null") { value,error in
                        pending=false
                        if let value=value as? [String:Any], JSONSerialization.isValidJSONObject(value) {
                            result["status"]="observed";result["eme"]=value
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
