import json, pathlib, plistlib, re, subprocess, sys, tempfile, unittest

def run(args, timeout=20):
    try:
        p=subprocess.run(args,capture_output=True,timeout=timeout)
        return {"status":"ok" if p.returncode==0 else "error","exit":p.returncode},p.stdout.decode(errors="replace")
    except (OSError,subprocess.TimeoutExpired) as e:
        return {"status":type(e).__name__},""

def service_tree(raw):
    # Scoped, read-only IORegistry class inventory. No property dumps.
    nodes=[]
    for line in raw.splitlines():
        m=re.match(r"^([ |+\-]*)o\s+(.+?)\s+<class\s+([^,>]+)",line)
        if m:
            nodes.append({"depth_marker":len(m.group(1)),"class":m.group(3)})
    return nodes

def bundle_metadata(root):
    rows=[]
    for p in sorted(root.glob("*.kext")):
        if not re.search(r"Intel.*Graphics|IOGraphics|IOAccelerator|IOSurface|IOAudio|AppleHDA|AppleGraphics|AppleGFX|AppleParavirt|IOReport",p.name,re.I):continue
        row={"bundle":p.name,"kind":"installed_metadata_only"}
        for f in (p/"Contents/Info.plist",p/"Info.plist"):
            if not f.is_file():continue
            try:
                with f.open("rb") as fp:d=plistlib.load(fp)
                for key in ("CFBundleIdentifier","CFBundleVersion","CFBundleExecutable","OSBundleLibraries"):
                    if key in d:row[key]=d[key]
                row["personality_count"]=len(d.get("IOKitPersonalities",{}))
                row["status"]="read"
            except (OSError,ValueError,plistlib.InvalidFileException,TypeError):row["status"]="parse_error"
            break
        row.setdefault("status","metadata_unavailable")
        rows.append(row)
    return rows

def main(out):
    out.mkdir(parents=True,exist_ok=True)
    def save(name, obj): (out/name).write_text(json.dumps(obj,indent=2,sort_keys=True)+"\n")
    classes=("IOFramebuffer","IOAccelerator","IOGraphicsAccelerator2","IODisplayConnect","IOAudioDevice","IOAudioEngine","IOSurfaceRoot","IOReportHub")
    results={}
    for c in classes:
        status,raw=run(["ioreg","-r","-c",c,"-d","3","-w","0"])
        results[c]={**status,"nodes":service_tree(raw)}
    save("22-service-topology.json",results)
    status,raw=run(["system_profiler","SPAudioDataType","-json"],40)
    # Only transport, channels and rate; never serial numbers or device identifiers.
    allowed={"_name","coreaudio_device_transport","coreaudio_device_input","coreaudio_device_output","coreaudio_device_srate","coreaudio_default_audio_output_device"}
    def filter_audio(value):
        if isinstance(value,list):return [filter_audio(v) for v in value]
        if isinstance(value,dict):return {k:filter_audio(v) for k,v in value.items() if k in allowed or k in ("SPAudioDataType","_items")}
        return value
    try: data=filter_audio(json.loads(raw))
    except ValueError:data=None
    save("23-audio-profiler.json",{**status,"data":data})
    save("24-driver-component-catalog.json",bundle_metadata(pathlib.Path("/System/Library/Extensions")))
    energy={}
    for name,args in {"power_capabilities":["pmset","-g","cap"],"power_settings":["pmset","-g","custom"],"thermal":["pmset","-g","therm"],"cpu_threads":["sysctl","-n","hw.logicalcpu"],"cpu_cores":["sysctl","-n","hw.physicalcpu"],"memory_bytes":["sysctl","-n","hw.memsize"],"cpu_frequency":["sysctl","-n","hw.cpufrequency"],"powermetrics_help":["powermetrics","--help"]}.items():
        status,raw=run(args)
        energy[name]={**status,"value":raw[:8000]}
    energy["physical_gpu_watts"]="not_measured_virtual_machine"
    energy["cpu_gpu_power_split"]="not_measured"
    save("25-power-cpu-context.json",energy)

class Tests(unittest.TestCase):
    def test_class_only_no_properties(self):
        self.assertEqual(service_tree('+-o X <class IOFramebuffer, id 0x123>\n    "secret" = "value"'),[{"depth_marker":2,"class":"IOFramebuffer"}])
    def test_nested(self):
        self.assertEqual(len(service_tree('+-o X <class IOFramebuffer, id 0x123>\n  +-o Y <class IODisplayConnect, id 0x124>')),2)
    def test_empty(self):
        self.assertEqual(service_tree(""),[])
    def test_missing_metadata(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp)
            (root/"AppleIntelICLGraphics.kext").mkdir()
            self.assertEqual(bundle_metadata(root)[0]["status"],"metadata_unavailable")
if __name__=="__main__":
    if sys.argv[1:]==["--self-test"]:unittest.main(argv=[sys.argv[0]])
    else:main(pathlib.Path(sys.argv[1]))
