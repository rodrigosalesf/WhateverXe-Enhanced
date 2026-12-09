import http.server, json, pathlib, socket, subprocess, sys, threading, time, unittest, urllib.request, urllib.error

ROOT=pathlib.Path(__file__).resolve().parent
def call(base, path, data=None, method=None, timeout=20):
    req=urllib.request.Request(base+path, data=None if data is None else json.dumps(data).encode(), headers={"Content-Type":"application/json"}, method=method)
    try:
        with urllib.request.urlopen(req,timeout=timeout) as response:
            return json.load(response)
    except urllib.error.HTTPError as e:
        try: return json.load(e)
        except ValueError: return {"value":{"error":"http_error","message":str(e.code)}}
def outcome(reply):
    v=reply.get("value")
    if isinstance(v,dict) and "error" in v:
        return {"status":"error","error":v["error"],"message":str(v.get("message",""))[:500]}
    return {"status":"ok","value":v}
class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self,*args,**kwargs):super().__init__(*args,directory=str(ROOT),**kwargs)
    def log_message(self,*args):pass
def main(out):
    out.mkdir(parents=True,exist_ok=True)
    result={"browser":"Safari","scope":"local public EME capability checks only","protected_playback":"not_tested_no_authorized_asset","status":"not_started"}
    driver=pathlib.Path("/usr/bin/safaridriver")
    if not driver.is_file():
        result["status"]="driver_missing"
        (out/"safari-fairplay.json").write_text(json.dumps(result,indent=2));return
    with socket.socket() as s:
        s.bind(("127.0.0.1",0));port=s.getsockname()[1]
    endpoint="http://127.0.0.1:"+str(port)
    proc=subprocess.Popen([str(driver),"-p",str(port)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    sid=None
    try:
        for _ in range(30):
            try:
                if outcome(call(endpoint,"/status",timeout=2))["status"]=="ok":break
            except (OSError,ValueError):pass
            if proc.poll() is not None:raise RuntimeError("SafariDriver exited before readiness")
            time.sleep(0.3)
        session=call(endpoint,"/session",{"capabilities":{"alwaysMatch":{"browserName":"safari"}}},timeout=45)
        v=session.get("value",{})
        sid=v.get("sessionId") if isinstance(v,dict) else None
        if not sid:
            result["status"]="webdriver_session_unavailable"
            result["session_diagnostic"]=outcome(session)
            return
        caps=v.get("capabilities",{})
        result["browser_version"]=caps.get("browserVersion","unknown")
        with http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
            th=threading.Thread(target=server.serve_forever,daemon=True);th.start()
            try:
                path="/session/"+sid
                nav=outcome(call(endpoint,path+"/url",{"url":f"http://127.0.0.1:{server.server_port}/safari-fairplay.html"}))
                if nav["status"]!="ok":
                    result["status"]="navigation_error";result["diagnostic"]=nav;return
                for _ in range(40):
                    reply=outcome(call(endpoint,path+"/execute/sync",{"script":"return window.fairPlayReport || null;","args":[]},timeout=5))
                    if reply["status"]=="ok" and isinstance(reply["value"],dict):
                        result["status"]="observed";result["eme"]=reply["value"];break
                    if reply["status"]!="ok":
                        result["status"]="script_error";result["diagnostic"]=reply;break
                    time.sleep(0.5)
                else:result["status"]="probe_timeout"
            finally:server.shutdown()
    except (OSError,ValueError,RuntimeError) as e:
        result["status"]="automation_error";result["diagnostic"]=str(e)[:500]
    finally:
        if sid:
            try:call(endpoint,"/session/"+sid,method="DELETE",timeout=5)
            except (OSError,ValueError):pass
        proc.terminate()
        try:proc.wait(timeout=5)
        except subprocess.TimeoutExpired:proc.kill();proc.wait()
        (out/"safari-fairplay.json").write_text(json.dumps(result,indent=2,sort_keys=True)+"\n")
        print(json.dumps(result,indent=2,sort_keys=True))
class Tests(unittest.TestCase):
    def test_webdriver_error_not_observation(self):
        self.assertEqual(outcome({"value":{"error":"session not created","message":"automation disabled"}})["status"],"error")
    def test_success(self):
        self.assertEqual(outcome({"value":{"ready":True}})["status"],"ok")
if __name__=="__main__":
    if sys.argv[1:]==["--self-test"]:unittest.main(argv=[sys.argv[0]])
    else:main(pathlib.Path(sys.argv[1]))
