"""Windows Android 14 emulator acceptance in a project-local, disposable AVD.

Build the emulator APK with build_android.py --emulator. This script never
installs it on a USB device or uses an existing AVD or a shared ADB server.
"""
from __future__ import annotations

import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
from tempfile import TemporaryDirectory
import time

from mobile_tools import TOOLS, ANDROID, obtain, unpack
from capture_retention import rotate
from outdoor_cases import outdoor_cases, outdoor_source
from runtime_content import ROOT, checked, digest
from storage_policy import active_lock
from verify_emulator import ADB, APK, PACKAGE, TestDevice

EMU=TOOLS/"emulator/emulator.exe"
SYSTEM=TOOLS/"system-images/android-34/default"
CONFIG="""AvdId = FORZERO
avd.ini.displayname = FORZERO
abi.type = x86_64
hw.cpu.arch = x86_64
hw.cpu.ncore = 4
hw.ramSize = 4096
hw.lcd.width = 720
hw.lcd.height = 1280
hw.lcd.density = 280
hw.gpu.enabled = yes
hw.gpu.mode = host
hw.keyboard = yes
hw.audioInput = no
hw.camera.front = none
hw.camera.back = none
disk.dataPartition.size = 6442450944
image.sysdir.1 = system-images/android-34/default/x86_64/
tag.id = default
tag.display = Default
runtime.network.speed = full
runtime.network.latency = none
vm.heapSize = 256
"""

VISUAL_FLAGS=("--quality=standard","--sky-lighting","--surface-response","--transfer-lighting",
              "--motion-filter","--temporal","--place-dressing")


def check_directions_evidence(name, report, args=()):
    portraits={"exploration-portrait":"03-collection.bmp","return-ride":"06-compare.bmp",
               "delivery-road":"03-kept.bmp","nearby":"04-approach.bmp",
               "replay-route":"03-preview.bmp","gate-recovery":"03-corrected.bmp","pursuit-pass":"02b-lock.bmp",
               "outdoor-park":"05-choices.bmp","outdoor-grass":"02b-verge.bmp","outdoor-theatre":"01-stop.bmp"}
    landscapes={"first-ride":"18-choices.bmp","team-trail":"04-team-replay.bmp","outdoor-tea-south":"03b-service.bmp"}
    if name in portraits or name in landscapes:
        path=report/(portraits[name] if name in portraits else landscapes[name])
        with path.open("rb") as image:
            header=image.read(26)
        if header[:2]!=b"BM":
            raise RuntimeError(f"Missing {name} bitmap")
        w,h=struct.unpack_from("<ii",header,18)
        if w<=0 or not h or (w>=abs(h) if name in portraits else w<=abs(h)):
            raise RuntimeError(f"Unexpected {name} orientation {w}x{h}")
    elif name in ("visual-street","visual-ride","visual-recovery","visual-endurance"):
        logs=(report/"android.log").read_text(encoding="utf-8",errors="replace")
        ready=re.findall(r"Transfer cache ready: ([a-zA-Z0-9_-]+)",logs)
        temporal=re.findall(r"Temporal history active: (\d+x\d+)",logs)
        unavailable=("Transfer cache unavailable","Transfer cache inactive","Transfer texture unavailable",
                     "Transfer visibility staging unavailable","Temporal filter unavailable","Temporal history unavailable")
        fallbacks=[message for message in unavailable if message in logs]
        expected={
            "visual-street":["whut"],
            "visual-ride":["whut"],
            "visual-endurance":["tai-tam-tuk"],
            "visual-recovery":["tai-tam-tuk","bloomsbury","tai-tam-tuk","yuehai","bloomsbury","yuehai",
                               "bloomsbury","yuehai","yuehai"]
        }[name]
        (report/"transfer-cache.json").write_text(json.dumps({
            "loaded":ready,"expected":expected,"temporalHistoryActive":temporal,
            "fallbacks":fallbacks},indent=2),encoding="utf-8")
        cursor=iter(ready)
        if not all(map_id in cursor for map_id in expected):
            raise RuntimeError("Transfer cache load sequence incomplete: "+", ".join(ready))
        if fallbacks:
            raise RuntimeError("Requested visual feature unavailable: "+", ".join(fallbacks))
        if not temporal:
            raise RuntimeError("Missing successful temporal history reuse; see android.log")
        if name in ("visual-street","visual-ride"):
            places=re.search(r"\[Places\] map=whut instances=(\d+) .* sites=(\d+)",logs)
            if not places or min(map(int,places.groups()))<=0:
                raise RuntimeError("No configured place dressing in the Wuhan ride")
        if name=="visual-ride":
            travel=re.search(r"\[AVENUE\] travel=(-?\d+(?:\.\d+)?)",logs)
            if not travel or abs(float(travel.group(1)))<1:
                raise RuntimeError("Missing continuous avenue riding result")
        if name=="visual-endurance":
            seconds=int(next(arg.split("=")[1] for arg in args if arg.startswith("--endurance-seconds=")))
            samples=[(int(t),int(ticks),float(metres)) for t,ticks,metres in re.findall(
                r"\[RIDE\] second=(\d+) ticks=(\d+) metres=(\d+(?:\.\d+)?)",logs)]
            if (not samples or samples[0][0]>min(seconds,60)+5 or samples[-1][0]<seconds or
                    samples[-1][2]<=0 or any(not 0<b[0]-a[0]<=65 for a,b in zip(samples,samples[1:]))):
                raise RuntimeError("Incomplete endurance minute samples; see android.log and logcat.err")
        if name=="visual-recovery":
            _,passed,recreated=logs.partition("=== THREE-MAP VERIFICATION PASSED ===")
            if not passed or "Transfer cache ready: yuehai" not in recreated or "[PASS] Device recreation rebuilt HUD and gate buffers exactly once" not in recreated:
                raise RuntimeError("Missing GPU device recreation or cache reload result")


