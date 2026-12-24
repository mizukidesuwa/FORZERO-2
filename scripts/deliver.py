"""Rebuild local deliverables or inspect a prepared set. No network publishing.

The optional comparison is an observation from two installed engines. Do not
generate or modify cross-generation data as part of a normal release build.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path, PurePosixPath
import subprocess
import sys
import time
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from runtime_content import ROOT, RIDE_AUDIO_SOURCES, runtime_assets, checked, digest
from release_version import WINDOWS as WIN, ANDROID, APPLE, SOURCE as PACK, CHECKSUMS, COMPARISON as REVIEW
from source_kit import sources
from package_windows import WINDOWS_EXTRAS

OUT=ROOT/"build/delivery"


def check_clean_worktree():
    if not (ROOT / ".git").exists():
        return
    status = subprocess.check_output(
        ["git", "status", "--porcelain"], cwd=ROOT, text=True, encoding="utf-8"
    ).splitlines()
    if status:
        raise RuntimeError(
            f"Working tree has {len(status)} uncommitted path(s). "
            "Commit or stash changes first, or pass --allow-dirty to override."
        )


def build(prepare,emulator,allow_dirty=False):
    if not allow_dirty:
        check_clean_worktree()
    mobile=["--prepare"] if prepare else []
    steps=[
        ("verify",("--build","--full")),
        ("package_windows",()),
        ("build_android",tuple(mobile)),
    ]
    if emulator:
        steps.extend([
            ("build_android",("--emulator",)),
            ("emulator_suite",("--full",*mobile)),
        ])
    steps.extend([
        ("ios_kit",tuple(mobile)),
        ("source_kit",("--verify",)),
    ])
    started=time.monotonic()
    total=len(steps)
    for index,(name,args) in enumerate(steps,start=1):
        step_start=time.monotonic()
        print(f"[{index}/{total}] Running {name} {' '.join(args)}".rstrip(),flush=True)
        subprocess.run([sys.executable,"-X","utf8","scripts/"+name+".py",*args],cwd=ROOT,check=True)
        elapsed=round(time.monotonic()-step_start,1)
        since=round(time.monotonic()-started,1)
        print(f"[{index}/{total}] Done {name} in {elapsed}s (total {since}s)",flush=True)


def filenames(archive:ZipFile):
    names=set()
    for f in archive.infolist():
        path=PurePosixPath(f.filename)
        if (path.is_absolute() or ".." in path.parts or "\\" in f.filename or ":" in f.filename
                or f.filename in names or f.is_dir() or f.filename!=path.as_posix()):
            raise ValueError("Unexpected archive path "+f.filename)
        if set(map(str.lower,path.parts)) & {"saves","save","player-data.json",".cache",".git","next-profile.txt"}:
            raise ValueError("Private path in archive "+f.filename)
        if path.suffix.lower() in (".p12",".pem",".keystore",".jks"):
            raise ValueError("Key file in archive "+f.filename)
        names.add(f.filename)
    if bad:=archive.testzip(): raise ValueError("Broken archive member "+bad)
    return names


def match(name,actual,expected):
    if actual!=expected:
        raise ValueError(f"{name} missing {sorted(expected-actual)} extra {sorted(actual-expected)}")


def inspect(include_comparison,unpack):
    client=OUT/(WIN+".zip")
    android=OUT/ANDROID
    apple=OUT/APPLE
    source=OUT/(PACK+".zip")
    bundles=[client,android,apple,source]
    manifest=checked(ROOT/"build/forzero-shaders.txt").read_text().splitlines()
    data=set(runtime_assets())
    vulkan=data|{"shaders/"+file for file in manifest}
    metal=data|{"shaders/"+file.removesuffix(".spv")+".msl" for file in manifest}
    # Verify every packaged runtime byte against the active game content.
    # Independent toolchains can generate distinct shader binaries.
    with ZipFile(client) as win, ZipFile(android) as apk, ZipFile(apple) as ios:
        windows=filenames(win)
        programs={"FORZERO 2.exe","SDL3.dll","libgcc_s_seh-1.dll","libiconv-2.dll",
                  "libwinpthread-1.dll","libstdc++-6.dll",*WINDOWS_EXTRAS}
        licenses={"SDL3/LICENSE.txt","libgcc/COPYING.RUNTIME","libgcc/COPYING3",
                  "libiconv/COPYING.LIB","libiconv/COPYING","libwinpthread/COPYING","miniz.txt","quickjs.txt","stb.txt"}
        match("Windows",windows,{WIN+"/"+p for p in (vulkan|programs|{"licenses/"+p for p in licenses})})
        for name, path in WINDOWS_EXTRAS.items():
            if win.read(WIN+"/"+name) != checked(path).read_bytes():
                raise ValueError("Stale Windows file: "+name)
        android_names=filenames(apk)
        match("Android assets",{p.removeprefix("assets/content/") for p in android_names
                                if p.startswith("assets/content/")},vulkan)
        match("Android libraries",{p for p in android_names if p.startswith("lib/")},
              {"lib/arm64-v8a/libmain.so","lib/arm64-v8a/libSDL3.so"})
        if b"EmulatorActivity" in apk.read("classes.dex"): raise ValueError("Unexpected test launcher")
        ios_names=filenames(ios)
        if ios.read("version.json") != (ROOT/"version.json").read_bytes():
            raise ValueError("Apple source kit has a different release manifest")
        match("Apple data",{p.removeprefix("content/") for p in ios_names if p.startswith("content/")},
              metal|{"index.txt","licenses/miniz.txt","licenses/quickjs.txt"})
        for name in RIDE_AUDIO_SOURCES:
            if ios.read(name)!=checked(ROOT/name).read_bytes():
                raise ValueError("Stale iOS audio source: "+name)
        for item in ("vendor/SDL3-3.4.18.tar.gz","platform/ios/configure.sh",
                     "platform/ios/check-simulator.sh","CMakeLists.txt","src/platform/mobile_main.cpp"):
            ios.getinfo(item)
        for name in sorted(data):
            reference=checked(ROOT/name)
            for z,prefix in [(win,WIN+"/"),(apk,"assets/content/"),(ios,"content/")]:
                with z.open(prefix+name) as stream, reference.open("rb") as expected:
                    for block in iter(lambda:stream.read(1024*1024),b""):
                        if block!=expected.read(len(block)): raise ValueError("Stale asset "+name)
                    if expected.read(1): raise ValueError("Incomplete asset "+name)
        print("Verified",len(data),"shared assets and",len(manifest),"shader slots per platform",flush=True)

    with ZipFile(source) as z:
        expected=set(sources())
        match("Source",filenames(z),{PACK+"/"+p for p in expected|{"reference-files.txt"}})
        for name in expected:
            if z.read(PACK+"/"+name)!=checked(ROOT/name).read_bytes():
                raise ValueError("Source changed since packaging: "+name)
    if include_comparison:
        comparison=OUT/(REVIEW+".zip")
        with ZipFile(comparison) as z:
            names=filenames(z)
            for file in ("index.html","report.json","timings.json"):
                z.getinfo(REVIEW+"/"+file)
            rows=json.loads(z.read(REVIEW+"/report.json"))
            for row in rows:
                for i,tick in enumerate(row["images"],start=1):
                    prefix=f'{REVIEW}/{row["id"]}/{row["weather"]}/'
                    z.getinfo(prefix+f"web-{int(tick)}.png")
                    z.getinfo(prefix+f"frame-{i:02d}-tick{int(tick)}.bmp")
            print("Verified",len(rows),"comparison sequences",len(names),"members")
            film="FORZERO-2-ride.mp4"
            if REVIEW+"/"+film in names:
                if z.read(REVIEW+"/"+film)!=checked(OUT/film).read_bytes():
                    raise ValueError("Video does not match the gallery")
                bundles.append(OUT/film)
        bundles.append(comparison)
    if unpack:
        # Never merge with an installation that might already contain saves.
        dest=OUT/WIN
        if dest.exists(): raise FileExistsError(f"Existing game kept at {dest}. Extract the archive elsewhere.")
        with TemporaryDirectory(prefix="game-",dir=OUT) as tmp, ZipFile(client) as z:
            z.extractall(tmp)
            (Path(tmp)/WIN).rename(dest)
        print("Ready to play",dest/"FORZERO 2.exe")
    text="".join(f"{digest(bundle)}  {bundle.name}\n" for bundle in bundles)
    target=OUT/CHECKSUMS
    tmp=target.with_suffix(".tmp")
    tmp.write_text(text,encoding="ascii",newline="\n")
    tmp.replace(target)
    print(text,end="")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--prepare",action="store_true",help="Prepare pinned mobile tools under build/")
    parser.add_argument("--emulator",action="store_true",help="Also run the isolated x86_64 Android suite")
    parser.add_argument("--comparison",action="store_true",help="Include an existing two-engine comparison archive")
    parser.add_argument("--check",action="store_true",help="Inspect and hash existing packages without rebuilding")
    parser.add_argument("--unpack",action="store_true",help="Stage a playable Windows folder if absent")
    parser.add_argument("--allow-dirty",action="store_true",help="Allow rebuilding deliverables with uncommitted git changes")
    options=parser.parse_args()
    if options.check and (options.prepare or options.emulator):
        parser.error("--check does not build packages or launch an emulator")
    if not options.check: build(options.prepare,options.emulator,options.allow_dirty)
    inspect(options.comparison,options.unpack)
    if not options.check:
        from release_retention import prune
        prune(apply=True)
