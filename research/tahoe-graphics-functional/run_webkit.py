import http.server,json,pathlib,subprocess,sys,threading
root=pathlib.Path(__file__).resolve().parent
repo=root.parent/"tahoe-intel-observatory"
out=pathlib.Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
binary=pathlib.Path(sys.argv[2])
class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self,*a,**kw):super().__init__(*a,directory=str(repo),**kw)
    def log_message(self,*a):pass
with http.server.ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    try:
        p=subprocess.run([str(binary),f"http://127.0.0.1:{server.server_port}/safari-fairplay.html"],capture_output=True,timeout=50)
        (out/"webkit-stderr.txt").write_bytes(p.stderr)
        try:
            report=json.loads(p.stdout)
            report["exit"]=p.returncode
        except ValueError:report={"status":"invalid_or_missing_output","exit":p.returncode}
    except subprocess.TimeoutExpired:report={"status":"process_timeout"}
    finally:server.shutdown()
(out/"webkit.json").write_text(json.dumps(report,indent=2,sort_keys=True)+"\n")
print(json.dumps(report,indent=2,sort_keys=True))
