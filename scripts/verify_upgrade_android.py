"""Exercise an in-place APK upgrade in a disposable Android emulator."""
import argparse
import re
import time
from xml.etree import ElementTree
from pathlib import Path
from zipfile import ZipFile
from capture_retention import rotate
from emulator_suite import emulator, protected_profile, lifecycle
from verify import evidence_dir
from verify_emulator import TestDevice, PACKAGE

def retry_install(d):
    # Block one official path in the disposable AVD. Keep both files for diagnosis.
    scene="files/content/assets/maps/whut/scene.fzmb"
    d.shell("am force-stop "+PACKAGE)
    d.private("mv "+scene+" files/qa/original.fzmb && mkdir "+scene)
    d.shell("am start -W -n "+PACKAGE+"/.EmulatorActivity")
    for _ in range(8):
        time.sleep(.5)
        d.shell("uiautomator dump /sdcard/retry.xml",check=False)
        raw=d.shell("cat /sdcard/retry.xml",check=False)
        if not raw.startswith(b"<?xml"):
            continue
        button=next((n for n in ElementTree.fromstring(raw).iter("node")
                     if n.get("text")=="重新检查并修复"),None)
        if button is not None:
            break
    else:
        raise RuntimeError("Install retry unavailable")
    (d.report/"retry.png").write_bytes(d.adb("exec-out","screencap","-p"))
    d.private("mv "+scene+" files/qa/blocked")
    a,b,c,e=map(int,re.findall(r"\d+",button.get("bounds")))
    d.shell(f"input tap {(a+c)//2} {(b+e)//2}")
    time.sleep(5)
    (d.report/"ride.png").write_bytes(d.adb("exec-out","screencap","-p"))
    if d.read_bytes(scene)!=d.read_bytes("files/qa/original.fzmb"):
        raise RuntimeError("Retry failed to restore official scene")
    d.shell("input keyevent HOME")
    time.sleep(1)
    d.shell("am force-stop "+PACKAGE)
    print("[PASS] Startup repair dialog and resume",flush=True)

def upgrade(old, new):
    report=evidence_dir("acceptance")
    with emulator(report) as connection, ZipFile(new) as apk:
        def device(label):
            return TestDevice(*connection,report/label)
        d=device("before")
        d.adb("install","-r",str(old))
        d.shell("wm user-rotation lock 1")
        ride=["--map=whut","--exit-after-frames=15"]
        d.run(ride)
        d.shell("am force-stop "+PACKAGE)
        folder="files/content/assets/maps/whut/"
        # Simulate files left behind before baked scenes replaced loose sources.
        keep={folder+"scene.fzmesh":b"FZMS-old",folder+"signs.fzsg":b"FZSG-old",
              "files/saves/profile.json":b'{"lastMap":"whut","touchSwapped":true}',
              "files/saves/audio/gate.wav":b"custom sound",
              "files/saves/challenges/archive.json":(
                  b'{"format":"BudgetChallengeArchive","schemaVersion":1,'
                  b'"participantId":"0123456789abcdef0123456789abcdef","entries":[]}'),
              "files/saves/maps/local.json":b"local map"}
        d.private("mkdir -p files/saves/audio files/saves/maps files/saves/challenges")
        for path,data in keep.items():
            d.private("cat > "+path,data=data)
        d.adb("install","-r",str(new))
        device("upgrade").run(ride)
        scene=folder+"scene.fzmb"
        original=apk.read("assets/content/assets/maps/whut/scene.fzmb")
        if d.read_bytes(scene)!=original:
            raise RuntimeError("Upgraded scene differs from signed APK")
        # Hide same-size damage from the lightweight check to exercise native retry.
        def damage(path):
            d.shell("am force-stop "+PACKAGE)
            d.private("touch -r "+path+" files/qa/stamp")
            d.private("printf X | dd of="+path+" bs=1 count=1 conv=notrunc 2>/dev/null")
            d.private("touch -r files/qa/stamp "+path)
            if not d.read_bytes(path).startswith(b"X"):
                raise RuntimeError("Damage fixture failed")
        damage(scene)
        auto=device("auto")
        auto.run(ride)
        if d.read_bytes(scene)!=original or b"repaired=1" not in (auto.report/"android.log").read_bytes():
            raise RuntimeError("Missing startup repair")
        damage(scene)
        d.shell("wm user-rotation lock 0")
        manual=device("manual")
        manual.run(["--verify-storage","--map=tai-tam-tuk"])
        if d.read_bytes(scene)!=original or b"repaired=1" not in (manual.report/"android.log").read_bytes():
            raise RuntimeError("Missing settings repair")
        for path,data in keep.items():
            if d.read_bytes(path)!=data:
                raise RuntimeError("Changed player or legacy file "+path)
        print("[PASS] Upgrade, automatic and settings repair, legacy and player files",flush=True)
        protected_profile(device("profiles"))
        d.shell("wm user-rotation lock 1")
        retry_install(device("retry"))
        lifecycle(device("lifecycle"))
    rotate(report,series="android-upgrade")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("old",type=Path)
    parser.add_argument("new",type=Path)
    args=parser.parse_args()
    upgrade(args.old,args.new)
