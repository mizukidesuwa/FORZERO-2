"""Build an ABI-specific Android SDL with the same Vulkan bridge as Windows."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
from interop.build import ARCHIVE, VERSION, patch, write_changed

WORK = ROOT / "build/scratch/fsr31-mobile"
TOOLS = ROOT / "build/mobile-tools"
NDK = TOOLS / "android-ndk-r30-windows-zip/android-ndk-r30"
LLVM = NDK / "toolchains/llvm/prebuilt/windows-x86_64/bin"
ABIS = ("x86_64", "arm64-v8a")


def build(abi, jobs):
    if abi not in ABIS:
        raise ValueError("Unsupported Android ABI")
    base = WORK / abi
    source = patch(base)
    # ELF symbol visibility is also restricted by SDL's linker version script.
    symbols = "src/dynapi/SDL_dynapi.sym"
    with tarfile.open(ARCHIVE, "r:gz") as archive:
        original = archive.extractfile(f"{VERSION}/{symbols}").read()
    marker = b"  global:\n"
    if original.count(marker) != 1:
        raise ValueError("Unexpected SDL symbol map")
    names = ("FZ_GetVulkanDevice", "FZ_DispatchVulkan")
    extra = "".join(f"    {name};\n" for name in names).encode()
    write_changed(source / symbols, original.replace(marker, marker + extra))
    out = base / "sdl"
    subprocess.run(["cmake", "-S", source, "-B", out, "-G", "Ninja",
                    "-DCMAKE_TOOLCHAIN_FILE=" + (NDK / "build/cmake/android.toolchain.cmake").as_posix(),
                    "-DCMAKE_MAKE_PROGRAM=" + Path(shutil.which("ninja")).as_posix(),
                    "-DCMAKE_BUILD_TYPE=Release", "-DANDROID_ABI=" + abi, "-DANDROID_PLATFORM=android-28",
                    "-DANDROID_STL=c++_static", "-DSDL_SHARED=ON", "-DSDL_STATIC=OFF",
                    "-DSDL_TESTS=OFF", "-DSDL_TEST_LIBRARY=OFF", "-DSDL_INSTALL=OFF",
                    "-DSDL_VENDOR_INFO=FORZERO-experimental-interop"], check=True)
    subprocess.run(["cmake", "--build", out, "--target", "SDL3-shared", "--parallel", str(jobs)], check=True)
    library = out / "libSDL3.so"
    exports = subprocess.check_output([LLVM / "llvm-nm.exe", "-D", "--defined-only", library], text=True)
    found = {line.split()[-1].split("@")[0] for line in exports.splitlines() if line.strip()}
    if not set(names).issubset(found):
        raise RuntimeError(f"Missing Vulkan exports in {library}")
    print(f"Verified {abi} Vulkan exports in {library}")
    return library


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--abi", choices=ABIS, default="x86_64")
    parser.add_argument("-j", "--jobs", default=8, type=int)
    args = parser.parse_args()
    build(args.abi, args.jobs)
