"""Build the opt-in Vulkan FSR 3.1.4 static library using the project's Android NDK."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import shutil
import subprocess
from tempfile import NamedTemporaryFile
import urllib.request

from shaders import generate

HERE = Path(__file__).resolve().parent
BUILD = HERE.parents[2] / "build"
WORK = BUILD / "scratch/fsr31-mobile"
TOOLS = BUILD / "mobile-tools"
NDK = TOOLS / "android-ndk-r30-windows-zip/android-ndk-r30"
CROSS = TOOLS / "spirv-cross/obj/spirv-cross.exe"
TARGETS = {"arm64-v8a": "aarch64", "x86_64": "x86_64"}
BASE = ("https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/"
        "c6efa6bf7f2027b3ec94f28578bb5965eabb9e55/")


def fetch(entry):
    digest, name = entry.split()
    dst = WORK / "source" / name
    if dst.exists():
        data = dst.read_bytes()
    else:
        with urllib.request.urlopen(BASE + name, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"AMD source mismatch: {name}")
    if not dst.exists():
        dst.parent.mkdir(parents=True, exist_ok=True)
        with NamedTemporaryFile(dir=dst.parent, delete=False) as temp:
            temp.write(data)
        Path(temp.name).replace(dst)


def patch(source, output, changes):
    data = source.read_text("utf8")
    for before, after in changes:
        if data.count(before) != 1:
            raise ValueError(f"Unexpected source in {source}: {before}")
        data = data.replace(before, after)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(data, encoding="utf8")
    return output


def prepare(sdk, obj):
    # The SDK allocates LUMA_HISTORY as RGBA16F, yet its GLSL declares rgba8.
    glsl = "fsr3upscaler/ffx_fsr3upscaler_callbacks_glsl.h"
    patch(sdk / "include/FidelityFX/gpu" / glsl, obj / glsl,
          [("LUMA_HISTORY, rgba8)", "LUMA_HISTORY, rgba16f)")])
    return patch(sdk / "src/backends/vk/ffx_vk.cpp", obj / "ffx_vk.cpp", [
        # Upscaling only. No swapchain or frame interpolation sources are linked.
        ("= ffxSetFrameGenerationConfigToSwapchainVK;", "= nullptr;"),
        # Vulkan 1.1 promotes this entry point, Android may omit the KHR alias.
        ('"vkGetBufferMemoryRequirements2KHR"', '"vkGetBufferMemoryRequirements2"'),
        # EffectContext is alignas(32), but follows a variably sized scratch arena.
        (" + resourceArraySize + contextArraySize,", " + resourceArraySize + contextArraySize + 31,"),
        ("// Map context array", "// Map context array\n"
         "        pMem = reinterpret_cast<uint8_t*>((uintptr_t(pMem) + 31u) & ~uintptr_t(31));"),
        # This effect uses each pipeline at most once per frame. Preserve the
        # SDK's four frames in flight for every pipeline.
        ("MAX_PIPELINE_USAGE_PER_FRAME      (10)", "MAX_PIPELINE_USAGE_PER_FRAME      (1)"),
    ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--abi", required=True, choices=TARGETS)
    parser.add_argument("--ndk", type=Path, default=NDK)
    parser.add_argument("--cross", type=Path, default=shutil.which("spirv-cross") or CROSS)
    args = parser.parse_args()
    toolchain = next((args.ndk / "toolchains/llvm/prebuilt").glob("*/bin"))
    target = "--target=" + TARGETS[args.abi] + "-linux-android28"
    obj = WORK / args.abi / "obj"
    out = WORK / args.abi / "sdk"
    sdk = WORK / "source/sdk"
    out.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(6) as pool:
        list(pool.map(fetch, (HERE / "sdk.sha256").read_text("utf8").splitlines()))
    upscaler = sdk / "src/components/fsr3upscaler"
    shared = sdk / "src/shared"
    sources = [prepare(sdk, obj), upscaler / "ffx_fsr3upscaler.cpp",
               shared / "ffx_assert.cpp", shared / "ffx_object_management.cpp",
               shared / "ffx_breadcrumbs_list.cpp", shared / "ffx_message.cpp",
               generate(sdk, obj, args.cross), HERE / "ffx31_android.cpp"]

    def compile_source(source):
        output = obj / (source.stem + ".o")
        subprocess.run([toolchain / "clang++", target, "-std=c++20", "-O2", "-DNDEBUG",
                        "-fPIC", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections",
                        "-include", HERE / "compat.h", "-I", sdk / "include", "-I", shared,
                        "-I", sdk / "src/backends/shared", "-I", upscaler,
                        "-c", source, "-o", output], check=True)
        return output

    with ThreadPoolExecutor(4) as pool:
        objects = list(pool.map(compile_source, sources))
    library = out / "libffx31.a"
    with NamedTemporaryFile(dir=obj, delete=False) as archive:
        archive.write(b"!<arch>\n")
    subprocess.run([toolchain / "llvm-ar", "rcs", archive.name, *objects], check=True)
    # Fail here if an SDK dependency is missing, before trying the game build.
    subprocess.run([toolchain / "clang++", target, "-shared", "-static-libstdc++", "-Wl,-z,defs",
                    "-Wl,--whole-archive", archive.name, "-Wl,--no-whole-archive", "-lvulkan",
                    "-o", obj / "link-test.so"], check=True)
    Path(archive.name).replace(library)
    shutil.copyfile(HERE / "ffx31_android.h", out / "ffx31_android.h")
    shutil.copyfile(sdk.parent / "LICENSE.txt", out / "LICENSE.txt")
    print(library, library.stat().st_size)


if __name__ == "__main__":
    main()
