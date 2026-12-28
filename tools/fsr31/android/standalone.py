"""Run the Android FSR 3.1.4 library on a disposable x86_64 emulator without the game."""
import argparse
from datetime import datetime, timezone
import json
import math
import statistics
import subprocess
import sys

from PIL import Image

from build import HERE, NDK, WORK

sys.path.insert(0, str(HERE.parents[2] / "scripts"))
from emulator_suite import TestDevice, emulator
from runtime_content import digest


def gpu_timings(log):
    # Dispatch order in the pinned 3.1.4 SDK with sharpening and no debug view.
    columns = ("total", "prepare_inputs", "luma_pyramid", "shading_change_pyramid",
               "shading_change", "prepare_reactivity", "luma_instability", "accumulate_sharpen", "rcas")
    samples = []
    device, config = "", ""
    for line in log.splitlines():
        if " Vulkan " in line:
            device = line
        if line.startswith("GPU timing "):
            config = line.removeprefix("GPU timing ")
        if not line.startswith("GPU_MS "):
            continue
        _, frame, *values = line.split()
        row = list(map(float, values))
        if (int(frame) != len(samples) or len(row) != len(columns) or
                not all(math.isfinite(v) and v > 0 for v in row) or sum(row[1:]) > row[0] + 1e-6):
            raise ValueError(f"Invalid GPU timestamps: {line}")
        samples.append(row)
    if len(samples) != 80:
        raise ValueError(f"Expected 80 GPU samples, received {len(samples)}")
    if not device or not config:
        raise ValueError("Missing GPU timing configuration")
    report = {"device": device, "configuration": config,
              "warmup_frames": 16, "measured_frames": 64, "ms": {}}
    for name, values in zip(columns, zip(*samples[16:])):
        report["ms"][name] = {"median": statistics.median(values),
                              "p95": sorted(values)[math.ceil(.95 * len(values)) - 1]}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reuse-sdk", action="store_true", help="Use an existing x86_64 SDK build")
    parser.add_argument("--gpu-timing", action="store_true",
                        help="Measure Vulkan upscaler passes at 1592x1112 -> 2388x1668 without FG")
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
    flags = ["-DFZ_FSR31_GPU_TIMING"] if args.gpu_timing else []
    subprocess.run([clang, "--target=x86_64-linux-android28", "-std=c++20", "-O2", "-g", *flags,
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
            result = subprocess.run([*device.command, "shell", "-T", command],
                                    timeout=300 if args.gpu_timing else 180,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            (report / "result.log").write_bytes(result.stdout)
            print(result.stdout.decode("utf8", errors="replace"), flush=True)
            result.check_returncode()
            if not result.stdout.rstrip().endswith(b"PASS"):
                raise RuntimeError("Missing completed dispatch and readback checks")
            if args.gpu_timing:
                size = (2388, 1668)
                names = ["out79.rgba"]
                timings = gpu_timings(result.stdout.decode("utf8"))
                print(json.dumps(timings, indent=2))
            else:
                size = (480, 288)
                names = [f"{kind}{i}.rgba" for i in range(8) for kind in ("out", "fg")]
            for name in names:
                path = report / name
                device.adb("pull", folder + "/" + name, str(path))
                if path.stat().st_size != size[0] * size[1] * 4:
                    raise RuntimeError(f"Incomplete readback in {path}")
                hashes[name] = digest(path)
                Image.frombytes("RGBA", size, path.read_bytes()).save(path.with_suffix(".png"))
        finally:
            (report / "logcat.log").write_bytes(device.shell("logcat -d -t 600", check=False))
    if args.gpu_timing:
        (report / "gpu-timing.json").write_text(json.dumps(timings, indent=2), encoding="utf8")
    else:
        if any(hashes[f"out{i}.rgba"] == hashes[f"out{i+4}.rgba"] for i in range(4)):
            raise RuntimeError("Sharpening did not change corresponding output frames")
        for i in (1, 2, 3, 5, 6, 7):
            if hashes[f"fg{i}.rgba"] in (hashes[f"out{i}.rgba"], hashes[f"out{i-1}.rgba"]):
                raise RuntimeError(f"Frame {i} repeated an endpoint")
    (report / "verified.json").write_text(json.dumps(hashes, indent=2), encoding="utf8")


if __name__ == "__main__":
    main()