def prepare():
    inputs=[
        ("platform-tools_r37.0.3-win.zip",TOOLS,ADB,
         "89d108360a3bf2924d3bea837239edaccc22fd6ff5befd3787c4348a9fe4f09d"),
        ("emulator-windows_x64-16970787.zip",TOOLS,EMU,
         "d069eab462ea1da4a18e21b0887c4f95ea240ffba26a1760db056a6f1b0c0338"),
        ("sys-img/android/x86_64-34_r04.zip",SYSTEM,SYSTEM/"x86_64/system.img",
         "b57f6386af25b0fe5488e77196b43c03778c6760e6f4311611d090391b9cb2b3")
    ]
    for name,folder,required,digest in inputs:
        archive=obtain(ANDROID+name,TOOLS/Path(name).name,digest)
        if not required.is_file(): unpack(archive,folder)
        checked(required)


def local_emulator_runtime(home: Path) -> Path:
    """Keep the SDK read-only when Windows cannot find QEMU's bundled DLLs."""
    runtime=home/"emulator"
    shutil.copytree(EMU.parent,runtime,ignore=shutil.ignore_patterns(
        "qemu-system-arm*","qemu-system-aarch64*","qemu-system-i386*"))
    qemu=runtime/"qemu/windows-x86_64"
    for library in (runtime/"lib64").glob("*.dll"):
        if not (qemu/library.name).exists():
            shutil.copyfile(library,qemu/library.name)
    return runtime/EMU.name


@contextmanager
def emulator_home():
    folder=TemporaryDirectory(prefix="qa-",dir=TOOLS)
    home=Path(folder.name)
    try:
        yield home
    finally:
        # The Windows emulator leaves a shutdown helper running for about
        # 20 s. Only the copied runtime can still be locked by that helper.
        deadline=time.monotonic()+60
        while True:
            try:
                folder.cleanup()
                break
            except PermissionError as error:
                if (not error.filename or not Path(error.filename).is_relative_to(home/"emulator")
                        or time.monotonic()>=deadline):
                    raise
                time.sleep(.5)


