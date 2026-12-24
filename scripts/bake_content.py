"""Run the native host baker for import tools and mobile packages."""
from __future__ import annotations
import argparse
import os
from pathlib import Path
import shutil
import subprocess

from runtime_content import ROOT, MAPS, checked


def build_host(*targets: str, build: Path = ROOT / "build"):
    # Android and iOS binaries cannot run on the packaging machine.
    if not (build / "CMakeCache.txt").is_file():
        extra = ["-G", "Ninja"] if shutil.which("ninja") else []
        local = ROOT / "build/local-gcc"
        if os.name == "nt" and (local / "cc1plus.exe").is_file():
            extra += [f"-DCMAKE_{lang}_FLAGS=-B{local.as_posix()}/" for lang in ("C", "CXX")]
        subprocess.run(["cmake", "-S", ROOT, "-B", build, *extra, "-DCMAKE_BUILD_TYPE=Release"],
                       cwd=ROOT, check=True)
    subprocess.run(["cmake", "--build", build, "--config", "Release", "--parallel", "6",
                    "--target", *targets], cwd=ROOT, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--map", default="all")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    ids = args.map.split(",")
    if ids != ["all"] and not set(ids) <= set(MAPS):
        parser.error("Unknown map")
    build = args.build.resolve()
    build_host("forzero_bake", build=build)
    exe = "forzero_bake.exe" if os.name == "nt" else "forzero_bake"
    baker = next((d / exe for d in [build, build / "Release"] if (d / exe).is_file()), build / exe)
    for site in ids:
        subprocess.run([checked(baker), "--map=" + site, *(["--check"] if args.check else [])],
                       cwd=ROOT, check=True)


if __name__ == "__main__":
    main()
