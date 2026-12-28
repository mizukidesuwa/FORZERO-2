"""Make a clean Windows x64 UCRT64 build, then test an actual extraction."""
from __future__ import annotations
import argparse
from release_version import WINDOWS, VERSION, BUILD
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED
from prepare_content import prepare as restore_content
from capture_retention import rotate
from runtime_content import ROOT, content, checked, digest
from third_party_licenses import common_binary_license_files, common_generated_licenses
from verify import FLAGS, evidence_dir, pending_windows, profile_exit, verification_save
from check_client_launch import check_launch


WINDOWS_EXTRAS = {
    "开始骑行.txt": ROOT / "docs/PLAY.txt",
    "摩托车改装说明.txt": ROOT / "docs/TRAIL_WORKSHOP.md",
    "tools/story/economy.json": ROOT / "tools/story/economy.json",
}


def portable_env():
    # The build machine has SDL3 and MinGW on PATH. Exclude both for this smoke test.
    env = os.environ.copy()
    env["PATH"] = os.pathsep.join([str(Path(env["SYSTEMROOT"])/"System32"),env["SYSTEMROOT"]])
    return env


def run_game(exe: Path, report: Path, label: str, *args: str):
    capture = report/label
    capture.mkdir(parents=True, exist_ok=True)
    with (report/f"{label}.log").open("wb") as output:
        result = subprocess.run([exe, "--headless", "--no-audio", "--save-dir="+(capture/"profile").as_posix(),
                                 "--capture-dir="+capture.as_posix(), *args],
                                 cwd=report, stdout=output, stderr=subprocess.STDOUT, env=portable_env(),
                                 timeout=240,creationflags=FLAGS)
    if result.returncode:
        raise RuntimeError(f"{label} exited {result.returncode}. See {report}/{label}.log")
    print(label, "OK", flush=True)


