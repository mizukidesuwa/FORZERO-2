"""Compare isolated QA APKs with their matching builds and smoke-test a fresh AVD."""
from datetime import datetime, timezone
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import time
from zipfile import ZipFile

from build_android import SOAK_PACKAGE
from emulator_suite import emulator, check_directions_evidence, VISUAL_FLAGS
from mobile_tools import TOOLS
from runtime_content import ROOT, MAPS, checked, digest
from verify_emulator import ADB, PACKAGE

SMOKE_ACTIVITY=SOAK_PACKAGE+"/org.forzero.ride.SoakSmokeActivity"
SMOKE_ARGS=("--endurance-seconds=61","--map=tai-tam-tuk","--quality=standard",
            "--render-scale=100","--fps-limit=60","--no-audio","--sky=changing",
            "--wind=2,0","--gusts","--day-minutes=6","--time=12:00")


def badging(text, package, abi, activity=None):
    identity=re.search(r"^package: name='([^']+)' versionCode='([^']+)' versionName='([^']+)'",
                       text,re.MULTILINE)
    native=re.search(r"^native-code: (.+)$",text,re.MULTILINE)
    if not identity or identity.group(1)!=package or not native or re.findall(r"'([^']+)'",native.group(1))!=[abi]:
        raise RuntimeError("Unexpected APK identity or native ABI")
    if activity and (f"launchable-activity: name='{activity}'" not in text or
                     re.search(r"^uses-permission",text,re.MULTILINE)):
        raise RuntimeError("QA APK exposes an unexpected activity or permission")
    return identity.groups()[1:]


