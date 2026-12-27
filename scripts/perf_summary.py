"""Read-only summary of latest performance reports, motion runs, and asset sizes.

Usage:
    python -X utf8 scripts/perf_summary.py
    python -X utf8 scripts/perf_summary.py --limit 3 --run p1222-final
"""
from __future__ import annotations

import argparse
from collections import defaultdict
import json
from pathlib import Path
from statistics import median
import sys

from measure_performance import summarize

ROOT = Path(__file__).resolve().parent.parent


def short_adapter(name: str) -> str:
    if not name:
        return "-"
    s = name.replace("NVIDIA GeForce ", "").replace(" Laptop GPU", "")
    s = s.replace("AMD ", "").replace("(TM)", "").strip()
    return s[:22]


def fmt_num(value, digits: int = 2) -> str:
    if value is None:
        return "-"
    if isinstance(value, (int, float)):
        return f"{value:.{digits}f}"
    return str(value)


def low_fps(row: dict, folder: Path) -> float | None:
    value = row.get("one_percent_low_fps")
    if isinstance(value, (int, float)):
        return value
    # Old reports retained only ten outliers. Recompute from the original
    # stream when present, never estimate the tail from p99 or those ten rows.
    name = row.get("log")
    if not isinstance(name, str) or Path(name).name != name or not name.endswith(".log"):
        return None
    try:
        log = (folder / name).read_text(encoding="utf8", errors="replace")
        parsed = summarize(log, row["case"], len(row.get("hops", ())) // 2)
    except (OSError, ValueError, KeyError, StopIteration, IndexError, TypeError):
        return None
    return parsed["one_percent_low_fps"] if parsed["wall"] == row.get("wall") else None


def summarize_performance(limit: int, run_filter: str | None) -> None:
    perf_root = ROOT / "build/performance"
    print("=== Performance Reports (build/performance) ===")
    if not perf_root.is_dir():
        print("  (no build/performance directory)")
        return
    reports = sorted(
        perf_root.glob("*/report.json"),
        key=lambda p: p.stat().st_mtime,
        reverse=True,
    )
    if run_filter:
        reports = [p for p in reports if run_filter.lower() in p.parent.name.lower()]
    reports = reports[:limit]
    if not reports:
        print("  (no matching report.json)")
        return

    header = (
        f"{'run':26s} {'case':11s} {'adapter':16s} {'qual':8s} "
        f"{'mean ms':>7s} {'p95 ms':>6s} {'p99 ms':>6s} {'max ms':>6s} {'1% Low FPS':>10s} "
        f"{'draws':>6s} {'tris':>8s} {'ws':>6s} {'peak':>6s} {'priv':>6s} {'hopMax':>7s}"
    )
    print(header)
    print("-" * len(header))
    for report_path in reports:
        run_name = report_path.parent.name
        try:
            rows = json.loads(report_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            print(f"{run_name:26s} <read error: {exc}>")
            continue
        if not isinstance(rows, list) or not rows:
            continue
        grouped: dict[tuple[str, str, str], list[dict]] = defaultdict(list)
        for row in rows:
            if not isinstance(row, dict):
                continue
            key = (
                str(row.get("case", "?")),
                short_adapter(str(row.get("adapter", ""))),
                str(row.get("quality", "?")),
            )
            grouped[key].append(row)
        for (case, adapter, quality), items in grouped.items():
            walls = [r.get("wall") for r in items if isinstance(r.get("wall"), dict)]
            mean_ms = median(w["mean"] for w in walls if "mean" in w) if walls else None
            p95_ms = median(w["p95"] for w in walls if "p95" in w) if walls else None
            p99_ms = median(w["p99"] for w in walls if "p99" in w) if walls else None
            max_ms = median(w["max"] for w in walls if "max" in w) if walls else None
            lows = [low_fps(r, report_path.parent) for r in items]
            low = median(lows) if None not in lows else None
            draws_vals = [r["main_draws"] for r in items if isinstance(r.get("main_draws"), (int, float))]
            tris_vals = [r["main_tris"] for r in items if isinstance(r.get("main_tris"), (int, float))]
            ws_vals = [r["ws"] for r in items if isinstance(r.get("ws"), (int, float))]
            peak_vals = [r["peak"] for r in items if isinstance(r.get("peak"), (int, float))]
            priv_vals = [r["priv"] for r in items if isinstance(r.get("priv"), (int, float))]
            hop_vals = [r["transition_max"] for r in items if isinstance(r.get("transition_max"), (int, float))]
            print(
                f"{run_name[:26]:26s} {case[:11]:11s} {adapter[:16]:16s} {quality[:8]:8s} "
                f"{fmt_num(mean_ms):>7s} {fmt_num(p95_ms):>6s} {fmt_num(p99_ms):>6s} {fmt_num(max_ms):>6s} "
                f"{fmt_num(low):>10s} "
                f"{fmt_num(median(draws_vals) if draws_vals else None, 0):>6s} "
                f"{fmt_num(median(tris_vals) if tris_vals else None, 0):>8s} "
                f"{fmt_num(median(ws_vals) if ws_vals else None, 1):>6s} "
                f"{fmt_num(median(peak_vals) if peak_vals else None, 1):>6s} "
                f"{fmt_num(median(priv_vals) if priv_vals else None, 1):>6s} "
                f"{fmt_num(median(hop_vals) if hop_vals else None, 1):>7s}"
            )


def summarize_motion(limit: int, run_filter: str | None) -> None:
    motion_root = ROOT / "build/motion"
    print("\n=== Motion Reports (build/motion) ===")
    if not motion_root.is_dir():
        print("  (no build/motion directory)")
        return
    reports = sorted(
        motion_root.glob("*/report.json"),
        key=lambda p: p.stat().st_mtime,
        reverse=True,
    )
    if run_filter:
        reports = [p for p in reports if run_filter.lower() in p.parent.name.lower()]
    reports = reports[:limit]
    if not reports:
        print("  (no matching report.json)")
        return

    header = (
        f"{'run':28s} {'map':12s} {'wthr':5s} {'qual':8s} {'adapter':16s} "
        f"{'fps/mean':>9s} {'p95':>6s} {'p99':>6s} {'ws':>6s}"
    )
    print(header)
    print("-" * len(header))
    for report_path in reports:
        run_name = report_path.parent.name
        try:
            rows = json.loads(report_path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            print(f"{run_name:28s} <read error: {exc}>")
            continue
        if isinstance(rows, dict):
            rows = [rows]
        if not isinstance(rows, list):
            continue
        for row in rows[:4]:
            if not isinstance(row, dict):
                continue
            stats = row.get("stats") if isinstance(row.get("stats"), dict) else {}
            wall = stats.get("wall") if isinstance(stats.get("wall"), dict) else stats
            primary = (
                wall.get("mean")
                or stats.get("meanMs")
                or stats.get("wallFps")
                or stats.get("avgFps")
                or stats.get("fps")
            )
            p95 = wall.get("p95") or stats.get("p95Ms")
            p99 = wall.get("p99") or stats.get("p99Ms")
            ws = stats.get("ws") or row.get("ws")
            print(
                f"{run_name[:28]:28s} {str(row.get('map', '?'))[:12]:12s} "
                f"{str(row.get('weather', '?'))[:5]:5s} {str(row.get('quality', '?'))[:8]:8s} "
                f"{short_adapter(str(row.get('adapter', '')))[:16]:16s} "
                f"{fmt_num(primary):>9s} {fmt_num(p95):>6s} {fmt_num(p99):>6s} {fmt_num(ws, 1):>6s}"
            )


def mib(size_bytes: int) -> float:
    return size_bytes / (1024 * 1024)


def summarize_assets() -> None:
    assets_root = ROOT / "assets"
    print("\n=== Asset Footprint (assets/, MiB) ===")
    if not assets_root.is_dir():
        print("  (no assets directory)")
        return

    maps_root = assets_root / "maps"
    runtime_total = 0
    source_total = 0
    if maps_root.is_dir():
        header = (
            f"{'map':14s} {'scene.fzmb':>10s} {'world.fzwq':>10s} {'props.fzpr':>10s} "
            f"{'scene.fzmesh':>12s} {'signs.fzsg':>10s}"
        )
        print(header)
        print("-" * len(header))
        for map_dir in sorted(p for p in maps_root.iterdir() if p.is_dir()):
            sizes = {}
            for name in ("scene.fzmb", "world.fzwq", "props.fzpr", "scene.fzmesh", "signs.fzsg"):
                fp = map_dir / name
                sizes[name] = fp.stat().st_size if fp.is_file() else 0
            runtime_total += sizes["scene.fzmb"] + sizes["world.fzwq"] + sizes["props.fzpr"]
            source_total += sizes["scene.fzmesh"] + sizes["signs.fzsg"]
            print(
                f"{map_dir.name:14s} "
                f"{mib(sizes['scene.fzmb']):10.2f} "
                f"{mib(sizes['world.fzwq']):10.2f} "
                f"{mib(sizes['props.fzpr']):10.2f} "
                f"{mib(sizes['scene.fzmesh']):12.2f} "
                f"{mib(sizes['signs.fzsg']):10.2f}"
            )

    print("\nCategory totals:")
    for category in ("vehicles", "garage", "traffic", "fonts", "arcade", "external"):
        folder = assets_root / category
        if not folder.is_dir():
            continue
        cat_runtime = 0
        cat_source = 0
        for fp in folder.rglob("*"):
            if not fp.is_file():
                continue
            sz = fp.stat().st_size
            if category == "garage" and fp.suffix == ".fzms":
                cat_source += sz
            else:
                cat_runtime += sz
        runtime_total += cat_runtime
        source_total += cat_source
        extra = f" (source .fzms: {mib(cat_source):.2f} MiB)" if cat_source else ""
        print(f"  assets/{category:10s}: {mib(cat_runtime):6.2f} MiB{extra}")

    print(
        f"Total runtime-oriented assets: {mib(runtime_total):.2f} MiB | "
        f"source-only (.fzmesh/.fzsg/.fzms): {mib(source_total):.2f} MiB"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--limit", type=int, default=5, help="Max recent runs per section (default: 5)")
    parser.add_argument("--run", help="Substring filter for run directory names")
    parser.add_argument("--no-motion", action="store_true", help="Skip build/motion summary")
    parser.add_argument("--no-assets", action="store_true", help="Skip assets/ footprint table")
    args = parser.parse_args()

    summarize_performance(args.limit, args.run)
    if not args.no_motion:
        summarize_motion(args.limit, args.run)
    if not args.no_assets:
        summarize_assets()
    return 0


if __name__ == "__main__":
    sys.exit(main())
