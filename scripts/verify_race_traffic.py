"""WHUT morning and GDUT Tuanknot through the second gate. Each run uses a scratch profile.

python -B scripts/verify_race_traffic.py --capture --repeat 3
"""
import argparse
import json
import re
import statistics
from verify import BUILD, Report
from capture_retention import rotate, storage_report

TICKS = (0, 300, 420, 480, 540, 600, 660, 780, 1440, 1620, 1740, 1800, 1860, 1920, 1980, 2040, 2160, 3000)
GDUT_TICKS = tuple(range(1080, 1921, 60)) + tuple(range(2340, 2941, 60)) + (3600,)
GDUT = ("--map=gdut", "--traffic-course=tuanknot")
TAIL = (*GDUT, "--traffic-seed=2", "--traffic-offset=5")
CROSSING = (*GDUT, "--traffic-density=3", "--traffic-seed=345")
EXTENDED = {"gdut-tail-long", "gdut-tail-wobble", "gdut-tail-clear", "gdut-crossing", "gdut-crossing-lift",
            "gdut-cut-left", "gdut-303", "gdut-364"}
CASES = {
    "gdut-tail": TAIL,
    "gdut-cut-left": (*TAIL, "--traffic-cut-left"),
    "gdut-303": (*GDUT, "--traffic-seed=303"),
    "gdut-364": (*GDUT, "--traffic-seed=364"),
    "gdut-tail-long": TAIL,
    "gdut-tail-wobble": (*TAIL, "--traffic-wobble"),
    "gdut-tail-clear": (*GDUT, "--traffic-seed=3", "--traffic-offset=5"),
    "gdut-crossing": CROSSING,
    "gdut-crossing-lift": (*CROSSING, "--traffic-lift"),
    "gdut-off": (*GDUT, "--traffic-density=0"),
    "gdut-draw": (*GDUT, "--traffic-draw"),
    "gdut-station": (*GDUT, "--traffic-seed=2"),
    "gdut-rush": (*GDUT, "--traffic-seed=2", "--traffic-density=3"),
    "gdut-legacy": (*GDUT, "--traffic-legacy"),
    "gdut-merge": (*GDUT, "--traffic-seed=19"),
    "follow": ("--traffic-seed=73",),
    "follow-lift": ("--traffic-seed=73", "--traffic-lift"),
    "catch": ("--traffic-seed=213",),
    "catch-lift": ("--traffic-seed=213", "--traffic-lift"),
    "off": ("--traffic-density=0",),
    "legacy": ("--traffic-legacy",),
    "station": ("--traffic-seed=1",),
    "merge": ("--traffic-seed=6",),
    "yield": ("--traffic-seed=20",),
    "quiet": ("--traffic-seed=12",),
    "rush": ("--traffic-seed=1", "--traffic-density=3"),
    "clear-right": ("--traffic-seed=12", "--traffic-right"),
    "station-right": ("--traffic-seed=18", "--traffic-right"),
    "station-pass": ("--traffic-seed=18",),
    "early-brake": ("--traffic-seed=1", "--traffic-right", "--traffic-brake"),
    "draw": ("--traffic-draw",),
    "cross-clear": ("--traffic-seed=100",),
    "turn": ("--traffic-seed=79",),
    "turn-late": ("--traffic-seed=79", "--traffic-delay"),
    "left-pass": ("--traffic-seed=18", "--traffic-left"),
    "inbound": ("--traffic-seed=50",),
    "inbound-left": ("--traffic-seed=50", "--traffic-left"),
    "wide": ("--traffic-seed=92",),
    "wide-right": ("--traffic-seed=92", "--traffic-right"),
    "wide-brake": ("--traffic-seed=92", "--traffic-brake"),
    "meet": ("--traffic-seed=221", "--traffic-left"),
    "meet-late": ("--traffic-seed=221", "--traffic-left", "--traffic-delay"),
}


def case_ticks(name):
    if name in EXTENDED:
        return GDUT_TICKS + (4200, 4500, 4560, 4800, 5400)
    return GDUT_TICKS if name.startswith("gdut-") else TICKS


