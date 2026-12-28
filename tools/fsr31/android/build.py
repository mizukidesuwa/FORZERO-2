"""Build the opt-in Vulkan FSR 3.1.4 static library using the project's Android NDK."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import subprocess
from tempfile import NamedTemporaryFile
import sys

from shaders import generate

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from sdk_source import verified_sources
BUILD = HERE.parents[2] / "build"
WORK = BUILD / "scratch/fsr31-mobile"
TOOLS = BUILD / "mobile-tools"
NDK = TOOLS / "android-ndk-r30-windows-zip/android-ndk-r30"
CROSS = TOOLS / "spirv-cross/obj/spirv-cross.exe"
TARGETS = {"arm64-v8a": "aarch64", "x86_64": "x86_64"}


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
    # The SDK's five-entry pool accidentally includes SAMPLER twice, leaving
    # STORAGE_BUFFER outside the count. FI needs that binding for its counters.
    kinds = ["SAMPLER", "SAMPLED_IMAGE", "STORAGE_IMAGE", "UNIFORM_BUFFER", "STORAGE_BUFFER"]

    def pool(types, capacity):
        return "\n".join(f"            {{ VK_DESCRIPTOR_TYPE_{t}, backendContext->maxEffectContexts * "
                         f"{capacity} * FFX_MAX_PASS_COUNT * FFX_MAX_QUEUED_FRAMES * MAX_PIPELINE_USAGE_PER_FRAME }},"
                         for t in types)

    return patch(sdk / "src/backends/vk/ffx_vk.cpp", obj / "ffx_vk.cpp", [
        # Frame generation uses compute commands on the application's queue.
        ("= ffxSetFrameGenerationConfigToSwapchainVK;", "= nullptr;"),
        # Vulkan 1.1 promotes this entry point, Android may omit the KHR alias.
        ('"vkGetBufferMemoryRequirements2KHR"', '"vkGetBufferMemoryRequirements2"'),
        # EffectContext is alignas(32), but follows a variably sized scratch arena.
        (" + resourceArraySize + contextArraySize,", " + resourceArraySize + contextArraySize + 31,"),
        ("// Map context array", "// Map context array\n"
         "        pMem = reinterpret_cast<uint8_t*>((uintptr_t(pMem) + 31u) & ~uintptr_t(31));"),
        # FI unregisters twice per frame, so retain eight sets of views. OF
        # uses the same pipeline across seven levels, keeping the SDK's ring.
        ("#define MAX_PIPELINE_USAGE_PER_FRAME", "#undef FFX_MAX_QUEUED_FRAMES\n"
         "#define FFX_MAX_QUEUED_FRAMES 8\n#define MAX_PIPELINE_USAGE_PER_FRAME"),
        # Reserve up to 16 descriptors of each type per set (12 storage and
        # 9 sampled images in the largest shaders), not 512 per type.
        (pool(kinds[:3] + ["SAMPLER"] + kinds[3:], "FFX_MAX_RESOURCE_COUNT"), pool(kinds, 16)),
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
    sdk = verified_sources()
    out.mkdir(parents=True, exist_ok=True)
    upscaler = sdk / "src/components/fsr3upscaler"
    shared = sdk / "src/shared"
    sources = [prepare(sdk, obj), upscaler / "ffx_fsr3upscaler.cpp",
               sdk / "src/components/opticalflow/ffx_opticalflow.cpp",
               sdk / "src/components/frameinterpolation/ffx_frameinterpolation.cpp",
               shared / "ffx_assert.cpp", shared / "ffx_object_management.cpp",
               shared / "ffx_breadcrumbs_list.cpp", shared / "ffx_message.cpp",
               generate(sdk, obj, args.cross, frame_generation=True), HERE / "ffx31_android.cpp"]

    def compile_source(source):
        output = obj / (source.stem + ".o")
        subprocess.run([toolchain / "clang++", target, "-std=c++20", "-O2", "-DNDEBUG",
                        "-fPIC", "-fvisibility=hidden", "-ffunction-sections", "-fdata-sections",
                        "-include", HERE / "compat.h", "-I", sdk / "include", "-I", shared,
                        "-I", sdk / "src/backends/shared", "-I", upscaler, "-I", BUILD.parent / "src/fsr31/mobile",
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
