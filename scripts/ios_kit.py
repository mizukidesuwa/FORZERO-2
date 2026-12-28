"""Cross-compile the same shaders, preserve resource slots, and stage an offline Xcode source kit."""
from __future__ import annotations

import argparse
import plistlib
import re
import shutil
import subprocess
import sys
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from bake_content import build_host
from prepare_content import prepare as restore_content
from release_version import APPLE
from runtime_content import ROOT, RIDE_AUDIO_SOURCES, checked, content, digest
from third_party_licenses import (
    CGLTF_SOURCE_FILES, MP3_SOURCE_FILES,
    common_binary_license_files,
    common_generated_licenses,
    extract_sdl3_license_from_tar,
)
from mobile_tools import TOOLS,SDL,obtain,prepare_cross

SDL_SHA="9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3"


def transform(build: Path, cross: Path):
    shaders=build/"shaders"
    names=(build/"forzero-shaders.txt").read_text().splitlines()
    for filename in names:
        if Path(filename).name!=filename or not filename.endswith(".spv"):
            raise ValueError(filename)
        src=checked(shaders/filename)
        dst=src.with_suffix(".msl")
        if shutil.which("spirv-val"):
            subprocess.run(["spirv-val",src],check=True)
        # The field shader has no sampler. Its Vulkan SSBO is at set 0,
        # binding 0, but Metal reserves buffer(0) for the field uniform.
        mapping=[] if filename=="map_field.vert.spv" else ["--msl-decoration-binding"]
        subprocess.run([cross,src,"--msl","--msl-ios","--msl-version","20100",*mapping,
                        "--output",dst],check=True)
        text=dst.read_text(encoding="utf-8")
        if not re.search(r"\bmain0\(",text):
            raise RuntimeError(f"{filename} missing Metal entry point")
        # SDL binds this game's UBOs at buffer(0); sampler slots mirror
        # GLSL binding numbers. The translator otherwise remaps by usage order.
        reflection=subprocess.check_output([cross,src,"--reflect"])
        import json
        data=json.loads(reflection)
        if data.get("ssbos"):
            # SDL GPU uses a single Metal buffer namespace. Check both types
            # by name so a translator slot swap cannot pass unnoticed.
            blocks=[*data.get("ubos",[]),*data["ssbos"]]
            for index,block in enumerate(blocks):
                name=re.escape(block["name"])
                if not re.search(rf"\b{name}\s*&\s*\w+\s*\[\[buffer\({index}\)\]\]",text):
                    raise RuntimeError(f"{filename} expected {name} at Metal buffer({index})")
        for key,slot in (("textures","texture"),("textures","sampler"),("ubos","buffer")):
            for obj in data.get(key,[]):
                if f"[[{slot}({obj['binding']})]]" not in text:
                    raise RuntimeError(f"{filename} missing {slot} {obj['binding']}")
    print(f"Converted {len(names)} Metal shaders. Source and binding checks only.")


def metal_backend(build: Path, cross: Path):
    """Stage a self-contained Metal provider. No SDK or downloads on the Mac."""
    tools = ROOT/"tools/fsr31"
    sys.path.insert(0, str(tools))
    from sdk_source import verified_sources, MANIFEST
    from metal.shaders import generate
    from shader_options import PASSES
    from fg_shaders import FG_PASSES

    sdk = verified_sources()
    output = build/"fsr31/metal"
    output.mkdir(parents=True, exist_ok=True)
    generate(sdk, output, cross, frame_generation=True)
    entries = {
        "vendor/fsr31/compat.h": tools/"android/compat.h",
        "vendor/fsr31/LICENSE.txt": sdk.parent/"LICENSE.txt",
        "vendor/fsr31/metal/ffx31_msl.h": checked(output/"ffx31_msl.h"),
        "tools/fsr31/metal/patch_sdl.py": tools/"metal/patch_sdl.py",
        "src/fsr31/CMakeLists.txt": ROOT/"src/fsr31/CMakeLists.txt",
        "src/fsr31/metal/CMakeLists.txt": ROOT/"src/fsr31/metal/CMakeLists.txt",
    }
    for name in (*PASSES, *FG_PASSES):
        entries["vendor/fsr31/metal/"+name+".metal"] = checked(output/(name+".metal"))
    for line in MANIFEST.read_text("utf8").splitlines():
        _, relative = line.split()
        if relative.startswith(("sdk/include/", "sdk/src/shared/", "sdk/src/components/",
                                "sdk/src/backends/shared/")):
            entries["vendor/fsr31/"+relative] = checked(sdk.parent/relative)
    return entries


