"""Build an offline developer handoff. Never scan build trees, keys or saves."""
from __future__ import annotations
import argparse
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED, ZIP_STORED

from prepare_content import groups, prepare
from release_version import SOURCE as PACK
from verify import evidence_dir, registration, ps_command, FLAGS
from runtime_content import ROOT, MUSIC_TRACKS, RIDE_AUDIO_SOURCES, checked, digest
from third_party_licenses import CGLTF_SOURCE_FILES, MP3_SOURCE_FILES

OUTPUT=ROOT/"build/delivery"
EXTENSIONS={
    "src":{".h",".hpp",".inl",".cpp",".inc"},
    "shaders":{".glsl",".h"},
    "scripts":{".ps1",".py",".cmake",".cmd",".html"},
    "docs":{".txt",".md"},
    "platform":{".java",".xml",".in",".cmake",".sh",".md",".m"},
}


def sources():
    yield from RIDE_AUDIO_SOURCES
    yield "src/gpu/CMakeLists.txt"
    yield "src/gpu/fsr1/easu.frag.glsl"
    yield "src/gpu/fsr1/rcas.frag.glsl"
    for shader in ("triangle.vert","triangle.frag","surface.vert","surface.frag","caster.vert",
                   "caster.frag","light_field.vert","light_field.frag","light_inject.frag","light_cached.frag"):
        yield f"src/gpu/example/{shader}.glsl"
    yield from ("version.json",".gitattributes","LICENSE","AGENTS.md","GLOSSARY.md","CHANGELOG.md","CMakeLists.txt","CMakePresets.json",".gitignore",
                "assets/physics/ride.json","assets/arcade/dila.bin","assets/external/dam-roadblock.glb","assets/ui/views.png",
                "assets/fonts/NotoSansSC-Regular.otf","assets/fonts/NOTICE.txt","assets/fonts/OFL.txt",
                "third_party/stb/stb_truetype.h","content/index.json")
    yield from CGLTF_SOURCE_FILES
    yield from MP3_SOURCE_FILES
    yield from MUSIC_TRACKS
    yield from ("platform/windows/ride.ico","platform/windows/ride.rc",
                "platform/ios/Icons.xcassets/Contents.json",
                "platform/ios/Icons.xcassets/AppIcon.appiconset/Contents.json",
                "platform/ios/Icons.xcassets/AppIcon.appiconset/Ride.png")
    for p in sorted([*(ROOT/"third_party/miniz").iterdir(), *(ROOT/"third_party/quickjs").iterdir()]):
        if p.name=="LICENSE" or p.suffix in {".c",".h",".md"}:
            yield p.relative_to(ROOT).as_posix()
    if (ROOT/"README.md").is_file():
        yield "README.md"
    for part in groups(): yield f"content/{part}.zip"
    for folder,accepted in EXTENSIONS.items():
        for p in sorted((ROOT/folder).rglob("*")):
            if p.is_file() and p.suffix in accepted and not p.is_symlink():
                yield p.relative_to(ROOT).as_posix()
    # Keep imported references and optional JS exporters limited to repository files.
    listings=ROOT/"reference-files.txt"
    if listings.exists():
        names=listings.read_text(encoding="utf-8").splitlines()
    else:
        names=subprocess.check_output(["git","ls-files","-z","--","tools"],
            cwd=ROOT).decode("utf-8").strip("\0").split("\0")
        # Keep this manifest consistent with the working tree before staging a removal.
        removed=set(subprocess.check_output(["git","ls-files","-d","-z","--","tools"],
            cwd=ROOT).decode("utf-8").split("\0"))
        names=[name for name in names if name not in removed]
    # Include both production and author sources even before the first git add.
    from map_production import sources as map_sources
    maps = [rel.as_posix() for rel in map_sources()]
    # Keep only the samples the native checks read. Archived web sessions,
    # precompiled historical rides and old content snapshots stay in the repository.
    references = ["baselines/touch-v8/contacts.jsonl",
                  *(f"baselines/hk-dam-r5/queries-{mode}-{sky}.jsonl"
                    for mode in ("standard","advanced") for sky in ("day","rain"))]
    extra = ["tools/engine-kit/example.cpp","tools/roadside/puddles.test.mjs",
             "tools/audio-reference/targets.jsonl","tools/skin/prompts.json",
             *("tools/render/"+f for f in ("ride.jsonl","compare-edges.mjs","check-report.mjs","make-test-glb.mjs"))]
    names = [name for name in names if not name.startswith(("tools/map-kit/", "baselines/"))]
    for name in sorted(set(names + maps + references + extra)):
        p=Path(name)
        if not name.startswith(("tools/","baselines/")) or ".." in p.parts:
            raise ValueError("Not a reference or tool: "+name)
        yield name


def package():
    prepare(verify=True)
    OUTPUT.mkdir(parents=True,exist_ok=True)
    out=OUTPUT/(PACK+".zip")
    refs=[]
    with ZipFile(out.with_suffix(".tmp"),"w",compression=ZIP_DEFLATED,compresslevel=5) as archive:
        for name in sources():
            if name.startswith(("baselines/","tools/")): refs.append(name)
            source=checked(ROOT/name)
            if not source.resolve().is_relative_to(ROOT): raise ValueError(name)
            archive.write(source,PACK+"/"+name,compress_type=ZIP_STORED if source.suffix in {".zip",".png"} else ZIP_DEFLATED)
        archive.writestr(PACK+"/reference-files.txt","\n".join(refs)+"\n")
    with ZipFile(out.with_suffix(".tmp")) as z:
        if bad:=z.testzip(): raise ValueError(bad)
    out.with_suffix(".tmp").replace(out)
    print(out,out.stat().st_size,digest(out),flush=True)
    return out


def verify(source):
    report=evidence_dir("source-check")
    with TemporaryDirectory(prefix="clean-",dir=report) as tmp:
        with ZipFile(source) as z:
            z.extractall(tmp)
        root=Path(tmp)/PACK
        jobs=[
            ("build",ps_command("scripts/build.ps1","-LocalGcc","-Clean","-RequireGame")),
            ("content",[sys.executable,"-X","utf8","scripts/prepare_content.py","--check"]),
            ("registration",["ctest","--test-dir","build","--show-only=json-v1"]),
            ("tests",["ctest","--test-dir","build","--parallel","5","--output-on-failure","--no-tests=error"]),
            ("ride",[root/"build/FORZERO 2.exe","--verify-ride-ui","--no-audio","--capture-dir=build/ui"]),
            ("storage",[root/"build/FORZERO 2.exe","--verify-storage","--no-audio","--capture-dir=build/io"]),
            ("maps",[root/"build/FORZERO 2.exe","--verify-eight-maps","--no-audio","--ride-frames=22"]),
        ]
        for name,cmd in jobs:
            with (report/(name+".log")).open("wb") as log:
                proc=subprocess.run(cmd,cwd=root,stdout=log,stderr=subprocess.STDOUT,timeout=1200,creationflags=FLAGS)
            if proc.returncode: raise RuntimeError("See "+str(report/(name+".log")))
            if name=="registration": registration(report/"registration.log")
            print("Clean checkout",name,"OK",flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--verify",action="store_true")
    args=parser.parse_args()
    kit=package()
    if args.verify: verify(kit)