def available(port):
    with socket.socket() as probe:
        try:
            probe.bind(("127.0.0.1",port))
            return True
        except OSError:
            return False


@contextmanager
def emulator(report:Path):
    checked(EMU)
    checked(ADB)
    checked(SYSTEM/"x86_64/system.img")
    port=next(p for p in range(5057,5097) if available(p))
    console=next(p for p in range(5582,5682,2) if available(p) and available(p+1))
    serial=f"emulator-{console}"
    with emulator_home() as home:
        with active_lock(home,"emulator_suite"):
            avd=home/"avd/FORZERO.avd"
            avd.mkdir(parents=True)
            (avd/"config.ini").write_text(CONFIG,encoding="utf-8")
            (home/"avd/FORZERO.ini").write_text(
                f"avd.ini.encoding=UTF-8\npath={avd}\ntarget=android-34\n",encoding="utf-8")
            env=os.environ.copy()
            for k in ("ANDROID_USER_HOME","ANDROID_EMULATOR_HOME","ANDROID_PREFS_ROOT","ANDROID_SDK_HOME","HOME"):
                env[k]=str(home)
            env.update(ANDROID_HOME=str(TOOLS),ANDROID_SDK_ROOT=str(TOOLS),ANDROID_AVD_HOME=str(home/"avd"),
                       ANDROID_ADB_SERVER_PORT=str(port),ADB_SERVER_SOCKET="tcp:127.0.0.1:"+str(port))
            def adb(*args,device=False,check=True):
                prefix=["-s",serial] if device else []
                return subprocess.run([ADB,"-P",str(port),*prefix,*args],env=env,cwd=ROOT,
                    stdout=subprocess.PIPE,stderr=subprocess.PIPE,check=check,timeout=30).stdout.strip()
            child=None
            ours=False
            with (report/"boot.log").open("wb") as log:
                try:
                    adb("start-server")
                    def launch(executable):
                        return subprocess.Popen([executable,"-avd","FORZERO","-no-window","-port",str(console),
                            "-no-boot-anim","-no-audio","-no-snapshot","-gpu","host","-no-metrics",
                            "-camera-back","none","-camera-front","none","-no-location-ui","-no-passive-gps"],
                            stdout=log,stderr=subprocess.STDOUT,env=env,cwd=ROOT,
                            creationflags=getattr(subprocess,"CREATE_NO_WINDOW",0))
                    launcher=EMU
                    child=launch(launcher)
                    deadline=time.monotonic()+180
                    while time.monotonic()<deadline:
                        # Retry only STATUS_DLL_NOT_FOUND, once, in this disposable AVD.
                        status=child.poll()
                        if status==0xC0000135 and launcher==EMU:
                            log.write(b"Retrying QEMU with the SDK DLLs next to the executable.\n")
                            log.flush()
                            launcher=local_emulator_runtime(home)
                            child=launch(launcher)
                            continue
                        if status is not None: raise RuntimeError(f"AVD exited ({status}), see {report}/boot.log")
                        if adb("shell","getprop","sys.boot_completed",device=True,check=False)==b"1":
                            ours=adb("shell","getprop","ro.boot.qemu.avd_name",device=True)==b"FORZERO"
                            if ours: break
                        time.sleep(1)
                    if not ours: raise RuntimeError(f"AVD not ready, see {report}/boot.log")
                    print("Booted",serial,"private ADB",port,flush=True)
                    yield serial,port
                finally:
                    if child and child.poll() is None:
                        if ours: adb("emu","kill",device=True,check=False)
                        else: child.terminate()
                        child.wait(timeout=60)
                    adb("kill-server",check=False)


