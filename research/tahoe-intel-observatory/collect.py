import json, pathlib, plistlib, re, subprocess, sys, unittest

def capture(args, timeout=30):
    try:
        p = subprocess.run(args, capture_output=True, timeout=timeout)
        return {"status": "ok" if p.returncode == 0 else "error", "exit": p.returncode}, p.stdout
    except (OSError, subprocess.TimeoutExpired) as e:
        return {"status": type(e).__name__}, b""

def registry_summary(raw):
    # Keep class and registry entry names only; omit addresses and arbitrary properties.
    matches = re.findall(r'\+-o\s+(.+?)\s+<class\s+([^,>]+)', raw.decode(errors="replace"))
    return [{"name": name, "class": cls} for name, cls in matches]

def is_tahoe(version):
    return bool(re.search(r"^ProductVersion:\s*26\.\d+", version, re.M))

def inventory(root):
    result = []
    for p in sorted(root.glob("*.kext")):
        if not re.search(r'Intel.*(Graphics|Framebuffer|Accelerator|HD)|IO(Graphics|Accelerator|Surface|Report)|AppleGraphics|AppleParavirt', p.name, re.I):
            continue
        entry = {"bundle": p.name}
        try:
            with next((q for q in (p / "Contents/Info.plist", p / "Info.plist", p / "Versions/Current/Resources/Info.plist") if q.is_file()), p / "Contents/Info.plist").open("rb") as f:
                d = plistlib.load(f)
            for key in ("CFBundleIdentifier", "CFBundleVersion", "CFBundleShortVersionString"):
                if key in d:
                    entry[key] = str(d[key])
            entry["dependencies"] = dict(sorted(d.get("OSBundleLibraries", {}).items()))
            entry["personalities"] = [
                {"name": name, **{k: str(v[k]) for k in ("IOClass", "IOProviderClass", "IOPCIMatch", "IOPCIPrimaryMatch", "IONameMatch") if k in v}}
                for name, v in sorted(d.get("IOKitPersonalities", {}).items()) if isinstance(v, dict)]
            entry["status"] = "metadata_read"
        except (OSError, plistlib.InvalidFileException, ValueError, TypeError, AttributeError) as e:
            entry["status"] = type(e).__name__
        result.append(entry)
    return result

def main(out):
    out.mkdir(parents=True, exist_ok=True)
    def save(name, value):
        (out / name).write_text(json.dumps(value, indent=2, sort_keys=True) + "\n")
    environment = {}
    for name, args in {"os": ["sw_vers"], "arch": ["uname", "-m"], "cpu": ["sysctl", "-n", "machdep.cpu.brand_string"], "model": ["sysctl", "-n", "hw.model"], "xcode": ["xcodebuild", "-version"]}.items():
        status, raw = capture(args)
        environment[name] = {**status, "value": raw.decode(errors="replace").strip()}
    save("01-environment.json", environment)
    save("02-installed-driver-metadata.json", inventory(pathlib.Path("/System/Library/Extensions")))
    status, raw = capture(["kmutil", "showloaded"])
    bundles = sorted(set(re.findall(r'\bcom\.apple\.[A-Za-z0-9_.-]*(?:Intel[A-Za-z0-9_.-]*(?:Graphics|Framebuffer|Accelerator)|IOGraphics|IOAccelerator|AppleGraphics|AppleParavirt|IOSurface|IOReport)[A-Za-z0-9_.-]*', raw.decode(errors="replace"), re.I)))
    save("03-loaded-graphics.json", {**status, "bundle_ids": bundles})
    services = {}
    for cls in ("IOFramebuffer", "IOAccelerator", "IOGraphicsAccelerator2", "IODisplayConnect", "AppleParavirtFramebuffer", "AppleParavirtAccelerator", "IOSurfaceRoot", "IOGraphicsDevice", "IOReportHub"):
        status, raw = capture(["ioreg", "-r", "-c", cls, "-d", "1", "-w", "0"])
        services[cls] = {**status, "entries": registry_summary(raw)}
    save("04-iokit-services.json", services)
    status, raw = capture(["system_profiler", "SPDisplaysDataType", "-json"], 60)
    keys = ("_name", "sppci_model", "spdisplays_vendor", "spdisplays_device-id", "spdisplays_bus", "spdisplays_metal", "spdisplays_vram", "spdisplays_vram_shared")
    try:
        displays = [{k: v[k] for k in keys if k in v} for v in json.loads(raw).get("SPDisplaysDataType", [])]
    except (ValueError, TypeError, AttributeError):
        displays = []
        if status["status"] == "ok": status["status"] = "parse_error"
    save("05-display-inventory.json", {**status, "adapters": displays})
    status, _ = capture(["pgrep", "-x", "WindowServer"])
    save("06-windowserver.json", {"process_query": status})
    # The collector must identify its environment, not imply a physical Intel GPU.
    if environment["arch"]["value"] != "x86_64" or not is_tahoe(environment["os"]["value"]):
        print("Check architecture and OS version in environment report.")
    frameworks = {}
    for name in ("Metal", "CoreGraphics", "QuartzCore", "CoreImage", "VideoToolbox", "IOSurface", "IOKit", "OpenGL", "MetalKit", "CoreVideo"):
        path = pathlib.Path("/System/Library/Frameworks") / (name + ".framework")
        item = {"present": path.is_dir()}
        for info in (path / "Resources/Info.plist", path / "Versions/Current/Resources/Info.plist"):
            if not info.is_file():
                continue
            try:
                with info.open("rb") as f:
                    d = plistlib.load(f)
                item.update({k: str(d[k]) for k in ("CFBundleIdentifier", "CFBundleVersion", "CFBundleShortVersionString") if k in d})
            except (OSError, ValueError, plistlib.InvalidFileException):
                item["metadata"] = "unavailable"
            break
        frameworks[name] = item
    save("10-framework-inventory.json", frameworks)
    sdk = {}
    for name, args in {"sdk_version": ["xcrun", "--sdk", "macosx", "--show-sdk-version"], "swift": ["xcrun", "swiftc", "--version"], "metal": ["xcrun", "metal", "--version"]}.items():
        status, raw = capture(args, 30)
        sdk[name] = {**status, "value": raw.decode(errors="replace").strip()}
    save("11-sdk-tools.json", sdk)
    for name in sorted(out.glob("*.json")):
        print(name.name, name.stat().st_size, "bytes")

class Tests(unittest.TestCase):
    def test_tahoe_version_multiple_tabs(self):
        self.assertTrue(is_tahoe("ProductName:\tmacOS\nProductVersion:\t\t26.6.1"))
    def test_reject_non_tahoe(self):
        self.assertFalse(is_tahoe("ProductVersion:\t15.7"))
    def test_reject_missing_version(self):
        self.assertFalse(is_tahoe("BuildVersion:\t25G76"))
    def test_registry_strips_addresses(self):
        self.assertEqual(registry_summary(b"+-o Display <class IOFramebuffer, id 0x123, registered>"), [{"name": "Display", "class": "IOFramebuffer"}])
    def test_empty_registry(self):
        self.assertEqual(registry_summary(b""), [])
    def test_missing_tool_is_not_success(self):
        self.assertNotEqual(capture(["/nonexistent-observatory-command"])[0]["status"], "ok")

if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        unittest.main(argv=[sys.argv[0]])
    else:
        main(pathlib.Path(sys.argv[1]))
