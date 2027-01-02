"""Reproducible Windows client checks. No reads or writes of player saves.

python -X utf8 scripts/verify.py --build                # build, contracts, launch
python -X utf8 scripts/verify.py --full                 # all background checks
python -X utf8 scripts/verify.py --suite renderer-window --visible  # presentation and fullscreen
python -X utf8 scripts/verify.py --full --visible       # include native window checks
python -X utf8 scripts/verify.py --suite rides maps     # focused rerun
"""
from __future__ import annotations
import argparse
import atexit
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import time
from capture_retention import rotate, storage_report
from outdoor_cases import outdoor_cases, outdoor_source
from ride_capture import bmp_pixels
from runtime_content import ROOT, WORKSHOP, checked
from storage_policy import acquire_lock_handle

BUILD=ROOT/"build"
SUITES=("core","launch","rides","maps","venues","performance","garage","stories","activities","workshops","friends","renderer-window")
# --full must remain safe to run unattended. Window transitions require explicit opt-in.
FULL_SUITES=tuple(suite for suite in SUITES if suite != "renderer-window")
# CMake can configure a subset on hosts with missing tools or reference data.
# Fail an acceptance run if an essential contract silently disappeared.
CONTRACTS={"atomic_file","binary_reader","engine_standalone","motion_standalone","staged_load","exploration","segments","world_events","view_history_check","lighting_check","transfer_check","baked_transfers","ui_copy","drive","grades","world_queries","workshop_six_maps","workshop_routes",
           "workshop_ride","official_ride","official","official_bike","touch_v8","ride_audio","music_stream",
           "friends","bike_mechanics","bike_bench","assembly_ride","trail_assembly","garage",
           "archive","profile","playback","map_package","scenery","environment","client_launch",
           "baked_scenes","baked_paints","font","style","roadside","skin","support_motion","career","career_runtime",
           "phone","story","story_economy","story_standalone","package","venues","rivals","activities","city_map","traffic","planar_contact",
           "light_body","traffic_objects","traffic_clearance","free_traffic","frame_prepare","breakable","barrier"}
FLAGS=getattr(subprocess,"CREATE_NO_WINDOW",0)


def powershell_exe() -> str:
    return shutil.which("pwsh") or shutil.which("powershell") or "powershell"


def ps_command(script, *args):
    return [powershell_exe(), "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", script, *args]


def evidence_dir(group):
    stamp=datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    folder=BUILD/group/stamp
    folder.mkdir(parents=True)
    print("Evidence",folder,flush=True)
    return folder


def pending_windows(folder, names):
    path=folder/"visible-required.json"
    path.write_text(json.dumps(names,indent=2),encoding="utf-8")
    print("NOT RUN (requires --visible):",", ".join(names),path,flush=True)


