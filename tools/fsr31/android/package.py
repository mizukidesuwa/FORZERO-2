"""Build a separate, locally signed Android APK with the FSR 3.1 Vulkan backend."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from build_sdl import ABIS, HERE, LLVM, NDK, ROOT, TOOLS, WORK, build

sys.path.insert(0, str(ROOT / "scripts"))
import build_android as android


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--abi", choices=ABIS, default="x86_64")
    parser.add_argument("-j", "--jobs", type=int, default=8)
    parser.add_argument("--reuse-sdk", action="store_true", help="Use the output of build.py for this ABI")
    args = parser.parse_args()
    android.ABI = args.abi
    base = WORK / args.abi
    sdl = TOOLS / "sdl-android"
    app = base / "app"
    out = base / f"FORZERO-2-FSR31-{args.abi}.apk"
    build(args.abi, args.jobs)
    if not args.reuse_sdk:
        subprocess.run([sys.executable, "-B", HERE / "build.py", "--abi", args.abi], check=True)
    for name in ("libffx31.a", "ffx31_android.h", "LICENSE.txt"):
        android.checked(base / "sdk" / name)
    android.restore_content(runtime_only=True)
    android.native(app, NDK, sdl, args.jobs, fsr31=base)
    imports = subprocess.check_output([LLVM / "llvm-nm.exe", "-D", "--undefined-only", app / "libmain.so"],
                                      text=True)
    names = {line.split()[-1].split("@")[0] for line in imports.splitlines() if line.strip()}
    if not {"FZ_GetVulkanDevice", "FZ_DispatchVulkan"}.issubset(names):
        raise RuntimeError("Game is missing the SDK's Vulkan bridge imports")
    with TemporaryDirectory(prefix="package-", dir=base) as tmp:
        try:
            android.pack(app, NDK, sdl, TOOLS / "platform-36_r02-zip/android-36",
                         TOOLS / "build-tools_r36_windows-zip/android-16", out, Path(tmp), fsr31=base)
        except BaseException:
            shutil.copytree(tmp, base / ("failed-" + Path(tmp).name), symlinks=True)
            raise


if __name__ == "__main__":
    main()