def summarize(path, capture):
    text = path.read_text(encoding="utf-8")
    name = path.stem.rsplit("-", 1)[0]
    gdut = name.startswith("gdut-")
    ticks = case_ticks(name)
    label = "official-gdut-tuanknot-forward-1" if gdut else "WHUT morning"
    if f"[PASS] {label}" not in text or "next_gate=2" not in text:
        raise ValueError("Missing second gate or retry")
    if capture:
        for tick in ticks:
            image = path.with_suffix("") / f"race-{tick}.bmp"
            if image.stat().st_size < 960*540*3:
                raise ValueError(f"Incomplete image {image}")
    end = next(line for line in text.splitlines() if line.startswith(f"[TRAFFIC] tick={ticks[-1]} "))
    fields = dict(re.findall(r"(\w+)=(\S+)", end.split(" | ", 1)[0]))
    entry = {k: float(fields[k]) for k in ("travel", "impacts", "contact", "kmh")}
    entry["actors"] = int(re.search(r"actors=(\d+)", text)[1])
    if name in ("draw", "gdut-draw"):
        course = "tuanknot" if gdut else "morning"
        starts = [int(x) for x in re.findall(rf"\[Race traffic\] course={course} seed=(\d+)", text)]
        trial = re.search(r"same-course reselection first=(\d+) retry=(\d+) next=(\d+)", text)
        if not trial or starts != list(map(int, trial.groups())) or starts[0] != starts[1] or starts[0] == starts[2]:
            raise ValueError("Actual fleet seeds must match the ordinary draw, retry and reselection")
    # The shuttle now takes its own turn. Entering immediately conflicts
    # with it, delaying the same start by 1.5 seconds clears the junction.
    if name == "turn" and (not entry["contact"] or not entry["impacts"]):
        raise ValueError("Missing impact on the occupied shuttle turn")
    if name in ("yield", "cross-clear", "turn-late", "left-pass", "inbound", "wide-right", "wide-brake", "meet-late"):
        if entry["contact"]:
            raise ValueError("Unexpected contact, including a light separation")
    if name == "station-pass" and not entry["contact"]:
        raise ValueError("Expected a light separation without an impact")
    if name in ("yield", "clear-right", "station-pass") and entry["impacts"]:
        raise ValueError("Unexpected traffic impact on the clear line")
    if name == "station-right" and not entry["impacts"]:
        raise ValueError("The occupied passing lane has lost contact")
    if name in ("off", "gdut-off") and (entry["actors"] or entry["impacts"] or entry["contact"]):
        raise ValueError("Off must be empty")
    if name in ("gdut-station", "gdut-merge") and "role=6 " not in text:
        raise ValueError("Station departure missing")
    if name in ("follow-lift", "catch-lift", "gdut-crossing-lift", "gdut-tail-clear") and entry["contact"]:
        raise ValueError("Late speed reduction failed to avoid contact")
    if not capture:
        frames = [line[8:].split(",") for line in text.splitlines() if line.startswith("[FRAME] ")]
        times = sorted(float(row[2]) for row in frames if 366 <= int(row[1]) < 3360)
        if len(times) < 1490:
            raise ValueError("Incomplete frame trace")
        for pct in (50, 95, 99):
            entry[f"p{pct}_ms"] = times[int((len(times)-1)*pct/100)]
        entry["peak_mib"] = float(re.search(r"peak=([0-9.]+)", text)[1])
        entry["over_16ms"] = sum(t > 16.667 for t in times)
    return entry


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--capture", action="store_true")
    parser.add_argument("--cases", choices=CASES, nargs="+", default=["off", "legacy", "station", "rush"])
    args = parser.parse_args()
    if args.repeat < 1:
        parser.error("repeat must be positive")
    storage_report()
    report = Report()
    results = {case: [] for case in args.cases}
    for i in range(args.repeat + int(args.capture)):
        capture = i == args.repeat
        for case in args.cases:
            label = f"{case}-{'capture' if capture else i+1}"
            ticks = case_ticks(case)
            options = ["--verify-traffic-race", "--no-audio", "--width=960", "--height=540",
                       "--present-mode=immediate", "--time=12:00", "--sky=clear", *CASES[case],
                       "--capture-ticks=" + (",".join(map(str, ticks)) if capture else str(ticks[-1]))]
            options.append("--save-dir=" + (report.folder / label / "profiles").as_posix())
            if capture:
                options.append("--capture-dir=" + (report.folder / label).as_posix())
            else:
                options.append("--perf-frames")

            def validate(log):
                row = summarize(log, capture)
                if not capture:
                    results[case].append(row)
            report.run(label, BUILD/"FORZERO 2.exe", *options, timeout=150, validate=validate)
    medians = {case: {k: statistics.median(r[k] for r in rows) for k in rows[0]}
               for case, rows in results.items() if rows}
    (report.folder/"traffic.json").write_text(json.dumps({"median": medians, "runs": results}, indent=2))
    print(json.dumps(medians, indent=2))
    status = report.result()
    if not status and args.capture:
        rotate(report.folder, series="campus-race" if any(case.startswith("gdut-") for case in args.cases) else "whut-race")
    return status


if __name__ == "__main__":
    raise SystemExit(main())
