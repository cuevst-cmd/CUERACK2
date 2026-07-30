import WebKit
import Cocoa

class WebDelegate: NSObject, WKNavigationDelegate {
    var webView: WKWebView!
    
    func start() {
        let config = WKWebViewConfiguration()
        webView = WKWebView(frame: .zero, configuration: config)
        webView.navigationDelegate = self
        
        let url = URL(fileURLWithPath: "/Users/jerryvolpe/Documents/CUERACK/web_ui/index_inline.html")
        webView.loadFileURL(url, allowingReadAccessTo: url.deletingLastPathComponent())
    }
    
    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        // Wait a tiny bit for JS to run, then get inner text
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.0) {
            webView.evaluateJavaScript("document.body.innerText") { (result, error) in
                if let text = result as? String {
                    print(text)
                }
                if let error = error {
                    print("EVAL ERROR: \(error)")
                }
                exit(0)
            }
        }
    }
    
    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) {
        print("FAIL: \(error)")
        exit(1)
    }
}

let app = NSApplication.shared
let delegate = WebDelegate()
delegate.start()
app.run()
