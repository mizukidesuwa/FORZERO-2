"""Rebuild local deliverables or inspect a prepared set. No network publishing.

The optional gallery uses paired captures from two native graphics presets.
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
from third_party_licenses import CGLTF_SOURCE_FILES, MP3_SOURCE_FILES, COMMON_BINARY_LICENSES

OUT=ROOT/"build/delivery"
MINGW_AND_WIN_LICENSES = frozenset({
    "SDL3/LICENSE.txt",
    "libgcc/COPYING.RUNTIME",
    "libgcc/COPYING3",
    "libiconv/COPYING.LIB",
    "libiconv/COPYING",
    "libwinpthread/COPYING",
})
FORBIDDEN_ARCHIVE_TOKENS = ("engine-lab", "forzero_lab", "forzero-lab")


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


def build(prepare,emulator,allow_dirty=False,visible=False):
    if not allow_dirty:
        check_clean_worktree()
    mobile=["--prepare"] if prepare else []
    windows=("--visible",) if visible else ()
    steps=[
        ("verify",("--build","--full",*windows)),
        ("package_windows",windows),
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


def _assert_no_lab_entries(label: str, names: set[str]):
    for n in sorted(names):
        low = n.lower()
        for tok in FORBIDDEN_ARCHIVE_TOKENS:
            if tok in low:
                raise ValueError(f"{label} unexpectedly contains lab entry: {n}")


def _assert_non_empty(label: str, archive: ZipFile, entries: set[str]):
    for entry in sorted(entries):
        if archive.getinfo(entry).file_size == 0:
            raise ValueError(f"{label} contains empty required file: {entry}")


def inspect(include_comparison, unpack, delivery_dir: Path = OUT, build_dir: Path = ROOT/"build"):
    client=delivery_dir/(WIN+".zip")
    android=delivery_dir/ANDROID
    apple=delivery_dir/APPLE
    source=delivery_dir/(PACK+".zip")
    bundles=[client,android,apple,source]
    manifest=checked(build_dir/"forzero-shaders.txt").read_text().splitlines()
    data=set(runtime_assets())
    vulkan=data|{"shaders/"+file for file in manifest}
    metal=data|{"shaders/"+file.removesuffix(".spv")+".msl" for file in manifest}
    mobile_licenses = set(COMMON_BINARY_LICENSES) | {"SDL3.txt"}
    win_licenses = set(COMMON_BINARY_LICENSES) | set(MINGW_AND_WIN_LICENSES)
    # Verify every packaged runtime byte against the active game content.
    # Independent toolchains can generate distinct shader binaries.
    with ZipFile(client) as win, ZipFile(android) as apk, ZipFile(apple) as ios:
        windows=filenames(win)
        _assert_no_lab_entries("Windows", windows)
        programs={"FORZERO 2.exe","SDL3.dll","libgcc_s_seh-1.dll","libiconv-2.dll",
                  "libwinpthread-1.dll","libstdc++-6.dll",*WINDOWS_EXTRAS}
        match("Windows",windows,{WIN+"/"+p for p in (vulkan|programs|{"licenses/"+p for p in win_licenses})})
        _assert_non_empty("Windows", win, {WIN+"/licenses/"+p for p in win_licenses})
        for name, path in WINDOWS_EXTRAS.items():
            if win.read(WIN+"/"+name) != checked(path).read_bytes():
                raise ValueError("Stale Windows file: "+name)
        android_names=filenames(apk)
        _assert_no_lab_entries("Android", android_names)
        match("Android assets",{p.removeprefix("assets/content/") for p in android_names
                                if p.startswith("assets/content/")},vulkan)
        match("Android licenses",{p.removeprefix("assets/licenses/") for p in android_names
                                  if p.startswith("assets/licenses/")},mobile_licenses)
        _assert_non_empty("Android", apk, {"assets/licenses/"+p for p in mobile_licenses})
        match("Android libraries",{p for p in android_names if p.startswith("lib/")},
              {"lib/arm64-v8a/libmain.so","lib/arm64-v8a/libSDL3.so"})
        if b"EmulatorActivity" in apk.read("classes.dex"): raise ValueError("Unexpected test launcher")
        ios_names=filenames(ios)
        _assert_no_lab_entries("Apple", ios_names)
        if ios.read("version.json") != (ROOT/"version.json").read_bytes():
            raise ValueError("Apple source kit has a different release manifest")
        ios_expected_content = metal | {"licenses/" + p for p in mobile_licenses}
        match("Apple data",{p.removeprefix("content/") for p in ios_names if p.startswith("content/")},
              ios_expected_content|{"index.txt"})
        ios_index = set(ios.read("content/index.txt").decode("utf-8").splitlines())
        match("Apple content/index.txt", ios_index, ios_expected_content)
        _assert_non_empty("Apple", ios, {"content/licenses/" + p for p in mobile_licenses})
        if ios.read("src/gpu/CMakeLists.txt") != checked(ROOT/"src/gpu/CMakeLists.txt").read_bytes():
            raise ValueError("Stale iOS GPU build rules")
        for name in RIDE_AUDIO_SOURCES:
            if ios.read(name)!=checked(ROOT/name).read_bytes():
                raise ValueError("Stale iOS audio source: "+name)
        for item in (*CGLTF_SOURCE_FILES, *MP3_SOURCE_FILES,
                     "third_party/stb/stb_truetype.h",
                     "vendor/SDL3-3.4.18.tar.gz","platform/ios/configure.sh",
                     "platform/ios/check-simulator.sh","CMakeLists.txt","src/platform/mobile_main.cpp"):
            ios.getinfo(item)
        for rel in (*CGLTF_SOURCE_FILES, *MP3_SOURCE_FILES):
            if ios.read(rel) != checked(ROOT/rel).read_bytes():
                raise ValueError("Stale iOS third-party file: "+rel)
        for name in sorted(data):
            reference=checked(ROOT/name)
            for z,prefix in [(win,WIN+"/"),(apk,"assets/content/"),(ios,"content/")]:
                with z.open(prefix+name) as stream, reference.open("rb") as expected:
                    for block in iter(lambda:stream.read(1024*1024),b""):
                        if block!=expected.read(len(block)): raise ValueError("Stale asset "+name)
                    if expected.read(1): raise ValueError("Incomplete asset "+name)
        print("Verified",len(data),"shared assets,",len(manifest),"shader slots, and",
              len(mobile_licenses),"mobile /",len(win_licenses),"Windows license texts per platform",flush=True)

    with ZipFile(source) as z:
        expected=set(sources())
        for rel in (*CGLTF_SOURCE_FILES, *MP3_SOURCE_FILES):
            if rel not in expected:
                raise ValueError("Source kit manifest missing required third-party file: "+rel)
        match("Source",filenames(z),{PACK+"/"+p for p in expected|{"reference-files.txt"}})
        for name in expected:
            if z.read(PACK+"/"+name)!=checked(ROOT/name).read_bytes():
                raise ValueError("Source changed since packaging: "+name)
    if include_comparison:
        comparison=delivery_dir/(REVIEW+".zip")
        with ZipFile(comparison) as z:
            names=filenames(z)
            for file in ("index.html","report.json","timings.json"):
                z.getinfo(REVIEW+"/"+file)
            rows=json.loads(z.read(REVIEW+"/report.json"))
            from motion_report import paired_images
            images={REVIEW+"/"+name for name in paired_images(rows)}
            expected=images|{REVIEW+"/"+name for name in ("index.html","report.json","timings.json")}
            match("Native comparison", names-{REVIEW+"/FORZERO-2-ride.mp4"}, expected)
            _assert_non_empty("Native comparison",z,expected)
            print("Verified",len(rows),"comparison sequences",len(names),"members")
            film="FORZERO-2-ride.mp4"
            if REVIEW+"/"+film in names:
                if z.read(REVIEW+"/"+film)!=checked(delivery_dir/film).read_bytes():
                    raise ValueError("Video does not match the gallery")
                bundles.append(delivery_dir/film)
        bundles.append(comparison)
    if unpack:
        # Never merge with an installation that might already contain saves.
        dest=delivery_dir/WIN
        if dest.exists(): raise FileExistsError(f"Existing game kept at {dest}. Extract the archive elsewhere.")
        with TemporaryDirectory(prefix="game-",dir=delivery_dir) as tmp, ZipFile(client) as z:
            z.extractall(tmp)
            (Path(tmp)/WIN).rename(dest)
        print("Ready to play",dest/"FORZERO 2.exe")
    text="".join(f"{digest(bundle)}  {bundle.name}\n" for bundle in bundles)
    target=delivery_dir/CHECKSUMS
    tmp=target.with_suffix(".tmp")
    tmp.write_text(text,encoding="ascii",newline="\n")
    tmp.replace(target)
    print(text,end="")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--visible",action="store_true",help="Include Windows window and fullscreen checks")
    parser.add_argument("--prepare",action="store_true",help="Prepare pinned mobile tools under build/")
    parser.add_argument("--emulator",action="store_true",help="Also run the isolated x86_64 Android suite")
    parser.add_argument("--comparison",action="store_true",help="Include an existing native preset comparison archive")
    parser.add_argument("--check",action="store_true",help="Inspect and hash existing packages without rebuilding")
    parser.add_argument("--unpack",action="store_true",help="Stage a playable Windows folder if absent")
    parser.add_argument("--allow-dirty",action="store_true",help="Allow rebuilding deliverables with uncommitted git changes")
    parser.add_argument("--delivery-dir",type=Path,default=None,help="Override delivery directory for --check")
    parser.add_argument("--build-dir",type=Path,default=None,help="Override build directory containing forzero-shaders.txt")
    options=parser.parse_args()
    if options.check and (options.prepare or options.emulator):
        parser.error("--check does not build packages or launch an emulator")
    if not options.check: build(options.prepare,options.emulator,options.allow_dirty,options.visible)
    inspect(
        options.comparison,
        options.unpack,
        delivery_dir=options.delivery_dir.resolve() if options.delivery_dir else OUT,
        build_dir=options.build_dir.resolve() if options.build_dir else ROOT/"build",
    )
    if not options.check:
        from release_retention import prune
        prune(apply=True)
        try:
            from storage_gc import plan_and_run
            gc_report = plan_and_run(apply=True)
            if gc_report["total_bytes"] or gc_report["unknown"]["items"]:
                print(
                    f"Storage GC reclaimed {gc_report['total_bytes'] / (1024**2):.1f} MiB "
                    f"(unknown dirs: {len(gc_report['unknown']['items'])})"
                )
        except OSError as error:
            print("Storage GC skipped:", error)
