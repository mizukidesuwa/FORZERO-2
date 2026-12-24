"""Run the actual x86_64 Android client on a selected project emulator.
ADB is used for launch, test fixtures, evidence and a loopback connection only.
"""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import subprocess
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
        if not serial.startswith("emulator-") or self.shell("getprop ro.kernel.qemu").strip()!=b"1":
            raise ValueError("Use the dedicated Android emulator")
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

    def run(self, args: list[str], friends=False, timeout=160, *, shared_map=False, picker=None):
        self.shell("am force-stop "+PACKAGE)
        self.private("mkdir -p "+self.path)
        capture=self.private("pwd").decode().strip()+"/"+self.path
        settings=[*args,"--no-audio","--save-dir="+capture+"/test","--capture-dir="+capture]
        self.private("cat > files/qa/args.txt",data=("\n".join(settings)+"\n").encode())
        host=None
        reverse=None
        try:
            if friends:
                if shared_map:
                    source=ROOT/"tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json"
                    (self.report/"room-map.json").write_bytes(source.read_bytes())
                for name,body in [("cross-map.txt","whut\n"),("scenario.txt","map\n" if shared_map else "custom\n")]:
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
                match=re.fullmatch(r"FZ2-1 127\.0\.0\.1:(\d+)#[A-Z2-9]{8}\s*",invitation)
                if not match: raise RuntimeError("Invalid local host invitation")
                target="tcp:"+match.group(1)
                self.adb("reverse","--no-rebind",target,target)
                reverse=target
                self.put("invite.txt",invitation)
            self.shell("am start -W -n "+PACKAGE+"/.EmulatorActivity")
            pid=self.shell("pidof -s "+PACKAGE,check=False).decode().strip()
            if not pid.isdigit(): raise RuntimeError("Missing Android process")
            print("Launched",pid,settings,flush=True)
            if picker: picker(self)
            limit=time.monotonic()+timeout
            sent=False
            while time.monotonic()<limit:
                if friends and not sent:
                    ack=self.private("cat "+self.path+"/guest-complete.txt",check=False).decode()
                    if ack.strip()==invitation.strip():
                        (self.report/"guest-complete.txt").write_text(invitation,encoding="ascii")
                        sent=True
                recent=self.adb("logcat","-d","-v","brief","--pid",pid)
                if timeout>300:
                    (self.report/"progress.log").write_bytes(recent)
                if b"FORZERO client completed" in recent: break
                if not self.shell("pidof -s "+PACKAGE,check=False).strip(): break
                if host and host.poll() not in (None,0): break
                time.sleep(10 if timeout>300 else .5)
            logs=self.adb("logcat","-d","-v","brief","--pid",pid)
            (self.report/"android.log").write_bytes(logs)
            if b"FORZERO client completed result=0" not in logs:
                print(logs[-1800:].decode(errors="replace"))
                raise RuntimeError("No successful Android exit")
            if host and (not sent or host.wait(timeout=15)!=0):
                raise RuntimeError("Cross-platform race failed, see host.log")
            print("[PASS]", " ".join(args),flush=True)
        finally:
            if reverse: self.adb("reverse","--remove",reverse,check=False)
            if host and host.poll() is None:
                host.terminate()
                host.wait(timeout=10)
            (self.report/"last.png").write_bytes(self.adb("exec-out","screencap","-p"))
            self.collect()


if __name__=="__main__":
    ap=argparse.ArgumentParser()
    ap.add_argument("--serial",default="emulator-5582")
    ap.add_argument("--port",type=int,default=5057)
    ap.add_argument("--install",action="store_true")
    ap.add_argument("--friends",action="store_true")
    ap.add_argument("--timeout",type=int,default=160)
    ap.add_argument("args",nargs=argparse.REMAINDER)
    options=ap.parse_args()
    device=TestDevice(options.serial,options.port)
    if options.install:
        device.adb("install","-r",str(APK))
    cli=options.args[1:] if options.args[:1]==["--"] else options.args
    if options.friends:
        cli=["--verify-guest","--map=whut"]
    device.run(cli or ["--verify-environment","--sky=showers","--time=20:00"],options.friends,options.timeout)
    rotate(device.report)