class Report:
    def __init__(self,visible=False):
        self.visible=visible
        self.pending=[]
        self.folder=evidence_dir("acceptance")
        self._lock=acquire_lock_handle(self.folder,"verify")
        atexit.register(self._lock.release)
        self.rows=[]
        self.started=time.monotonic()
        self.index=0

    def defer_window(self,label):
        self.pending.append(label)
        pending_windows(self.folder,self.pending)

    def window_check(self,label,*args,**kwargs):
        if self.visible:
            return self.run(label,*args,**kwargs)
        self.defer_window(label)

    def run(self,label,*args,timeout=360,validate=None):
        self.index+=1
        path=self.folder/(label+".log")
        argv=[str(x) for x in args]
        start=time.monotonic()
        since_start=round(start-self.started,1)
        print(f"[{self.index}] Run {label} (+{since_start}s)",flush=True)
        status="ok"
        with path.open("wb") as log:
            try:
                result=subprocess.run(argv,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,
                                      timeout=timeout,creationflags=FLAGS)
                if result.returncode: status=f"exit {result.returncode}"
            except (OSError,subprocess.TimeoutExpired) as e:
                status=str(e)
        if status=="ok" and validate:
            try: validate(path)
            except (ValueError,KeyError,RuntimeError,OSError) as e: status=str(e)
        elapsed=round(time.monotonic()-start,2)
        total=round(time.monotonic()-self.started,1)
        self.rows.append({"name":label,"status":status,"seconds":elapsed,
                          "command":subprocess.list2cmdline(argv),"log":path.name})
        summary=self.folder/"summary.json"
        summary.write_text(json.dumps(self.rows,ensure_ascii=False,indent=2),encoding="utf-8")
        if status!="ok":
            print(f"[{self.index}] FAIL {label} {status} {path} (total {total}s)",flush=True)
            print("\n".join(path.read_text(encoding="utf-8",errors="replace").splitlines()[-8:]))
        else:
            print(f"[{self.index}] OK {label} {elapsed}s (total {total}s)",flush=True)
        return status=="ok"

    def game(self,label,check,*options,size=(1280,720),timeout=300,validate=None):
        if "--fullscreen" in options and not self.visible:
            return self.defer_window(label)
        dest=self.folder/label
        dest.mkdir()
        args=[BUILD/"FORZERO 2.exe","--verify-"+check,"--visible" if self.visible else "--headless",
              "--no-audio",f"--width={size[0]}",
              f"--height={size[1]}","--save-dir="+(dest/"profiles").as_posix(),
              "--capture-dir="+dest.as_posix(),*options]
        return self.run(label,*args,timeout=timeout,validate=validate)

    def result(self):
        names=[r["name"] for r in self.rows if r["status"]!="ok"]
        print(len(self.rows)-len(names),"passed,",len(names),"failed",", ".join(names))
        if self.pending:
            print("Window checks outstanding (rerun with --visible):",", ".join(self.pending))
        print(self.folder/"summary.json")
        self._lock.release()
        storage_report()
        return 1 if names else 0


def profile_exit(exe: Path, folder: Path):
    return ps_command(ROOT/"scripts/check_profile_exit.ps1",
                      "-Executable",exe,"-CaseDirectory",folder/"profile-exit")


def registration(path):
    tests={t["name"] for t in json.loads(path.read_bytes())["tests"]}
    if missing:=CONTRACTS-tests:
        raise ValueError("Missing contracts: "+", ".join(sorted(missing)))


def offscreen_frames(path):
    log=path.read_text(encoding="utf-8",errors="replace")
    if ("[HEADLESS]" not in log or " present=offscreen " not in log or
            " validFrames=4 skippedFrames=0 " not in log):
        raise ValueError("Expected four complete offscreen frames without presentation")


def framing_captures(log: Path):
    root=log.with_suffix("")
    expected={root/f"{weather}-{pose}.bmp" for weather in ("day","rain")
              for pose in ("dam-start","bend-entry","bend-apex","bend-exit")}
    reported=[Path(line.split(" saved=",1)[1]) for line in log.read_text(encoding="utf-8").splitlines()
              if line.startswith("[FRAMING]") and " saved=" in line]
    if len(reported)!=len(expected) or set(reported)!=expected or set(root.glob("*.bmp"))!=expected:
        raise ValueError(f"Expected eight local framing captures in {root}, got {reported}")
    seen=set()
    for path in expected:
        pixels=bmp_pixels(path, (1600,900))
        rgb={bytes(pixels[i:i+3]) for i in range(0,len(pixels),4*173)}
        key=hashlib.sha256(pixels).digest()
        if len(rgb)<64 or key in seen:
            raise ValueError(f"Blank or duplicate framing capture: {path}")
        seen.add(key)


def verification_save(log: Path, root: Path):
    text=log.read_text(encoding="utf-8",errors="replace")
    saved=next((line.split("Save root ",1)[1].strip() for line in text.splitlines() if "Save root " in line),"")
    if not saved or not Path(saved).resolve().is_relative_to(root.resolve()):
        raise RuntimeError(f"{log.name} did not report its isolated save directory")
    return saved


