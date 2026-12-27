"""Compare two native event runs on the same renderer. Re-read logs using one parser."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
from statistics import median

from measure_performance import summarize, VISUAL_FLAGS

SETTINGS = ("adapter", "driver", "drawable", "render", "quality", "scale", "present",
            "hdr", "map", "weather", "time")


def read(folder: Path, cases):
    rows = json.loads((folder / "report.json").read_text(encoding="utf8"))
    if len({(r["sha256"], r.get("shader_sha256")) for r in rows}) != 1:
        raise ValueError(f"Missing or mixed builds in {folder}")
    groups = {}
    seen = set()
    expected_repeats = {}
    for meta in rows:
        case, name = meta["case"], meta["log"]
        if cases and case not in cases:
            continue
        if meta["capture"] or meta["gpu"] != "off" or name in seen or Path(name).name != name:
            raise ValueError(f"Need unique timing logs without capture or GPU waits in {folder}")
        seen.add(name)
        loops = len(meta.get("hops", ())) // 2
        log = (folder / name).read_text(encoding="utf8", errors="replace")
        if '[GPU-STAGES]' in log or '[GPU-FRAME]' in log:
            raise ValueError(f"Diagnostic GPU waits in {folder / name}")
        repeats = meta.get("requested_repeats")
        if expected_repeats.setdefault(case, repeats) != repeats:
            raise ValueError(f"Mixed repeat counts for {case}")
        row = summarize(log, case, loops)
        visuals = [flag for flag in VISUAL_FLAGS if flag in meta.get("command", ())]
        if row.get("scene_probe") or meta.get("visuals", []) != visuals:
            raise ValueError(f"Diagnostic run or unverified visual configuration in {folder / name}")
        row["visuals"] = visuals
        # Showers and the heavy-rain preset can both report weather=rain.
        row["sky_override"] = [arg for arg in meta.get("command", ()) if arg.startswith("--sky=")]
        if any(row[k] != meta[k] for k in SETTINGS) or row.get("traffic") != meta.get("traffic"):
            raise ValueError(f"Report does not match {folder / name}")
        groups.setdefault(case, []).append(row)
    if not groups or (cases and set(cases) != groups.keys()):
        raise ValueError(f"Missing cases in {folder}")
    for case, count in expected_repeats.items():
        if count is not None and count != len(groups[case]):
            raise ValueError(f"Incomplete {case} runs in {folder}, expected {count}")
    return groups


def signature(case, row):
    settings = {k: row[k] for k in SETTINGS}
    settings["visuals"] = row["visuals"]
    for key in ("fxaaQuality", "shadowCache"):
        if key in row:
            settings[key] = row[key]
    if row.get("fsr","off")!="off":
        for key in ("fsr","fsrActive","fsrSharpness"):
            settings[key]=row[key]
    if row.get("sky_override"):
        settings["sky_override"] = row["sky_override"]
    if "traffic" in row:
        settings["traffic"] = row["traffic"]
    if case == "maps":
        # Switches use real wall time. The number of old-map frames can differ.
        settings["hops"] = [(h["map"], h["visit"]) for h in row["hops"]]
    else:
        settings.update(ticks=row["ticks"], frames=row["validFrames"])
        if "fast" in row:
            settings.update(fast_min_kmh=row["fast"]["min_kmh"], fast_frames=row["fast"]["wall"]["count"])
        if "trajectory" in row:
            settings["trajectory"]=row["trajectory"]
        if case == "ride":
            settings["events"] = [(k, v["frame"]) for k, v in row["phone"].items()]
            settings["refreshes"] = [v["frame"] for v in row["refreshes"]]
            settings["end"] = (row["last"]["x"], row["last"]["z"])
    return settings


def metrics(case, row):
    out = {"peak_ws_mib": row["peak"], "private_end_mib": row["priv"],
           "one_percent_low_fps": row["one_percent_low_fps"]}
    if case == "maps":
        hops = row["hops"]
        out.update(transition_max_ms=row["transition_max"],
                   peak_commit_mib=max(h["peak_commit"] for h in hops))
        for h in hops:
            name = f"{h['map']}.{h['visit']}."
            for key in ("first_submit", "ctrl", "max_interval", "commit_interval", "mesh_crc", "chunks", "grid"):
                out[name + key + "_ms"] = h[key]
            for key in ("geometry", "new_static", "staging", "cover", "signs"):
                out[name + key + "_mib"] = h[key] / 1048576
            for key in ("overlap_priv", "overlap_ws", "local_overlap", "nonlocal_overlap"):
                out[name + key + "_mib"] = h[key]
    else:
        out.update({k + "_ms": v for k, v in row["wall"].items() if k != "count"})
        out.update(over_60hz=row["over_60hz"], over_30hz=row["over_30hz"])
        if "fast" in row:
            fast=row["fast"]
            out.update({"fast_"+k+"_ms": v for k,v in fast["wall"].items() if k != "count"})
            out.update({"fast_"+k: fast[k] for k in ("one_percent_low_fps","over_60hz","over_30hz")})
        out.update(main_draws=row["main_draws"], main_tris=row["main_tris"])
        if case == "ride":
            out.update({key + "_ms": v["interval"] for key, v in row["phone"].items()})
            out.update(font_bytes=row["font_bytes"], font_wait_ms=row["font_wait"])
            for key in ("field_draws", "field_tris"):
                out[key] = median(v[key] for v in row["refreshes"])
    return out


def compare(before: Path, after: Path, cases=None):
    old, new = read(before, cases), read(after, cases)
    if old.keys() != new.keys():
        raise ValueError("Different scenarios. Select the same subset with --cases")
    result = {}
    for case, a in old.items():
        b = new[case]
        expected = signature(case, a[0])
        if len(a) != len(b) or any(signature(case, r) != expected for r in a + b):
            raise ValueError(f"Incompatible device, workload or repeat count for {case}")
        aa, bb = ([metrics(case, r) for r in batch] for batch in (a, b))
        rows = {}
        print(case, expected["adapter"], expected["render"], len(a), "runs each")
        for key in aa[0]:
            x, y = (median(r[key] for r in batch) for batch in (aa, bb))
            rows[key] = dict(before=x, after=y, delta=y-x)
            print(f"{key:35s} {x:12.3f} -> {y:12.3f} ({y-x:+.3f})")
        result[case] = dict(settings=expected, repeats=len(a), medians=rows)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--cases", nargs="+")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    data = compare(args.before, args.after, args.cases)
    if args.out:
        args.out.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf8")
