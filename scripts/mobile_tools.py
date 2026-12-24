"""Pinned, project-local build inputs. Never install a system SDK."""
from __future__ import annotations
import shutil
import subprocess
from pathlib import Path
from tempfile import NamedTemporaryFile
from runtime_content import ROOT, checked, digest

TOOLS=ROOT/"build/mobile-tools"
ANDROID="https://dl.google.com/android/repository/"
SDL="https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/"


def run(*args, **kwargs):
    subprocess.run([str(v) for v in args],check=True,cwd=ROOT,**kwargs)


def obtain(url:str,path:Path,expected:str):
    path.parent.mkdir(exist_ok=True,parents=True)
    if not path.exists():
        with NamedTemporaryFile(dir=path.parent,suffix=".download",delete=False) as f:
            temp=Path(f.name)
        try:
            run("curl","-fsSL","--retry","3","--proto","=https","--proto-redir","=https",url,"-o",temp)
            if digest(temp)!=expected: raise ValueError("Unexpected download hash: "+path.name)
            temp.replace(path)
        finally: temp.unlink(missing_ok=True)
    if digest(checked(path))!=expected: raise ValueError("Unexpected cached file hash: "+path.name)
    return path


def unpack(archive:Path,where:Path):
    where.mkdir(exist_ok=True,parents=True)
    run("tar","-xf",archive,"-C",where)


def prepare_cross(jobs:int):
    # Keep the translator compatible with the offline shader manifest.
    revision="41c2648c7d1d45b9c97922af2f6ad75e26802c29"
    home=TOOLS/"spirv-cross"
    source=home/("SPIRV-Cross-"+revision)
    build=home/"obj"
    archive=obtain("https://codeload.github.com/KhronosGroup/SPIRV-Cross/tar.gz/"+revision,
                   home/"src.tar.gz","4048936f59eb4992a2a6bfbbd421b4a8b7797bc443e74827beb140168c9f0173")
    if not (source/"CMakeLists.txt").is_file(): unpack(archive,home)
    extra=[]
    if shutil.which("ninja"): extra+=["-G","Ninja"]
    internal=ROOT/"build/local-gcc"
    if (internal/"cc1plus.exe").is_file():
        extra+=[f"-DCMAKE_{language}_FLAGS=-B{internal.as_posix()}/" for language in ("C","CXX")]
    run("cmake","-S",source,"-B",build,*extra,"-DCMAKE_BUILD_TYPE=Release",
        "-DSPIRV_CROSS_ENABLE_TESTS=OFF","-DSPIRV_CROSS_ENABLE_C_API=OFF")
    run("cmake","--build",build,"--target","spirv-cross","--parallel",jobs)
    return checked(build/("spirv-cross.exe" if (build/"spirv-cross.exe").exists() else "spirv-cross"))