def package(build: Path, output: Path, jobs: int, visible=False, fsr31=False):
    compiler=shutil.which("g++.exe")
    if not compiler: raise RuntimeError("Place MSYS2 UCRT64 on PATH")
    gcc = Path(compiler).parent
    extra=["-G","Ninja"] if shutil.which("ninja") else []
    sdk=ROOT/"build/scratch/fsr31/sdk"
    if fsr31:
        import sys
        tools=ROOT/"tools/fsr31"
        subprocess.run([sys.executable,"-B",tools/"interop/build.py","--jobs",str(jobs)],check=True)
        subprocess.run([sys.executable,"-B",tools/"prepare.py"],check=True)
    extra.append("-DFORZERO_FSR31_DIR="+(sdk.as_posix() if fsr31 else ""))
    local=ROOT/"build/local-gcc"
    if (local/"cc1plus.exe").is_file():
        extra+=[f"-DCMAKE_{language}_FLAGS=-B{local.as_posix()}/" for language in ("C","CXX")]
    subprocess.run(["cmake","-S",ROOT,"-B",build,*extra,"-DFORZERO_REQUIRE_GAME=ON",
                    "-DFORZERO_WINDOWS_GUI=ON","-DCMAKE_BUILD_TYPE=Release"], cwd=ROOT, check=True)
    subprocess.run(["cmake","--build",build,"--target","forzero_app","--parallel",str(jobs)],
                   cwd=ROOT, check=True)
    files = content(build)
    files["FORZERO 2.exe"] = checked(build/"FORZERO 2.exe")
    for dll in ("SDL3.dll", "libgcc_s_seh-1.dll", "libiconv-2.dll","libwinpthread-1.dll", "libstdc++-6.dll"):
        files[dll] = checked(gcc/dll)
    for f in ("SDL3/LICENSE.txt","libgcc/COPYING.RUNTIME","libgcc/COPYING3",
              "libiconv/COPYING.LIB","libiconv/COPYING","libwinpthread/COPYING"):
        files["licenses/"+f] = checked(gcc.parent/"share/licenses"/f)
    for name, path in common_binary_license_files(ROOT).items():
        files["licenses/"+name] = path
    generated_licenses = common_generated_licenses(ROOT)
    if fsr31:
        private_sdl=ROOT/"build/scratch/fsr31-interop"
        files["SDL3.dll"]=checked(private_sdl/"out/SDL3.dll")
        files["licenses/SDL3/LICENSE.txt"]=checked(private_sdl/"SDL3-3.4.18/LICENSE.txt")
        files["amd_fidelityfx_vk.dll"]=checked(sdk/"amd_fidelityfx_vk.dll")
        generated_licenses["fsr31.txt"]=checked(sdk/"ffx_api.h").read_bytes().split(b"#pragma once",1)[0]
    files.update({name: checked(path) for name, path in WINDOWS_EXTRAS.items()})
    output.mkdir(parents=True,exist_ok=True)
    stamp = WINDOWS + ("-FSR31" if fsr31 else "")
    target = output/(stamp+".zip")
    report = evidence_dir("portable-check")
    with tempfile.TemporaryDirectory(dir=build, prefix="解压测试 -") as tmp:
        tmp = Path(tmp)
        staged = tmp / target.name
        with ZipFile(staged, "w", compression=ZIP_DEFLATED, compresslevel=6) as z:
            for name, src in files.items():
                z.write(src, f"{stamp}/{name}")
            for name, data in generated_licenses.items():
                z.writestr(f"{stamp}/licenses/{name}", data)
        with ZipFile(staged) as z:
            z.extractall(tmp)
        exe = tmp/stamp/"FORZERO 2.exe"
        identity = subprocess.check_output([exe,"--version"],cwd=tmp,env=portable_env(),creationflags=FLAGS,text=True).strip()
        if identity!=f"FORZERO 2 {VERSION} (build {BUILD})":
            raise RuntimeError("Wrong Windows version: "+identity)
        print(identity)
        check_launch(exe,tmp,portable_env())
        if visible:
            subprocess.run(profile_exit(exe,report),cwd=tmp,env=portable_env(),check=True,creationflags=FLAGS,timeout=300)
        else:
            pending_windows(report,["profile-exit"])
        run_game(exe,report,"travel","--verify-eight-maps","--ride-frames=32","--weather=rain")
        run_game(exe,report,"settings","--verify-environment","--sky=showers","--time=20:00")
        if fsr31:
            run_game(exe,report,"fsr31","--quality=clear","--fsr=quality","--fsr-algorithm=fsr31",
                     "--frame-generation","--map=yuehai","--exit-after-ticks=60")
            log=(report/"fsr31.log").read_bytes()
            if (b"FSR provider 3.1.4," not in log or b"FSR 3.1 active:" not in log
                    or b"FSR frame generation active:" not in log or b"frameGeneration=1" not in log):
                raise RuntimeError(f"Packaged FSR 3.1 failed to activate. See {report}/fsr31.log")
        run_game(exe,report,"ride","--verify-ride-ui")
        run_game(exe,report,"first-ride","--verify-first-ride")
        first=verification_save(report/"first-ride.log",report/"first-ride/profile")
        run_game(exe,report,"return-ride","--verify-return-ride="+first)
        run_game(exe,report,"exploration","--verify-explore","--map=bloomsbury")
        run_game(exe,report,"scenery-map","--verify-pin","--map=bloomsbury")
        run_game(exe,report,"delivery-road","--verify-delivery-road","--map=bloomsbury")
        run_game(exe,report,"controller","--verify-controller")
        run_game(exe,report,"storage","--verify-storage")
        run_game(exe,report,"scenery","--verify-scenery")
        run_game(exe,report,"traffic-stop","--verify-traffic-stop")
        run_game(exe,report,"water","--verify-hazard","--map=tai-tam-tuk")
        run_game(exe,report,"mountain","--verify-hazard","--map=shunde")
        run_game(exe,report,"london-bus","--verify-bus","--map=bloomsbury")
        run_game(exe,report,"phone","--verify-phone","--map=whut")
        run_game(exe,report,"bike","--verify-bike-lab","--map=bloomsbury")
        run_game(exe,report,"motorcycle","--verify-trail-lab","--map=bloomsbury")
        run_game(exe,report,"trail-assembly","--verify-trail-assembly","--map=bloomsbury")
        run_game(exe,report,"story","--verify-story","--map=whut")
        run_game(exe,report,"story-economy","--verify-story-economy","--map=whut")
        run_game(exe,report,"skin","--verify-skin","--map=bloomsbury")
        run_game(exe,report,"workshop","--verify-workshop","--map=bloomsbury")
        saved=verification_save(report/"workshop.log",report/"workshop/profile")
        run_game(exe,report,"reopen","--verify-workshop-reopen="+saved,"--map=bloomsbury")
        staged.replace(target)
    rotate(report)
    print(f"{target} ({target.stat().st_size:,} bytes) SHA256 {digest(target)}")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("-j",type=int,default=8)
    parser.add_argument("--fsr31",action="store_true",help="Include the Windows Vulkan FSR 3.1 provider and private SDL")
    parser.add_argument("--visible",action="store_true",help="Also test closing real windows in the extracted package")
    args=parser.parse_args()
    restore_content(runtime_only=True)
    obj=ROOT/("build/scratch/fsr31/app" if args.fsr31 else "build/portable-obj")
    package(obj,ROOT/"build/delivery",args.j,args.visible,args.fsr31)