def run(suites,build=False,visible=False):
    report=Report(visible)
    if build and not report.run("build",*ps_command("scripts/build.ps1","-LocalGcc","-RequireGame"),timeout=1500):
        return report.result()
    checked(BUILD/"FORZERO 2.exe")
    game=report.game
    portrait=(414,896)
    london="--map=bloomsbury"
    whut="--map=whut"
    if "core" in suites:
        report.run("content",sys.executable,"-X","utf8","scripts/prepare_content.py","--check")
        report.run("registration","ctest","--test-dir",BUILD,"--show-only=json-v1",validate=registration)
        report.run("ctest","ctest","--test-dir",BUILD,"--parallel","5","--output-on-failure","--no-tests=error",timeout=900)
    if "launch" in suites:
        if not visible:
            report.run("headless-frames",BUILD/"FORZERO 2.exe","--headless","--exit-after-frames=4",
                       "--save-dir="+(report.folder/"headless-frames").as_posix(),timeout=30,validate=offscreen_frames)
        report.window_check("profile-exit",*profile_exit(BUILD/"FORZERO 2.exe",report.folder))
        game("ride-window","ride-ui")
        game("ride-phone","ride-ui",size=portrait)
        game("ride-cutout","ride-ui","--simulate-cutout",size=(896,414))
        game("ride-cutout-portrait","ride-ui","--simulate-cutout",size=portrait)
        game("gamepad","controller")
        game("ride-fullscreen","ride-ui","--fullscreen")
        game("settings","environment","--sky=showers","--time=20:00")
        game("settings-portrait","environment",size=portrait)
        game("storage","storage")
        game("storage-portrait","storage",size=portrait)
    if "rides" in suites:
        if game("first-ride","first-ride"):
            saved=verification_save(report.folder/"first-ride.log",report.folder/"first-ride/profiles")
            game("return-ride","return-ride="+saved,size=portrait)
        for vehicle in ("bike","trail"):
            extra=["--trail"] if vehicle=="trail" else []
            report.run("courses-"+vehicle,BUILD/"forzero_official_bike_check.exe","--all",*extra,timeout=900)
        game("courses-ui","courses","--map=tai-tam-tuk")
        game("designed-ui","designed",whut,size=portrait)
        game("time-trial","p4")
        game("practice","p5-practice")
        game("trail","p5-trail")
        game("playback","playback",london,size=portrait)
    for label, site, vehicle, stop, size in outdoor_cases(suites):
        source = report.folder / (label + ".txt")
        source.write_text(outdoor_source(stop), encoding="utf8")
        extra = ["--simulate-cutout"] if size[0] <= 896 else []
        # Allow time for the client's complete ride and arrival checks even
        # on long detours. The client enforces its own simulated time limit.
        meters = stop.get("meters", 0) if isinstance(stop, dict) else 0
        game(label, "outdoor="+source.as_posix(), "--map="+site, "--vehicle="+vehicle,
             "--time=12:00", *extra, size=size, timeout=max(300, 60 + meters*.65))
    if "maps" in suites:
        game("collision","collision","--external-model=assets/external/dam-roadblock.glb")
        game("framing","framing",size=(1600,900),validate=framing_captures)
        game("scenery","scenery")
        game("scenery-portrait","scenery",size=portrait)
        game("scenery-cutout","scenery","--simulate-cutout",size=(896,414))
        game("street-whut","street",whut)
        game("street-lake","street","--map=shunde2")
        game("traffic-stop","traffic-stop")
        game("traffic-stop-trail","traffic-stop","--vehicle=trail",size=portrait)
        game("water","hazard","--map=tai-tam-tuk")
        game("mountain","hazard","--map=shunde")
        game("gate-recovery","gate-recovery",london,size=portrait)
        game("replay-route","replay-route",london,size=portrait)
        game("recovery","three-maps","--ride-frames=90")
        from verify_map_memory import summarize as check_tour
        game("revisits","eight-maps","--map-loops=10","--ride-frames=90","--weather=rain",
             timeout=900,validate=check_tour)
    if "renderer-window" in suites:
        if not visible:
            raise ValueError("Window acceptance requires --visible")
        if "launch" not in suites:
            report.window_check("profile-exit",*profile_exit(BUILD/"FORZERO 2.exe",report.folder),"-VerifyRestore")
            game("ride-window","ride-ui")
            game("gamepad","controller")
            game("ride-fullscreen","ride-ui","--fullscreen")
        if "garage" not in suites:
            game("trail-assembly-fullscreen","trail-assembly",london,"--fullscreen")
    if "performance" in suites or "renderer-window" in suites:
        from measure_performance import check_fixture
        options=("--quality=clear","--render-scale=100","--present-mode=immediate","--warmup-frames=120")
        game("avenue","perf-ride",*options,validate=lambda p:check_fixture(p,"ride"))
        game("map-transfers","perf-maps","--map-loops=2",*options,validate=lambda p:check_fixture(p,"maps"))
        game("gate-reuse","ride-ui","--perf-frames",*options,validate=lambda p:check_fixture(p,"gates"))
        if not visible:
            # The fixtures above check functional invariants, not presentation latency.
            report.defer_window("display-performance")
    if "garage" in suites:
        for menu in ("assembly","trail-assembly","bike-lab","trail-lab"):
            game(menu,menu,london)
            game(menu+"-portrait",menu,london,size=portrait)
        game("trail-assembly-fullscreen","trail-assembly",london,"--fullscreen")
        game("trail-assembly-cutout","trail-assembly",london,"--simulate-cutout",size=(896,414))
        game("style","style","--try-bedford",london)
        game("skin","skin",london,size=portrait)
    if "stories" in suites:
        for name in ("phone","arcade","story","story-economy"): game(name,name,whut,size=portrait)
        game("budget","budget",london)
    if "activities" in suites:
        game("exploration","explore",london)
        game("nearby","nearby","--map=gdut",size=portrait)
        game("nearby-direct","nearby","--map=tai-tam-tuk")
        game("road-links","road-links","--map=shunde2",size=portrait)
        for campus in ("gdut","whut","zzu"):
            game("building-"+campus,"building","--map="+campus,size=portrait)
        game("building-scene","building-scene",whut)
        game("events","events",whut)
        game("events-trail","events","--vehicle=trail","--weather=rain",size=(896,414))
        for name in ("team","chase","delivery","delivery-road","pin"):
            game(name,name,london,size=portrait if name=="delivery" else (1280,720))
        game("pursuit-pass","chase="+(ROOT/"tools/activities/pursuit-pass.json").as_posix(),size=portrait)
        game("pin-portrait","pin",london,size=portrait)
        for site in ("yuehai","whut","bloomsbury"): game("bus-"+site,"bus","--map="+site)
    if "workshops" in suites:
        for campus in WORKSHOP:
            if not game("workshop-"+campus,"workshop","--map="+campus): continue
            saved=verification_save(report.folder/("workshop-"+campus+".log"),report.folder)
            game("reopen-"+campus,"workshop-reopen="+saved,"--map="+campus)
    if "friends" in suites:
        for name in ("Cruise","default","Custom","Chase","District","SharedMap","Speed","SpeedMap"):
            extra=[] if name=="default" else ["-Speed","-SharedMap"] if name=="SpeedMap" else ["-"+name]
            label="friends-"+name
            report.run(label,*ps_command("tools/friends/verify.ps1",
                       "-BuildDirectory",BUILD.relative_to(ROOT).as_posix(),
                       "-CaseDirectory",(report.folder/label).relative_to(ROOT).as_posix(),
                       *(["-Visible"] if visible else []),*extra))
    status=report.result()
    if not status:
        rotate(report.folder, full=set(suites)==set(FULL_SUITES),series="visible" if visible else "headless")
    return status


if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--build",action="store_true")
    p.add_argument("--visible",action="store_true",help="Show game windows and run native window checks")
    group=p.add_mutually_exclusive_group()
    group.add_argument("--full",action="store_true")
    group.add_argument("--suite",choices=SUITES,nargs="+",default=["core","launch"])
    args=p.parse_args()
    if "renderer-window" in args.suite and not args.visible:
        p.error("renderer-window requires explicit --visible")
    sys.exit(run(FULL_SUITES if args.full else args.suite,args.build,args.visible))
