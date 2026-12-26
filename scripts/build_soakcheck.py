"""Package an already-built native library as the isolated offline QA app."""
from datetime import datetime, timezone
from pathlib import Path
import argparse
import struct
from tempfile import TemporaryDirectory

import build_android as android
from runtime_content import checked


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--emulator-smoke",action="store_true",help="Fixed 61s x86_64 QA entrance smoke only")
    args=parser.parse_args()
    android.ABI="x86_64" if args.emulator_smoke else "arm64-v8a"
    build=android.ROOT/("build-emulator" if args.emulator_smoke else "build-android")
    with checked(build/"libmain.so").open("rb") as native:
        header=native.read(20)
    expected=62 if args.emulator_smoke else 183
    if header[:6]!=b"\x7fELF\x02\x01" or struct.unpack_from("<H",header,18)[0]!=expected:
        raise RuntimeError("Native library does not match the requested QA ABI")
    stamp=datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S-%f")
    report=android.ROOT/"build/scratch/soakcheck"/stamp
    report.mkdir(parents=True,exist_ok=False)
    tools=android.TOOLS
    ndk=tools/"android-ndk-r30-windows-zip/android-ndk-r30"
    sdl=tools/"sdl-android"
    out=report/("soakcheck-smoke-x86_64.apk" if args.emulator_smoke else "soakcheck-arm64.apk")
    with TemporaryDirectory(prefix="package-",dir=report) as tmp:
        android.pack(build,ndk,sdl,tools/"platform-36_r02-zip/android-36",
                     tools/"build-tools_r36_windows-zip/android-16",out,Path(tmp),
                     soakcheck=True,soak_smoke=args.emulator_smoke)


if __name__=="__main__":
    main()