def package(build: Path, cross: Path, sdl: Path, *, fsr31=False):
    if digest(sdl)!=SDL_SHA:
        raise ValueError("Expected the official SDL3-3.4.18.tar.gz release")
    build_host("forzero_shaders", "forzero_scenes", "forzero_transfers", "forzero_paints", build=build)
    transform(build,cross)
    plistlib.loads((ROOT/"platform/ios/Info.plist.in").read_bytes())
    files=content(build,metal=True)
    extra={}
    if fsr31:
        for shader in ("velocity.frag", "object_velocity.vert", "object_velocity.frag",
                       "rain_response.frag", "shadow_velocity.frag"):
            if "shaders/"+shader+".msl" not in files:
                raise ValueError("Configure host with -DFORZERO_IOS_FSR31_SHADERS=ON")
        extra=metal_backend(build, cross)
        files["licenses/fsr31.txt"]=extra["vendor/fsr31/LICENSE.txt"]
    for name, path in common_binary_license_files(ROOT).items():
        files["licenses/"+name]=path
    generated_content = {f"licenses/{name}": data for name, data in common_generated_licenses(ROOT).items()}
    generated_content["licenses/SDL3.txt"] = extract_sdl3_license_from_tar(sdl)
    target=ROOT/"build/delivery"/APPLE
    if fsr31:
        target=target.with_name(target.stem+"-FSR31.zip")
    target.parent.mkdir(exist_ok=True,parents=True)
    with ZipFile(target.with_suffix(".tmp"),"w",compression=ZIP_DEFLATED,compresslevel=6) as z:
        for name, path in sorted(extra.items()):
            z.write(checked(path),name)
        for name in RIDE_AUDIO_SOURCES:
            z.write(checked(ROOT/name),name)
        for file in [ROOT/"version.json",ROOT/"CMakeLists.txt",ROOT/"src/gpu/CMakeLists.txt",
                     ROOT/"third_party/stb/stb_truetype.h",ROOT/"scripts/check-ui-copy.cmake"]:
            z.write(checked(file),file.relative_to(ROOT).as_posix())
        for rel in (*CGLTF_SOURCE_FILES, *MP3_SOURCE_FILES):
            z.write(checked(ROOT/rel),rel)
        for file in sorted([*(ROOT/"third_party/miniz").iterdir(), *(ROOT/"third_party/quickjs").iterdir()]):
            if file.name=="LICENSE" or file.suffix in {".c",".h",".md"}:
                z.write(checked(file),file.relative_to(ROOT).as_posix())
        for folder in ("src","platform/ios"):
            for f in (ROOT/folder).rglob("*"):
                if not fsr31 and f.is_relative_to(ROOT/"src/fsr31"):
                    continue
                if f.is_file() and not f.is_symlink() and f.suffix in {".cpp",".hpp",".h",".inc",".inl",".in",".cmake",".sh",".md",".m",".mm"}:
                    z.write(f,f.relative_to(ROOT).as_posix())
        for icon in ("Contents.json","AppIcon.appiconset/Contents.json","AppIcon.appiconset/Ride.png"):
            name="platform/ios/Icons.xcassets/"+icon
            z.write(checked(ROOT/name),name)
        z.write(sdl,"vendor/SDL3-3.4.18.tar.gz")
        for name,src in files.items():
            z.write(src,"content/"+name)
        for name,data in generated_content.items():
            z.writestr("content/"+name,data)
        index_entries = [*files.keys(), *generated_content.keys()]
        z.writestr("content/index.txt","\n".join(index_entries)+"\n")
    with ZipFile(target.with_suffix(".tmp")) as z:
        if bad:=z.testzip():
            raise RuntimeError("Invalid source kit entry "+bad)
    target.with_suffix(".tmp").replace(target)
    print(target,target.stat().st_size,digest(target))


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--prepare",action="store_true",help="Obtain the pinned SDL source and build SPIRV-Cross locally")
    parser.add_argument("--fsr31",action="store_true",help="Include the optional Metal upscaler and private SDL bridge")
    parser.add_argument("-j",type=int,default=6)
    parser.add_argument("--cross",type=Path)
    parser.add_argument("--sdl",type=Path,default=TOOLS/"SDL3-3.4.18.tar.gz")
    parser.add_argument("--build",type=Path,default=ROOT/"build")
    args=parser.parse_args()
    restore_content(runtime_only=True)
    if args.prepare:
        obtain(SDL+"SDL3-3.4.18.tar.gz",args.sdl,SDL_SHA)
        if not args.cross: args.cross=prepare_cross(args.j)
    cross=args.cross or shutil.which("spirv-cross") or TOOLS/"spirv-cross/obj/spirv-cross.exe"
    package(args.build,Path(cross),args.sdl,fsr31=args.fsr31)