def compare_contents(reference, qa, abi):
    caches={f"assets/content/assets/maps/{site}/scene.fztr" for site in MAPS}
    library=f"lib/{abi}/libmain.so"
    rows=[]
    with ZipFile(reference) as ordinary,ZipFile(qa) as isolated:
        for archive in (ordinary,isolated):
            if {n for n in archive.namelist() if n.endswith(".fztr")}!=caches:
                raise RuntimeError("Expected the eight official map transfer caches")
        for name in [library,*sorted(caches)]:
            data=ordinary.read(name)
            if data!=isolated.read(name):
                raise RuntimeError("Different bytes in "+name)
            rows.append({"entry":name,"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest()})
    return rows


def check_packages(report, arm, arm_reference, x86, x86_reference):
    aapt=checked(TOOLS/"build-tools_r36_windows-zip/android-16/aapt2.exe")
    summary={}
    for abi,reference,qa,activity in [
            ("arm64-v8a",arm_reference,arm,"org.forzero.ride.SoakActivity"),
            ("x86_64",x86_reference,x86,"org.forzero.ride.SoakSmokeActivity")]:
        versions=[]
        for kind,path,package,entry in [("ordinary",reference,PACKAGE,None),("qa",qa,SOAK_PACKAGE,activity)]:
            text=subprocess.check_output([aapt,"dump","badging",str(checked(path))]).decode("utf-8")
            (report/f"{abi}-{kind}-badging.txt").write_text(text,encoding="utf-8")
            versions.append(badging(text,package,abi,entry))
        if versions[0]!=versions[1]:
            raise RuntimeError("Reference and QA APK version mismatch for "+abi)
        summary[abi]={"reference":str(reference),"qa":str(qa),"version":versions[0],
                      "referenceSha256":digest(reference),"qaSha256":digest(qa),
                      "identicalEntries":compare_contents(reference,qa,abi)}
        print("[PASS] package ID, ABI, permissions, matching version and nine entries",abi,flush=True)
    arm_info,x86_info=summary["arm64-v8a"],summary["x86_64"]
    if (arm_info["version"]!=x86_info["version"] or
            arm_info["identicalEntries"][1:]!=x86_info["identicalEntries"][1:]):
        raise RuntimeError("ARM64 and x86_64 APK versions or official map caches differ")
    (report/"packages.json").write_text(json.dumps(summary,indent=2),encoding="utf-8")


def check_smoke_log(case, scenario):
    logs=(case/"android.log").read_text(encoding="utf-8",errors="replace")
    required=(f"SOAK CHECK scenario={scenario} duration=61s",
              "[RIDE] route=official-tai-tam-tuk-tai-tam-endurance-forward-1 duration=61s",
              "FORZERO client completed result=0")
    if not all(marker in logs for marker in required):
        raise RuntimeError("Missing scenario, route or successful completion marker")
    samples=re.findall(r"\[RIDE\] second=(\d+) ticks=(\d+) metres=(\d+(?:\.\d+)?)",logs)
    if len(samples)!=2 or [int(t) for t,_,_ in samples]!=[60,61] or not (
            0<int(samples[0][1])<int(samples[1][1]) and 0<float(samples[0][2])<float(samples[1][2])):
        raise RuntimeError("Missing minute samples or sustained movement")
    if scenario=="visual":
        check_directions_evidence("visual-endurance",case,SMOKE_ARGS)
    elif "Transfer cache ready:" in logs or "Temporal history active:" in logs:
        raise RuntimeError("Baseline unexpectedly enabled visual features")
    return {"seconds":61,"ticks":int(samples[-1][1]),"metres":float(samples[-1][2])}


def smoke(report, apk):
    # Never accept an external device selector. Only the context manager can
    # provide a serial and a private ADB server for the temporary FORZERO AVD.
    with emulator(report) as (serial,port):
        if not serial.startswith("emulator-") or not 5057<=port<5097:
            raise RuntimeError("Use the dedicated Android emulator")
        command=[str(ADB),"-P",str(port),"-s",serial]
        def adb(*args,check=True,data=None):
            return subprocess.run([*command,*args],input=data,stdout=subprocess.PIPE,stderr=subprocess.PIPE,
                                  check=check,timeout=100).stdout
        def shell(text,**kwargs): return adb("shell","-T",text,**kwargs)
        def private(text,**kwargs): return shell(f"run-as {SOAK_PACKAGE} sh -c '{text}'",**kwargs)
        if (shell("getprop ro.kernel.qemu").strip()!=b"1" or
                shell("getprop ro.boot.qemu.avd_name").strip()!=b"FORZERO"):
            raise RuntimeError("Unexpected device identity")
        deadline=time.monotonic()+90
        while shell("getprop init.svc.bootanim").strip()!=b"stopped":
            if time.monotonic()>deadline:
                raise RuntimeError("Emulator boot animation did not finish")
            time.sleep(.5)
        adb("install","-r",str(apk))
        if not shell("pm path "+SOAK_PACKAGE).startswith(b"package:") or shell("pm path "+PACKAGE,check=False).strip():
            raise RuntimeError("QA package isolation check failed")
        package_dump=shell("dumpsys package "+SOAK_PACKAGE)
        (report/"package.txt").write_bytes(package_dump)
        if b"android.permission.INTERNET" in package_dump:
            raise RuntimeError("QA app has a network permission")
        shell("wm user-rotation lock 1")
        results={}
        for scenario in ("baseline","visual"):
            case=report/scenario
            case.mkdir()
            shell("am force-stop "+SOAK_PACKAGE)
            private("mkdir -p files/qa")
            before=set(private("ls files/qa").decode().splitlines())
            if scenario=="visual":
                private("cat > files/qa/scenario.txt",data=b"visual\n")
            shell("am start -W -n "+SMOKE_ACTIVITY)
            pid=shell("pidof -s "+SOAK_PACKAGE).decode().strip()
            if not pid.isdigit():
                raise RuntimeError("QA process did not start")
            print("Launched",scenario,pid,flush=True)
            log=case/"android.log"
            with log.open("wb") as output,(case/"logcat.err").open("wb") as errors:
                stream=subprocess.Popen([*command,"logcat","-v","brief","--pid",pid],
                    stdout=output,stderr=errors,creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                deadline=time.monotonic()+180
                while time.monotonic()<deadline:
                    if stream.poll() is not None:
                        raise RuntimeError("Logcat stopped; see logcat.err")
                    if b"FORZERO client completed result=" in log.read_bytes():
                        break
                    time.sleep(1)
                else:
                    raise RuntimeError("QA smoke timed out; see android.log")
                time.sleep(.5)
            finally:
                if stream.poll() is None:
                    stream.terminate()
                    stream.wait(timeout=10)
            result=check_smoke_log(case,scenario)
            after=set(private("ls files/qa").decode().splitlines())
            new={name for name in after-before if name.startswith("run-")}
            if "scenario.txt" in after or len(new)!=1:
                raise RuntimeError("Scenario selection was not consumed or session was not isolated")
            session=new.pop()
            if not re.fullmatch(r"run-[A-Za-z0-9_-]+",session):
                raise RuntimeError("Unexpected QA session name")
            args=private("cat files/qa/"+session+"/args.txt")
            (case/"args.txt").write_bytes(args)
            expected=SMOKE_ARGS+tuple(flag for flag in VISUAL_FLAGS if flag not in SMOKE_ARGS) if scenario=="visual" else SMOKE_ARGS
            if tuple(args.decode().splitlines())!=expected or private("find files -name profile.json").strip():
                raise RuntimeError("Unexpected QA arguments or persistent profile")
            (case/"last.png").write_bytes(adb("exec-out","screencap","-p"))
            results[scenario]=result
            (report/"summary.json").write_text(json.dumps(results,indent=2),encoding="utf-8")
            print("[PASS]",scenario,result,flush=True)
        shell("am force-stop "+SOAK_PACKAGE)
        before=private("ls files/qa")
        private("cat > files/qa/scenario.txt",data=b"--map=whut\n")
        shell("am start -W -n "+SMOKE_ACTIVITY)
        time.sleep(2)
        refused=adb("logcat","-d","-v","brief","-s","FORZERO:I","SDL/APP:I")
        (report/"invalid.log").write_bytes(refused)
        if b"SOAK CHECK refused: Invalid QA scenario." not in refused or (
                set(private("ls files/qa").decode().splitlines())-set(before.decode().splitlines())!={"scenario.txt"}):
            raise RuntimeError("Unexpected acceptance of invalid QA scenario")
        results["invalid"]="refused"
        (report/"summary.json").write_text(json.dumps(results,indent=2),encoding="utf-8")
        print("[PASS] invalid scenario refused",flush=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arm-qa",type=Path,required=True)
    parser.add_argument("--arm-reference",type=Path,required=True)
    parser.add_argument("--x86-qa",type=Path,required=True)
    parser.add_argument("--x86-reference",type=Path,required=True)
    parser.add_argument("--package-only",action="store_true",help="Compare APK contents without launching an AVD")
    args=parser.parse_args()
    stamp=datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    report=ROOT/"build/scratch/soakcheck"/("verify-"+stamp)
    report.mkdir(parents=True,exist_ok=False)
    print("Evidence",report,flush=True)
    paths=[checked(path).resolve() for path in (args.arm_qa,args.arm_reference,args.x86_qa,args.x86_reference)]
    check_packages(report,*paths)
    if not args.package_only:
        smoke(report,paths[2])


if __name__=="__main__":
    main()
