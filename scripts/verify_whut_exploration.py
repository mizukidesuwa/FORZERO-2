"""Ride two WHUT corridors in the background Windows client with the same bicycle."""
import argparse
import csv
import json
import math
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]
FRAMES = [400, 800, 1000, 1500, 2000, 2400, 2500, 2600, 2820, 3000, 3140, 3500,
          3900, 4040, 4500, 6000, 7000, 7500, 7600, 7720, 8000, 9200, 9600, 10000]


def ride(exe, client, via):
    folder = exe.parent / via
    folder.mkdir()
    trace = folder / "navigation.txt"
    with trace.open("w") as out:
        subprocess.run([exe, via, folder], stdout=out, cwd=ROOT, check=True)
    start, *nav = trace.read_text().splitlines()
    x, z, heading, gx, gz = start.split()
    ticks = int(nav[-1].split()[0])
    frames = [tick for tick in FRAMES if tick < ticks] + [ticks]
    with (folder / "client.log").open("w") as out:
        subprocess.run([client, "--headless", "--map=whut", "--vehicle=bike",
                        "--width=768", "--height=432", "--capture-hud", "--capture-ride", "--capture-traffic",
                        "--sky=clear", "--time=12:00", "--script-mode=standard", f"--script-start={x},{z},{heading}",
                        f"--save-dir={folder / 'profiles'}", f"--script-inputs={folder / 'inputs.jsonl'}",
                        f"--capture-dir={folder}", "--capture-ticks=" + ",".join(map(str, frames)),
                        f"--exit-after-ticks={ticks}"], cwd=ROOT, check=True, timeout=180,
                       stdout=out, stderr=subprocess.STDOUT)
    motion = [json.loads(line) for line in (folder / "motion.jsonl").read_bytes().splitlines()]
    with (folder / "sound.csv").open() as stream:
        sound = list(csv.DictReader(stream))
    if len(list(folder.glob("*.bmp"))) != len(frames) or len(motion) * 2 != ticks:
        raise ValueError(f"{via} incomplete capture")
    for i, (frame, audio, line) in enumerate(zip(motion, sound, nav, strict=True), 1):
        t, px, py, pz, distance, turn, ahead, points = map(float, line.split())
        if t != frame["tick"] or t != 2*i or math.dist(frame["position"], (px, py, pz)) > 1e-6:
            raise ValueError(f"{via} navigation and client diverged at {t}")
        if points < 2 or not frame["paved"] or int(audio["impacts"]):
            raise ValueError(f"{via} lost route, road or traffic clearance at {t}")
        if turn and abs(distance - ahead) < 1e-6:
            raise ValueError(f"{via} false turn at on-road destination, tick {t}")
    if math.hypot(px-float(gx), pz-float(gz)) > .4 or distance > .4:
        raise ValueError(f"{via} missed goal")
    close = sum(int(s["others"]) > 0 and float(s["nearest"]) <= 10 for s in sound) / 60
    grade = max(abs(math.tan(m["terrainContact"]["pitch"])) for m in motion)
    speed = min(m["speed"] for m in motion if m["tick"] > 500) * 3.6
    print(f"{via} {ticks/120:.2f}s {motion[-1]['travel']:.2f}m pitch grade {grade:.2%} "
          f"slowest after start {speed:.2f}km/h traffic within 10m {close:.2f}s")
    return start, min(m["position"][1] for m in motion)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build", help="Windows client and static libraries")
    build = parser.parse_args().build.resolve()
    client = build / "FORZERO 2.exe"
    folder = ROOT / "build/scratch/whut-explore" / str(time.time_ns())
    folder.mkdir(parents=True)
    exe = folder / "whut_route_inputs.exe"
    print(folder, flush=True)
    subprocess.run(["g++", "-std=gnu++20", "-O2", "-DNDEBUG", "-Isrc", "-Isrc/gpu/include", f"-L{build}",
                    "scripts/whut_route_inputs.cpp", "-lforzero_sim", "-lws2_32", "-liphlpapi",
                    "-lforzero_motion", "-lforzero_terrain", "-lforzero_core", "-lforzero_zip",
                    "-lforzero_import_engine", "-o", exe], cwd=ROOT, check=True)
    tunnel, low = ride(exe, client, "mouth")
    surface, high = ride(exe, client, "xGate")
    if tunnel != surface:
        raise ValueError("Different start, heading or goal")
    if high - low < 4:
        raise ValueError("Expected separate underpass and surface approaches")


if __name__ == "__main__":
    main()
