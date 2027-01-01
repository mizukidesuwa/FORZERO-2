"""Compare lane, edge and footway rides with the same production client and throttle."""
import argparse
import csv
from datetime import datetime
import json
import math
from pathlib import Path

from render_samples import capture
from runtime_content import ROOT
from verify_scenery import straight_inputs


def straight(site):
    traffic = json.loads((ROOT / "assets/traffic" / (site + ".json")).read_bytes())
    choices = []
    for i, path in enumerate(traffic["paths"]):
        actor = next((v for v in traffic["templates"] if v["path"] == i and v.get("direction", 1) == 1
                      and v["kind"] not in ("bike", "shared", "ebike")), None)
        if actor is None:
            continue
        lane = actor.get("offset", actor.get("lane"))
        if not lane:
            continue
        r = path["rows"]
        for k in range(4, len(r), 4):
            x, z = r[k-3], r[k-1]
            yaw = math.atan2(r[k+3]-z, r[k+1]-x)
            choices.append((r[k]-r[k-4], x, z, yaw, path["width"], lane))
    length, *start = max(choices, key=lambda row: row[0])
    if length < 200:
        raise ValueError(f"{site}: missing long motor traffic straight")
    return start


def ride(build, site, vehicle, out, inputs, steps, mode, offset, start):
    x, z, yaw = start
    dx, dz = math.cos(yaw), math.sin(yaw)
    x += 23*dx - offset*dz
    z += 23*dz + offset*dx
    flags = ["--headless", "--capture-ride", "--place-dressing", "--sky-lighting", "--surface-response",
             f"--vehicle={vehicle}", f"--script-start={x},{z},{yaw}"]
    if mode != "off":
        flags.append("--capture-traffic")
    folder = out / f"{site}-{vehicle}-{mode}"
    rows = capture(build, folder, site, flags, ticks=(90, steps//2, steps),
                   inputs=inputs, low_power=False, runtime_root=ROOT)
    with (folder / "sound.csv").open(encoding="utf8", newline="") as f:
        sound = list(csv.DictReader(f))
    if len(sound) != len(rows):
        raise ValueError(f"{folder}: incomplete traffic samples")
    # Stock suspension briefly extends at speed over a crest. Reject a jump
    # or a ride on another level, while keeping *all* samples in the result.
    travel = json.loads((ROOT/"assets/physics/ride.json").read_bytes())["surfaces"]["terrainContactRules"]["contactTravel"]
    for row in rows:
        contact = row["terrainContact"]
        if contact["overDeck"] or (not contact["groundedSupport"] and
                                   max(contact["frontGap"], contact["rearGap"]) > travel):
            raise ValueError(f"{folder}: left the street at tick {row['tick']}")
    pos = rows[-1]["position"]
    result = {"meters": (pos[0]-x)*dx + (pos[2]-z)*dz, "kmh": rows[-1]["speed"]*3.6,
              "nearby": max(int(a["others"]) for a in sound),
              "contact": any(int(a["impacts"]) for a in sound)}
    if mode == "off" and (result["contact"] or result["nearby"]):
        raise ValueError(f"{folder}: traffic still present")
    return rows, result


def moving_entry(build, out, site, vehicle, inputs, edge, start, side, half):
    # Accelerate on the carriageway for four seconds, then steer out and
    # countersteer. Use the same inputs for each vehicle on every map.
    steps = 1440
    turn = out / f"{site}-{vehicle}-turn.jsonl"
    push, counter = (.30, 1.02) if vehicle == "bike" else (.18, 1.05)
    base = json.loads(inputs.read_bytes().splitlines()[0])
    with turn.open("x", encoding="utf8") as f:
        for tick in range(steps+1):
            steer = (1 if 480 <= tick < 552 else -counter if 552 <= tick < 624 else 0)
            print(json.dumps(dict(base, tick=tick, tMs=tick*1000/120, steering=steer*side*push)), file=f)
    rows, result = ride(build, site, vehicle, out, turn, steps, "turn", (half-.6)*side, start)
    x, z, heading = start
    dx, dz = math.cos(heading), math.sin(heading)
    strip = [side*((r["position"][2]-z)*dx-(r["position"][0]-x)*dz)-half
             for r in rows if r["tick"] >= 720]
    result["entryKmh"] = rows[239]["speed"]*3.6
    if (rows[:240] != edge[:240] or result["entryKmh"] < (38 if vehicle == "bike" else 70)
            or result["contact"] or not strip or min(strip) < .8 or max(strip) > 1.7
            or not 10 < result["kmh"] < 24 or result["meters"]-rows[239]["travel"] < 32):
        raise ValueError(f"{site}-{vehicle}: unexpected fast entry or exit from the sidewalk: {result}")
    return result


def check(build, out, site, vehicle, inputs, steps):
    x, z, heading, half, lane = straight(site)
    side = math.copysign(1., lane)
    walk = (half + 1.22)*side
    data, stats = {}, {}
    for mode, offset in [("lane", lane), ("edge", (half-.6)*side), ("walk", walk), ("off", walk)]:
        data[mode], stats[mode] = ride(build, site, vehicle, out, inputs, steps, mode, offset, (x, z, heading))
    stats["turn"] = moving_entry(build, out, site, vehicle, inputs, data["edge"], (x, z, heading), side, half)
    name = f"{site}-{vehicle}"
    (out / (name + ".json")).write_text(json.dumps(stats, indent=2), encoding="utf8")
    distance = {key: stats[key]["meters"] for key in data}
    if (min(distance["edge"], distance["lane"]) < 115 or distance["walk"] < 32
            or distance["walk"] > .72 * min(distance["lane"], distance["edge"])
            or distance["walk"] > .9 * distance["off"] or stats["walk"]["kmh"] > 24
            or stats["walk"]["contact"]):
        raise ValueError(f"{name}: a sustained footway ride bypassed traffic or hit a barrier: {stats}")
    # Until the first four metres there must be no response to the footway.
    early = [row for row in data["off"] if row["travel"] < 4]
    if not early or early != data["walk"][:len(early)]:
        raise ValueError(f"{name}: changed short access")
    if site == "yuehai" and vehicle == "bike" and not stats["lane"]["contact"]:
        raise ValueError(f"{name}: missing the obstructing vehicle")
    if site in ("bloomsbury", "yuehai") and not stats["walk"]["nearby"]:
        raise ValueError(f"{name}: missing nearby traffic")
    print(f"[PASS] {name} " + " ".join(f"{k}={d:.2f}m" for k, d in distance.items())
          + f" turn={stats['turn']['entryKmh']:.1f}->{stats['turn']['kmh']:.1f}km/h", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=Path("build"))
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    out = args.out or ROOT / "build/scratch/sidewalk" / datetime.now().strftime("%Y%m%d-%H%M%S")
    out.mkdir(exist_ok=False, parents=True)
    for vehicle, steps in (("bike", 1800), ("trail", 1080)):
        inputs = out / (vehicle + ".jsonl")
        straight_inputs(inputs, steps, 1)
        for site in ("yuehai", "bloomsbury", "whut", "gdut", "zzu"):
            check(args.build, out, site, vehicle, inputs, steps)


if __name__ == "__main__":
    main()
