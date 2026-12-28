"""Build a private Windows SDL GPU extension from the pinned, unmodified SDL archive."""
import argparse
from hashlib import sha256
from pathlib import Path
import shutil
import subprocess
import tarfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
WORK = ROOT / "build/scratch/fsr31-interop"
VERSION = "SDL3-3.4.18"
ARCHIVE = ROOT / "build/mobile-tools" / (VERSION + ".tar.gz")
DIGEST = "9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3"
SOURCE = WORK / VERSION
OUT = WORK / "out"
BACKEND = Path("src/gpu/vulkan/SDL_gpu_vulkan.c")


def write_changed(path, content):
    if not path.exists() or path.read_bytes() != content:
        path.write_bytes(content)


def patch(work):
    work.mkdir(parents=True, exist_ok=True)
    tree = work / VERSION
    if sha256(ARCHIVE.read_bytes()).hexdigest() != DIGEST:
        raise ValueError(f"Expected the official {VERSION} tarball")
    with tarfile.open(ARCHIVE, "r:gz") as archive:
        if not (tree / "CMakeLists.txt").is_file():
            archive.extractall(work, filter="data")
        original = archive.extractfile(f"{VERSION}/{BACKEND.as_posix()}").read()
    source = tree / BACKEND
    # Retain the actual creation info on each image, including cycled and
    # defragmented replacements. SDL3's public texture ABI stays opaque.
    for marker, insert in (
        (b"struct VulkanTexture\n{\n", b"    VulkanRenderer *fz_owner;\n    VkImageCreateInfo fz_info;\n"),
        (b"    imageCreateInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;\n",
         b"    texture->fz_owner = renderer;\n    texture->fz_info = imageCreateInfo;\n"),
        (b"    VULKAN_CreateDevice\n};\n", b'\n#include "forzero_vk.inl"\n'),
    ):
        if original.count(marker) != 1:
            raise RuntimeError(f"Unexpected Vulkan backend layout at {marker!r}")
        original = original.replace(marker, marker + insert)
    write_changed(source, original)
    for name in ("forzero_vk.h", "forzero_vk.inl"):
        write_changed(source.parent / name, (HERE / name).read_bytes())
    return tree


def build(jobs):
    patch(WORK)
    flags = []
    local = ROOT / "build/local-gcc"
    if (local / "cc1.exe").is_file() and shutil.which("gcc"):
        flags = [f"-DCMAKE_{lang}_FLAGS=-B{local.as_posix()}/" for lang in ("C", "CXX")]
    subprocess.run(["cmake", "-G", "Ninja", "-S", SOURCE, "-B", OUT,
                    "-DCMAKE_BUILD_TYPE=Release", "-DSDL_SHARED=ON", "-DSDL_STATIC=OFF",
                    "-DSDL_TESTS=OFF", "-DSDL_TEST_LIBRARY=OFF", "-DSDL_INSTALL=OFF",
                    "-DSDL_VENDOR_INFO=FORZERO-experimental-interop", *flags], check=True)
    subprocess.run(["cmake", "--build", OUT, "--target", "SDL3-shared",
                    "--parallel", str(jobs)], check=True)
    if not (OUT / "SDL3.dll").is_file():
        raise RuntimeError("Missing private SDL3.dll")


def check_interop():
    shader = OUT / "check.spv"
    exe = OUT / "check.exe"
    subprocess.run(["glslangValidator", "-V", "-S", "comp", HERE / "check.comp.glsl",
                    "-o", shader], check=True)
    local = ROOT / "build/local-gcc"
    flags = [f"-B{local.as_posix()}/"] if (local / "cc1plus.exe").is_file() else []
    subprocess.run(["g++", *flags, "-std=c++17", f"-I{SOURCE}/include",
                    f"-I{SOURCE}/src/video/khronos", f"-L{OUT}", HERE / "check.cpp",
                    "-lSDL3", "-lvulkan-1", "-o", exe], check=True)
    subprocess.run([exe, shader], check=True, cwd=OUT)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--check", action="store_true", help="Run the standalone Vulkan compute check")
    args = parser.parse_args()
    build(args.jobs)
    if args.check:
        check_interop()