def start_ride(device:TestDevice):
    device.private("mkdir -p "+device.path)
    private=device.private("pwd").decode().strip()+"/"+device.path
    args="--save-dir="+private+"\n--no-audio\n"
    device.shell("am force-stop "+PACKAGE)
    device.private("cat > files/qa/args.txt",data=args.encode())
    device.shell("am start -W -n "+PACKAGE+"/.EmulatorActivity")
    time.sleep(3)
    if not device.shell("pidof -s "+PACKAGE,check=False).strip().isdigit():
        raise RuntimeError("Android ride did not start")


def protected_profile(device:TestDevice):
    """Feed only synthetic local profiles to the ordinary player entry point."""
    device.private("mkdir -p "+device.path)
    filename=device.path+"/profile.json"
    for label,original in [("truncated",b'{"schema":"forzero-profile-v1","lastMap":'),
                           ("unknown",b'{"schema":"forzero-profile-v9","lastMap":"whut"}\n')]:
        device.private("cat > "+filename,data=original)
        if device.read_bytes(filename)!=original:
            raise RuntimeError(label+" fixture changed in transit")
        try:
            start_ride(device)
            png=device.adb("exec-out","screencap","-p")
            (device.report/(label+".png")).write_bytes(png)
            device.shell("input keyevent HOME")
            time.sleep(1)
            if device.read_bytes(filename)!=original:
                raise RuntimeError(label+" profile changed after HOME")
            start_ride(device)
            if device.read_bytes(filename)!=original:
                raise RuntimeError(label+" profile changed after restart")
        finally:
            device.shell("am force-stop "+PACKAGE)
    print("[PASS] Truncated and unknown profiles unchanged after HOME and restart",flush=True)


def lifecycle(device:TestDevice):
    """Cold start, press the pedal through Android, background, kill, restart."""
    filename=device.path+"/profile.json"
    def checkpoint():
        prior=device.private("stat -c %Y "+filename,check=False)
        device.shell("input keyevent HOME")
        until=time.monotonic()+12
        while time.monotonic()<until:
            if device.private("stat -c %Y "+filename,check=False)!=prior:
                time.sleep(.4)
                snapshot=json.loads(device.read_bytes(filename))
                return snapshot["mapPoses"][snapshot["lastMap"]]
            time.sleep(.25)
        raise RuntimeError("No new checkpoint after HOME")
    def shot(name):
        png=device.adb("exec-out","screencap","-p")
        (device.report/name).write_bytes(png)
        return struct.unpack_from(">II",png,16)
    start_ride(device)
    w,h=shot("start.png")
    if w<=h: raise RuntimeError("Expected the landscape test device")
    initial=checkpoint()
    start_ride(device)
    x,y=int(.914*w),int(.868*h)
    device.shell(f"input swipe {x} {y} {x} {y} 3400")
    shot("ride.png")
    moving=checkpoint()
    start_ride(device)
    shot("restarted.png")
    recovered=checkpoint()
    device.shell("am force-stop "+PACKAGE)
    record={"initial":initial,"background":moving,"reopened":recovered}
    (device.report/"poses.json").write_text(json.dumps(record,indent=2))
    if moving["pos"]==initial["pos"] or moving!=recovered:
        raise RuntimeError("The Android pedal or suspend/restart did not retain the ride. See poses.json")
    print("[PASS] touch, HOME, stop, reopen",moving,flush=True)


