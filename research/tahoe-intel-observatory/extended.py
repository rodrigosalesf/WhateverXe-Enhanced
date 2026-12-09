import collections, contextlib, html, http.server, json, pathlib, re, subprocess, sys, tempfile, threading, unittest
ROOT = pathlib.Path(__file__).resolve().parent

def run(args, timeout=45):
    try:
        p = subprocess.run(args, capture_output=True, timeout=timeout)
        return {"status":"ok" if p.returncode == 0 else "error","exit":p.returncode}, p.stdout.decode(errors="replace"), p.stderr.decode(errors="replace")
    except (OSError, subprocess.TimeoutExpired) as e:
        return {"status":type(e).__name__}, "", ""

def parse_eme(markup):
    match = re.search(r'<pre id="result">(.*?)</pre>', markup, re.S)
    if not match: return {"status":"missing_result"}
    try: return {"status":"observed", "result":json.loads(html.unescape(match.group(1)))}
    except ValueError: return {"status":"incomplete_result"}

def metal_standard(version):
    return ("macos-metal" if version.startswith("2.") else "metal") + version

def log_counts(raw):
    terms = ("framebuffer","display","windowserver","graphics","shutdown","restart","sleep","wake","handoff","color")
    return {term:sum(term in line.lower() for line in raw.splitlines()) for term in terms}

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs): super().__init__(*args, directory=str(ROOT), **kwargs)
    def log_message(self, *args): pass

def main(out):
    out.mkdir(parents=True, exist_ok=True)
    def save(name,obj): (out/name).write_text(json.dumps(obj,indent=2,sort_keys=True)+"\n")
    status, stdout, _ = run(["sysctl","-n","kern.boottime"])
    life = {"boot_time_query":status, "boot_time":stdout.strip(), "actual_shutdown":"not_tested", "physical_boot_logo":"not_observable_in_vm"}
    status, stdout, _ = run(["pmset","-g","cap"])
    life["power_capabilities"]={**status,"text":stdout.strip()}
    status, stdout, _ = run(["pmset","-g","log"],30)
    life["power_event_counts"]={**status,"counts":log_counts(stdout)}
    status, stdout, _ = run(["log","show","--last","10m","--style","compact","--predicate",'process == "WindowServer" OR (process == "kernel" AND (eventMessage CONTAINS[c] "framebuffer" OR eventMessage CONTAINS[c] "display"))'],40)
    life["graphics_log_counts"]={**status,"counts":log_counts(stdout),"scope":"last_10_minutes; lines, not event proof"}
    save("13-lifecycle.json",life)
    browser={}
    for app in ("Safari","Google Chrome","Firefox"):
        bundle=pathlib.Path("/Applications")/(app+".app")
        browser[app]={"installed":bundle.is_dir()}
    chrome=pathlib.Path("/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
    if chrome.is_file():
        with http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler) as server, tempfile.TemporaryDirectory() as profile:
            thread=threading.Thread(target=server.serve_forever,daemon=True); thread.start()
            try:
                status, stdout, _=run([str(chrome),"--headless","--no-first-run","--no-default-browser-check","--disable-background-networking","--user-data-dir="+profile,"--virtual-time-budget=8000","--dump-dom",f"http://127.0.0.1:{server.server_port}/eme.html"],60)
                browser["Google Chrome"].update({"invocation":status,"eme":parse_eme(stdout),"context":"fresh headless profile; no license, asset or key session"})
            finally: server.shutdown()
    else: browser["Google Chrome"]["eme"]={"status":"browser_missing"}
    browser["Safari"]["eme"]={"status":"not_tested_no_interactive_browser"}
    browser["Firefox"]["eme"]={"status":"not_tested"}
    save("14-browser-eme.json",browser)
    shader=ROOT/"kernel.metal"
    results={}
    with tempfile.TemporaryDirectory() as tmp:
        for version in ("2.0","2.1","2.2","2.3","2.4","3.0","3.1","3.2","4.0"):
            air=pathlib.Path(tmp)/"test.air"
            lib=pathlib.Path(tmp)/"test.metallib"
            air.unlink(missing_ok=True); lib.unlink(missing_ok=True)
            status, _, err=run(["xcrun","-sdk","macosx","metal","-std="+metal_standard(version),"-c",str(shader),"-o",str(air)],20)
            record={"compile":status,"diagnostic":err[:2000],"air_exists":air.is_file()}
            if status["status"]=="ok" and air.is_file():
                st,_,err=run(["xcrun","-sdk","macosx","metallib",str(air),"-o",str(lib)],20)
                record["link"]={**st,"metallib_exists":lib.is_file(),"diagnostic":err[:2000]}
            results[version]=record
    save("15-offline-msl.json",results)

class Tests(unittest.TestCase):
    def test_macos_msl_2_standard(self):
        self.assertEqual(metal_standard("2.0"), "macos-metal2.0")
        self.assertEqual(metal_standard("2.4"), "macos-metal2.4")
    def test_modern_msl_standard(self):
        self.assertEqual(metal_standard("3.2"), "metal3.2")
        self.assertEqual(metal_standard("4.0"), "metal4.0")
    def test_eme_accepted(self):
        self.assertEqual(parse_eme('<pre id="result">{&quot;eme&quot;:true}</pre>')["result"], {"eme":True})
    def test_eme_pending_not_success(self):
        self.assertEqual(parse_eme('<pre id="result">pending</pre>')["status"],"incomplete_result")
    def test_counts(self):
        self.assertEqual(log_counts("display\nDISPLAY framebuffer\n")["display"],2)
    def test_command_error(self):
        self.assertNotEqual(run(["/nonexistent-observatory-tool"])[0]["status"],"ok")
if __name__=="__main__":
    if sys.argv[1:]==["--self-test"]: unittest.main(argv=[sys.argv[0]])
    else: main(pathlib.Path(sys.argv[1]))
