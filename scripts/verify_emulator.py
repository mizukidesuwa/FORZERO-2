"""Run the actual x86_64 Android client on a selected project emulator.
ADB is used for launch, test fixtures, evidence and a loopback connection only.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import subprocess
import sys
import time

from release_version import EMULATOR
from capture_retention import rotate
from runtime_content import ROOT

PACKAGE = "org.forzero.ride"
APK = ROOT/"build-emulator"/EMULATOR
ADB = ROOT/"build/mobile-tools/platform-tools/adb.exe"


class TestDevice:
    def __init__(self, serial: str, port: int, report: Path | None = None):
        self.command = [str(ADB), "-P", str(port), "-s", serial]
        if not serial.startswith("emulator-"):
            raise ValueError("Use the dedicated Android emulator")
        # ADB can briefly lose the transport after an activity shuts down.
        # Retry only the read-only identity probe before touching the app.
        deadline=time.monotonic()+12
        while True:
            try:
                identity=self.shell("getprop ro.kernel.qemu").strip()
            except subprocess.CalledProcessError as error:
                if time.monotonic()>=deadline:
                    raise RuntimeError("Emulator identity probe failed: "+
                                       error.stderr.decode(errors="replace").strip()) from error
                time.sleep(.5)
                continue
            if identity!=b"1":
                raise ValueError("Use the dedicated Android emulator")
            break
        self.case = "test-"+str(time.time_ns())
        self.path = "files/qa/"+self.case
        self.report = report or ROOT/"build-emulator"/"checks"/self.case
        self.report.mkdir(parents=True,exist_ok=True)
        print("Evidence", self.report, flush=True)

    def adb(self, *args, check=True, data=None):
        return subprocess.run([*self.command,*args],input=data,stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, check=check,timeout=100).stdout

    def shell(self, command, **kw):
        return self.adb("shell","-T",command,**kw)

    def private(self, command, **kw):
        return self.shell(f"run-as {PACKAGE} sh -c '{command}'",**kw)

    def read_bytes(self, path):
        # shell output can translate LF to CRLF on Windows.
        return self.adb("exec-out","run-as",PACKAGE,"cat",path)

    def put(self, name, content):
        self.private("cat > "+self.path+"/"+name,data=content.encode())

    def collect(self):
        for name in self.private("ls "+self.path).decode().splitlines():
            if re.fullmatch(r"[A-Za-z0-9_.-]+\.bmp",name):
                path=f"{self.path}/{name}"
                blob=self.read_bytes(path)
                if hashlib.sha256(blob).hexdigest()!=self.private("sha256sum "+path).decode().split()[0]:
                    raise ValueError("Capture altered in transit: "+name)
                (self.report/name).write_bytes(blob)

    def check_speed_results(self, logs, shared_map):
        host_logs=(self.report/"host.log").read_text(encoding="utf-8",errors="replace")
        guest_logs=logs.decode("utf-8",errors="replace")
        def standings(body,local_role):
            rows=re.findall(r"(房主|骑手 2)(（我）)?\s*(\d+\.\d+) 秒\s+保速达成\s+(\d+) 胜\s+(\d+) 分([^\r\n]*)",body)
            if len(rows)!=2 or {row[0] for row in rows}!={"房主","骑手 2"}:
                raise RuntimeError("Expected two distinct speed standings")
            if [row[0] for row in rows if row[1]]!=[local_role]:
                raise RuntimeError("Unexpected local seat in speed standings")
            return {seat:{"seconds":float(seconds),"wins":int(wins),"points":int(points),
                          "champion":"冠军" in tail} for seat,_,seconds,wins,points,tail in rows}
        host_results=standings(host_logs,"房主")
        guest_results=standings(guest_logs,"骑手 2")
        if host_results!=guest_results:
            raise RuntimeError("Host and guest did not report the same two speed results")
        if "[guest] resumed same seat and race after socket loss" not in guest_logs:
            raise RuntimeError("Guest did not resume the same challenge round")
        if shared_map and "[PASS] guest verified temporary map, raced, reconnected and returned to whut" not in guest_logs:
            raise RuntimeError("Guest did not leave the temporary map")
        guest_profiles=self.private("find "+self.path+"/test -name activities.json").decode().splitlines()
        host_profiles=list((self.report/"host-profile").rglob("activities.json"))
        if len(guest_profiles)!=1 or len(host_profiles)!=1:
            raise RuntimeError("Expected one activity profile per role")
        host_bytes=host_profiles[0].read_bytes()
        guest_bytes=self.read_bytes(guest_profiles[0])
        (self.report/"host-activities.json").write_bytes(host_bytes)
        (self.report/"guest-activities.json").write_bytes(guest_bytes)
        if shared_map and self.private("find "+self.path+"/test -name maps.json").strip():
            raise RuntimeError("The room's temporary map was added to the guest library")
        def result(raw,seat):
            data=json.loads(raw)
            keys=data["discovered"]["@explore:1:friends"]
            prefix="cycle-crossing@1#" if shared_map else "bloomsbury@"
            if len(keys)!=1 or not keys[0].startswith(prefix):
                raise RuntimeError("Missing or unexpected friend challenge in activity profile")
            best=data["bestByKey"]["@explore:1:speed:"+keys[0]]
            # The activity stores the interval from the first gate, while
            # standings display the complete race time rounded to milliseconds.
            if not math.isfinite(best) or not 0<best<=host_results[seat]["seconds"]*1000+.5:
                raise RuntimeError("Invalid speed challenge time")
            return keys[0],best
        host_key,host_best=result(host_bytes,"房主")
        guest_key,guest_best=result(guest_bytes,"骑手 2")
        if host_key!=guest_key:
            raise RuntimeError("Different challenge identity in the two activity profiles")
        (self.report/"speed-results.json").write_text(json.dumps({
            "challenge":host_key,"standings":host_results,
            "hostBestMs":host_best,"guestBestMs":guest_best,
            "temporaryMapReturned":True if shared_map else None},indent=2),encoding="utf-8")
        print("[PASS] FZ2-C1 standings, reconnect and activity profiles",host_results,flush=True)

    def run(self, args: list[str], friends=False, timeout=160, *, shared_map=False, speed=False, picker=None,
            stream_logs=False):
        if (shared_map or speed) and not friends:
            raise ValueError("Shared map and speed challenge require friends mode")
        self.shell("am force-stop "+PACKAGE)
        self.private("mkdir -p "+self.path)
        capture=self.private("pwd").decode().strip()+"/"+self.path
        settings=[*args,"--no-audio","--save-dir="+capture+"/test","--capture-dir="+capture]
        self.private("cat > files/qa/args.txt",data=("\n".join(settings)+"\n").encode())
        host=None
        reverse=None
        collector=None
        log_path=self.report/"android.log"
        try:
            if friends:
                if shared_map:
                    source=ROOT/"tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json"
                    (self.report/"room-map.json").write_bytes(source.read_bytes())
                if speed:
                    scenario="speed-map" if shared_map else "speed"
                else:
                    scenario="map" if shared_map else "custom"
                for name,body in [("cross-map.txt","whut\n"),("scenario.txt",scenario+"\n")]:
                    self.put(name,body)
                    (self.report/name).write_text(body,encoding="utf-8")
                with (self.report/"host.log").open("wb") as stream:
                    host=subprocess.Popen([ROOT/"build/FORZERO 2.exe","--verify-host","--map=bloomsbury",
                        "--no-audio","--wind=2,0","--gusts","--time=18:30",
                        "--capture-dir="+self.report.as_posix(),"--save-dir="+(self.report/"host-profile").as_posix()],
                        stdout=stream,stderr=subprocess.STDOUT,cwd=ROOT,
                        creationflags=subprocess.CREATE_NO_WINDOW)
                until=time.monotonic()+20
                invite=self.report/"invite.txt"
                while time.monotonic()<until and host.poll() is None:
                    if invite.exists() and invite.stat().st_size: break
                    time.sleep(.08)
                invitation=invite.read_text(encoding="ascii")
                prefix="FZ2-C1" if speed else "FZ2-1"
                match=re.fullmatch(prefix+r" 127\.0\.0\.1:(\d+)#[A-Z2-9]{8}\s*",invitation)
                if not match: raise RuntimeError("Invalid local host invitation")
                target="tcp:"+match.group(1)
                self.adb("reverse","--no-rebind",target,target)
                reverse=target
                self.put("invite.txt",invitation)
            self.shell("am start -W -n "+PACKAGE+"/.EmulatorActivity")
            pid=self.shell("pidof -s "+PACKAGE,check=False).decode().strip()
            if not pid.isdigit(): raise RuntimeError("Missing Android process")
            print("Launched",pid,settings,flush=True)
            if stream_logs or timeout>300:
                # A live PID-filtered stream retains startup and all samples
                # even if the device's logcat ring wraps during a long run.
                with log_path.open("wb") as output, (self.report/"logcat.err").open("wb") as errors:
                    collector=subprocess.Popen([*self.command,"logcat","-v","brief","--pid",pid],
                                               stdout=output,stderr=errors,
                                               creationflags=subprocess.CREATE_NO_WINDOW)
            if picker: picker(self)
            limit=time.monotonic()+timeout
            sent=False
            while time.monotonic()<limit:
                if friends and not sent:
                    ack=self.private("cat "+self.path+"/guest-complete.txt",check=False).decode()
                    if ack.strip()==invitation.strip():
                        (self.report/"guest-complete.txt").write_text(invitation,encoding="ascii")
                        sent=True
                if collector:
                    if collector.poll() is not None:
                        raise RuntimeError("Continuous logcat stopped; see logcat.err and android.log")
                    with log_path.open("rb") as log:
                        log.seek(max(0,log.seek(0,2)-65536))
                        recent=log.read()
                else:
                    recent=self.adb("logcat","-d","-v","brief","--pid",pid)
                if b"FORZERO client completed" in recent: break
                if not self.shell("pidof -s "+PACKAGE,check=False).strip(): break
                if host and host.poll() not in (None,0): break
                time.sleep(10 if timeout>300 else .5)
            if collector:
                # Drain the last native lines after PID disappearance.
                time.sleep(.5)
                if collector.poll() is None:
                    collector.terminate()
                    collector.wait(timeout=10)
                logs=log_path.read_bytes()
            else:
                logs=self.adb("logcat","-d","-v","brief","--pid",pid)
                log_path.write_bytes(logs)
            if b"FORZERO client completed result=0" not in logs:
                print(logs[-1800:].decode(errors="replace"))
                raise RuntimeError("No successful Android exit")
            if friends and not sent:
                ack=self.private("cat "+self.path+"/guest-complete.txt",check=False).decode()
                if ack.strip()==invitation.strip():
                    (self.report/"guest-complete.txt").write_text(invitation,encoding="ascii")
                    sent=True
            if host and (not sent or host.wait(timeout=15)!=0):
                raise RuntimeError("Cross-platform race failed, see host.log")
            if speed:
                self.check_speed_results(logs,shared_map)
            print("[PASS]", " ".join(args),flush=True)
        finally:
            failed=sys.exc_info()[0] is not None
            if collector and collector.poll() is None:
                collector.terminate()
                collector.wait(timeout=10)
            if reverse: self.adb("reverse","--remove",reverse,check=False)
            if host and host.poll() is None:
                host.terminate()
                host.wait(timeout=10)
            try:
                (self.report/"last.png").write_bytes(self.adb("exec-out","screencap","-p"))
                self.collect()
            except Exception as error:
                (self.report/"capture-error.txt").write_text(str(error),encoding="utf-8")
                if not failed:
                    raise


if __name__=="__main__":
    ap=argparse.ArgumentParser()
    ap.add_argument("--serial",default="emulator-5582")
    ap.add_argument("--port",type=int,default=5057)
    ap.add_argument("--install",action="store_true")
    ap.add_argument("--friends",action="store_true")
    ap.add_argument("--speed",action="store_true",help="Join a Windows speed challenge room")
    ap.add_argument("--shared-map",action="store_true",help="Join a room sharing a temporary player map")
    ap.add_argument("--timeout",type=int,default=160)
    ap.add_argument("args",nargs=argparse.REMAINDER)
    options=ap.parse_args()
    device=TestDevice(options.serial,options.port)
    if options.install:
        device.adb("install","-r",str(APK))
    cli=options.args[1:] if options.args[:1]==["--"] else options.args
    if options.friends or options.speed or options.shared_map:
        cli=["--verify-guest","--map=whut"]
    device.run(cli or ["--verify-environment","--sky=showers","--time=20:00"],
               options.friends or options.speed or options.shared_map,options.timeout,
               speed=options.speed,shared_map=options.shared_map)
    rotate(device.report)