def main(full,seconds,directions=False,apk=APK,rides=False):
    checked(apk)
    if full or directions: checked(ROOT/"build/FORZERO 2.exe")
    stamp=datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    report=ROOT/"build-emulator"/("suite-"+stamp)
    report.mkdir()
    print("Run",report,flush=True)
    inputs={"apk":str(apk),"apkSha256":digest(apk),"package":PACKAGE}
    if full or directions:
        inputs["windowsSha256"]=digest(ROOT/"build/FORZERO 2.exe")
    (report/"inputs.json").write_text(json.dumps(inputs,indent=2),encoding="utf-8")
    rows=[]
    with emulator(report) as connection:
        device=TestDevice(*connection,report)
        deadline=time.monotonic()+60
        while device.shell("getprop init.svc.bootanim").strip()!=b"stopped":
            if time.monotonic()>deadline:
                raise RuntimeError("Emulator boot animation did not finish")
            time.sleep(.5)
        device.adb("install","-r",str(apk))
        if not device.shell("pm path "+PACKAGE).startswith(b"package:"):
            raise RuntimeError("APK did not install the expected "+PACKAGE+" application")
        first_profile=None
        def check_case(name,*args,portrait=False,friends=False,shared_map=False,speed=False,timeout=180,stop=None):
            nonlocal first_profile
            row=dict(name=name,portrait=portrait,args=args,report=name,status="running")
            if friends:
                row.update(friends=True,shared_map=shared_map,speed=speed)
            rows.append(row)
            try:
                device=TestDevice(*connection,report/name)
                if name=="return-ride":
                    if not first_profile:
                        raise RuntimeError("Missing isolated first ride profile")
                    args=("--verify-return-ride="+first_profile,)
                    row["args"]=args
                if stop is not None:
                    device.private("mkdir -p "+device.path)
                    fixture=outdoor_source(stop)
                    (device.report/"outdoor.txt").write_text(fixture,encoding="utf-8")
                    device.put("outdoor.txt",fixture)
                    source=device.private("pwd").decode().strip()+"/"+device.path+"/outdoor.txt"
                    args=("--verify-outdoor="+source,*args)
                    row["args"]=args
                if name=="pursuit-pass":
                    device.private("mkdir -p "+device.path)
                    fixture=(ROOT/"tools/activities/pursuit-pass.json").read_text(encoding="utf-8")
                    device.put("pursuit-pass.json",fixture)
                    source=device.private("pwd").decode().strip()+"/"+device.path+"/pursuit-pass.json"
                    args=("--verify-chase="+source,)
                    row["args"]=args
                rotation="0" if portrait else "1"
                device.shell("wm user-rotation lock "+rotation)
                # The launcher may force portrait until SDL takes focus.
                time.sleep(1)
                if name=="lifecycle": lifecycle(device)
                elif name=="protected-profile": protected_profile(device)
                else: device.run(list(args),friends,timeout,shared_map=shared_map,speed=speed,
                                 stream_logs=name.startswith("visual-"))
                if name=="first-ride":
                    root=device.path+"/test"
                    profiles=device.private("ls "+root).decode().splitlines()
                    if len(profiles)!=1 or not re.fullmatch(r"verify-\d+(-\d+)?",profiles[0]):
                        raise RuntimeError("Expected exactly one first ride profile")
                    first_profile=device.private("pwd").decode().strip()+"/"+root+"/"+profiles[0]
                check_directions_evidence(name,device.report,args)
                row["status"]="ok"
            except Exception as error:
                row["status"]=str(error)
                print("FAIL",name,error,flush=True)
            finally:
                (report/"summary.json").write_text(json.dumps(rows,indent=2),encoding="utf-8")
        if full or rides:
            check_case("first-ride","--verify-first-ride")
            check_case("return-ride",portrait=True)
            check_case("delivery-road","--verify-delivery-road","--map=bloomsbury",portrait=True)
            check_case("pin-portrait","--verify-pin","--map=bloomsbury",portrait=True)
            check_case("nearby","--verify-nearby","--map=gdut",portrait=True)
            check_case("gate-recovery","--verify-gate-recovery","--map=bloomsbury",portrait=True)
            check_case("replay-route","--verify-replay-route","--map=bloomsbury",portrait=True)
            check_case("team-trail","--verify-team","--map=bloomsbury","--vehicle=trail")
            check_case("pursuit-pass",portrait=True)
            stops={label:(site,vehicle,stop,w<h) for label,site,vehicle,stop,(w,h) in outdoor_cases(("maps",))}
            for label in ("outdoor-park","outdoor-theatre","outdoor-grass","outdoor-tea-south"):
                site,vehicle,stop,portrait=stops[label]
                check_case(label,"--map="+site,"--vehicle="+vehicle,"--time=12:00",
                           stop=stop,portrait=portrait,timeout=240)
        if not (directions or rides) or full:
            check_case("landscape","--verify-ride-ui")
            check_case("portrait","--verify-ride-ui",portrait=True)
            check_case("lifecycle")
            check_case("protected-profile",portrait=True)
            check_case("environment","--verify-environment","--time=20:00","--sky=showers")
            check_case("storage","--verify-storage",portrait=True)
            check_case("traffic-stop","--verify-traffic-stop")
            check_case("390","--verify-bus","--map=bloomsbury")
            check_case("water","--verify-hazard","--map=tai-tam-tuk")
            check_case("mountain","--verify-hazard","--map=shunde")
            check_case("garage","--verify-bike-lab","--map=bloomsbury",portrait=True)
            check_case("trail-assembly","--verify-trail-assembly","--map=bloomsbury")
            check_case("trail-assembly-portrait","--verify-trail-assembly","--map=bloomsbury",portrait=True)
            check_case("phone","--verify-phone","--map=whut",portrait=True)
        if full:
            check_case("scenery","--verify-scenery")
            check_case("recovery","--verify-three-maps","--ride-frames=36")
            check_case("maps","--verify-eight-maps","--weather=rain","--map-loops=10","--ride-frames=90",timeout=900)
            check_case("timing","--verify-p4")
            check_case("practice","--verify-p5-practice")
            check_case("trail","--verify-p5-trail")
            check_case("assembly","--verify-assembly")
            check_case("motorcycle","--verify-trail-lab","--map=bloomsbury")
            check_case("workshop","--verify-workshop","--map=bloomsbury")
            check_case("story","--verify-story","--map=whut",portrait=True)
            check_case("skin","--verify-skin","--map=bloomsbury")
            check_case("playback","--verify-playback","--map=bloomsbury")
            check_case("friends","--verify-guest","--map=whut",friends=True)
        if full or directions or rides:
            check_case("exploration-portrait","--verify-explore","--map=bloomsbury",portrait=True)
        if full or directions:
            check_case("friends-speed","--verify-guest","--map=whut",friends=True,speed=True)
            check_case("friends-speed-map","--verify-guest","--map=whut",friends=True,speed=True,shared_map=True)
            check_case("visual-street","--verify-street","--map=whut",*VISUAL_FLAGS,timeout=240)
            check_case("visual-ride","--verify-perf-ride","--map=whut",*VISUAL_FLAGS,timeout=330)
            check_case("visual-recovery","--verify-three-maps","--ride-frames=36",*VISUAL_FLAGS,timeout=300)
        if seconds:
            name="visual-endurance" if directions else "endurance"
            flags=VISUAL_FLAGS if directions else ()
            check_case(name,f"--endurance-seconds={seconds}","--sky=changing","--wind=2,0",
                       "--gusts","--day-minutes=6","--time=12:00","--map=tai-tam-tuk",*flags,
                       timeout=max(301,seconds+180) if directions else seconds+180)
    failures=[r["name"] for r in rows if r["status"]!="ok"]
    print(len(rows)-len(failures),"passed,",len(failures),"failed",", ".join(failures))
    print(report/"summary.json")
    if not failures:
        rotate(report, full=full, series="" if full else "directions" if directions else "rides" if rides else "")
    return int(bool(failures))


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--prepare",action="store_true",help="Download Windows emulator, platform tools and the API 34 image")
    parser.add_argument("--full",action="store_true")
    parser.add_argument("--directions",action="store_true",help="Only exploration, speed rooms and combined graphics checks")
    parser.add_argument("--rides",action="store_true",help="First ride, return, courier, exploration and race review")
    parser.add_argument("--apk",type=Path,default=APK,help="APK to install in the disposable emulator")
    parser.add_argument("--endurance-seconds",type=int,default=0)
    args=parser.parse_args()
    if args.prepare: prepare()
    raise SystemExit(main(args.full,args.endurance_seconds,args.directions,args.apk.resolve(),args.rides))
