"""Stage pinned AMD Vulkan files and private SDL headers outside the source tree."""
import argparse
import hashlib
from pathlib import Path
import shutil
import urllib.request

HERE = Path(__file__).resolve().parent
WORK = HERE.parents[1] / "build/scratch"
SDK = WORK / "fsr31/sdk"
DLL = "amd_fidelityfx_vk.dll"
BASE = "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/c6efa6bf7f2027b3ec94f28578bb5965eabb9e55/"
FILES = {
    "ffx_framegeneration.h": "344936dccf49267d4421d1d74dc6db617d0a83c5a9f5991841325e812a38f127",
    DLL: "a1624cc4238fef046f30c4d80ce3f47be63fc5f5373f49e3ee9edb9960f54c78",
    "ffx_api.h": "408b4203545e8299ed188fbb1d9ddfe0932b73ea6e8b14fe10edcf1f45771561",
    "ffx_api_types.h": "dee2782813d22047c068e0fb27d1347324f8ce79d280a4672848b3b294cb12fe",
    "ffx_upscale.h": "1155bcdcea9c10e6a95507bc9422ca062a853ac84250f0b09a637a66836b3ac1",
    "vk/ffx_api_vk.h": "a50a8d5ff5689a10a6ce378f2df5569fd880c89ec46e8356aaf35eb40512edd9",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", choices=("gpu", "app"), action="append", default=[])
    args = parser.parse_args()
    for name, digest in FILES.items():
        dst = SDK / name
        if dst.exists():
            data = dst.read_bytes()
        else:
            src = "PrebuiltSignedDLL/" if name == DLL else "ffx-api/include/ffx_api/"
            with urllib.request.urlopen(BASE + src + name, timeout=60) as response:
                data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"AMD file mismatch: {name}")
        if not dst.exists():
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(data)
    sdl = WORK / "fsr31-interop"
    headers = sdl / "SDL3-3.4.18/src/video/khronos"
    for name in ("vulkan", "vk_video"):
        shutil.copytree(headers/name, SDK/name, dirs_exist_ok=True)
    shutil.copy2(HERE/"interop/forzero_vk.h", SDK)
    for target in args.runtime:
        folder = SDK.parent / target
        folder.mkdir(parents=True, exist_ok=True)
        shutil.copy2(SDK/DLL, folder)
        shutil.copy2(sdl/"out/SDL3.dll", folder)
    print(SDK)


if __name__ == "__main__":
    main()
