"""Run the Android FSR 3.1.4 library on a disposable x86_64 emulator without the game."""
import argparse
from datetime import datetime, timezone
import json
import subprocess
import sys

from PIL import Image

from build import HERE, NDK, WORK

sys.path.insert(0, str(HERE.parents[2] / "scripts"))
from emulator_suite import TestDevice, emulator
from runtime_content import digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reuse-sdk", action="store_true", help="Use an existing x86_64 SDK build")
    args = parser.parse_args()
    report = WORK / "x86_64" / datetime.now(timezone.utc).strftime("standalone-%Y%m%d-%H%M%S-%f")
    report.mkdir(parents=True)
    print(report, flush=True)
    if not args.reuse_sdk:
        subprocess.run([sys.executable, "-B", HERE / "build.py", "--abi", "x86_64"], check=True)
    sdk = report.parent / "sdk"
    library = sdk / "libffx31.a"
    exe = report / "example"
    clang = NDK / "toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"
    subprocess.run([clang, "--target=x86_64-linux-android28", "-std=c++20", "-O2", "-g",
                    "-static-libstdc++", "-I", sdk, HERE / "example.cpp", library,
                    "-lvulkan", "-o", exe], check=True)
    hashes = {path.name: digest(path) for path in (library, exe, HERE / "example.cpp")}
    with emulator(report) as connection:
        device = TestDevice(*connection, report)
        folder = "/data/local/tmp/" + report.name
        device.shell("mkdir " + folder)
        device.adb("push", str(exe), folder + "/example")
        command = f"cd {folder} && chmod 755 example && ./example"
        try:
            result = subprocess.run([*device.command, "shell", "-T", command], timeout=180,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            (report / "result.log").write_bytes(result.stdout)
            print(result.stdout.decode("utf8", errors="replace"), flush=True)
            result.check_returncode()
            if not result.stdout.rstrip().endswith(b"PASS"):
                raise RuntimeError("Missing completed dispatch and readback checks")
            for name in (f"{kind}{i}.rgba" for i in range(8) for kind in ("out", "fg")):
                path = report / name
                device.adb("pull", folder + "/" + name, str(path))
                if path.stat().st_size != 480 * 288 * 4:
                    raise RuntimeError(f"Incomplete readback in {path}")
                hashes[name] = digest(path)
                Image.frombytes("RGBA", (480, 288), path.read_bytes()).save(path.with_suffix(".png"))
        finally:
            (report / "logcat.log").write_bytes(device.shell("logcat -d -t 600", check=False))
    if any(hashes[f"out{i}.rgba"] == hashes[f"out{i+4}.rgba"] for i in range(4)):
        raise RuntimeError("Sharpening did not change corresponding output frames")
    for i in (1, 2, 3, 5, 6, 7):
        if hashes[f"fg{i}.rgba"] in (hashes[f"out{i}.rgba"], hashes[f"out{i-1}.rgba"]):
            raise RuntimeError(f"Frame {i} repeated an endpoint")
    (report / "verified.json").write_text(json.dumps(hashes, indent=2), encoding="utf8")


if __name__ == "__main__":
    main()
