"""Build a private test APK for offline and optional Windows-hosted map checks."""
import argparse
from tempfile import TemporaryDirectory
import build_android as android
from emulator_suite import emulator
from verify_emulator import TestDevice
from verify import ROOT, evidence_dir
from capture_retention import rotate

def pick_documents(device):
    import re
    import time
    import xml.etree.ElementTree as xml
    opened=False
    drawer=False
    for attempt in range(16):
        time.sleep(.55)
        device.shell("uiautomator dump /sdcard/picker.xml",check=False)
        page=device.shell("cat /sdcard/picker.xml",check=False)
        if not page.startswith(b"<?xml"): continue
        (device.report/f"picker-{attempt}.xml").write_bytes(page)
        nodes=[n.attrib for n in xml.fromstring(page).iter("node")
               if n.get("package","").endswith("documentsui")]
        def tap(n,label):
            bounds=list(map(int,re.findall(r"\d+",n["bounds"])))
            (device.report/(label+".png")).write_bytes(device.adb("exec-out","screencap","-p"))
            device.shell(f"input tap {(bounds[0]+bounds[2])//2} {(bounds[1]+bounds[3])//2}")
        if opened:
            save=next((n for n in nodes if n.get("text","").lower() in ("save","保存")
                       and n["enabled"]=="true"),None)
            if save:
                tap(save,"save")
                return
            continue
        doc=next((n for n in nodes if n["text"]=="bridge.json"),None)
        if doc:
            tap(doc,"open")
            opened=True
        elif drawer:
            downloads=next((n for n in nodes if n["text"] in ("Downloads","下载")),None)
            if downloads: tap(downloads,"downloads")
        else:
            menu=next((n for n in nodes if n["content-desc"] in ("Show roots","显示根目录","Navigate up")),None)
            if menu:
                tap(menu,"menu")
                drawer=True
    raise RuntimeError("Android DocumentsUI did not offer the map or save button")

def check_picker(device):
    import re
    source=ROOT/"tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json"
    device.adb("push",str(source),"/sdcard/Download/bridge.json")
    device.shell("am broadcast -a android.intent.action.MEDIA_SCANNER_SCAN_FILE -d file:///sdcard/Download/bridge.json")
    device.run(["--verify-map-dialog"],picker=pick_documents)
    files=device.shell("ls /sdcard/Download").decode().splitlines()
    exported=[f for f in files if re.fullmatch(r"FORZERO-map-\d+\.json",f)]
    if len(exported)!=1 or device.adb("exec-out","cat","/sdcard/Download/"+exported[0])!=source.read_bytes():
        raise RuntimeError("Android exported map mismatch "+str(files))
    print("[PASS] Android DocumentsUI import and export, byte-identical",flush=True)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--friends",action="store_true",help="also join a Windows room sharing a custom map")
    parser.add_argument("--picker",action="store_true",help="also exercise Android DocumentsUI")
    options=parser.parse_args()
    folder=evidence_dir("acceptance")
    tools=android.TOOLS
    ndk=tools/"android-ndk-r30-windows-zip/android-ndk-r30"
    sdl=tools/"sdl-android"
    build=ROOT/"build-emulator"
    android.ABI="x86_64"
    android.native(build,ndk,sdl,10)
    with TemporaryDirectory(prefix="maps-",dir=build) as tmp:
        from pathlib import Path
        apk=Path(tmp)/"maps.apk"
        android.pack(build,ndk,sdl,tools/"platform-36_r02-zip/android-36",
                     tools/"build-tools_r36_windows-zip/android-16",apk,Path(tmp))
        with emulator(folder) as (serial,port):
            device=TestDevice(serial,port,folder/"install")
            device.adb("install","-r",str(apk))
            device.private("mkdir -p "+device.path)
            raw=(ROOT/"tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json").read_text(encoding="utf8")
            device.put("map.json",raw)
            root=device.private("pwd").decode().strip()+"/"+device.path
            device.run(["--verify-library="+root+"/map.json"])
            source=device.private("ls "+device.path+"/test").decode().strip()
            if not source.startswith("verify-") or not source[7:].isdigit():
                raise RuntimeError(f"Expected one isolated Android map profile, got {source!r}")
            archive=root+"/test/"+source
            if device.read_bytes(archive+"/exchange/FORZERO-map.json")!=raw.encode():
                raise RuntimeError("Android map export changed the original file")
            TestDevice(serial,port,folder/"reopen").run(["--verify-library="+archive])
            if options.friends:
                visitor=TestDevice(serial,port,folder/"visitor")
                visitor.run(["--verify-guest","--map=whut"],friends=True,shared_map=True)
                if visitor.private("find "+visitor.path+"/test -name maps.json").strip():
                    raise RuntimeError("Guest permanently installed a temporary room map")
            if options.picker:
                check_picker(TestDevice(serial,port,folder/"picker"))
    rotate(folder,series="library-android")

if __name__=="__main__":
    main()
