#!/usr/bin/env python3
"""Real-client comparison, lawn passability regression, night/bidirectional
captures, and ABBAAB (3 alternating pairs) performance benchmark for WHUT.

Hardened safety & reproducibility rules:
- Zero dependency on any historical review directory.
- Reads `--build-dir/before` and `--build-dir/after` strictly read-only.
- Refuses ANY `--out-dir` that equals or is ANY descendant of `before/` or
  `after/` (resolved via `realpath` + `normcase` + reparse/junction check)
  BEFORE creating any directory or file.
- Strict `[STATS]` + `[GPU-FRAME]` parser separating `run_count=1` from
  `sample_count` (frames included in the average), rejecting prefix pollution,
  duplicate/empty keys, unknown keys, and missing values.
- Tracks each phase (`lawn_regression`, `captures`,
  `perf_abbaab_frame_interval`, `perf_gpu_frame_reference`) independently so
  a later failure never overwrites an earlier PASSED phase or mislabels an
  unexecuted phase.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import os
import re
import subprocess
import sys
from pathlib import Path
from statistics import mean, median

_LAB_DIR = str(Path(__file__).resolve().parent)
if _LAB_DIR not in sys.path:
    sys.path.insert(0, _LAB_DIR)
from image_compare import make_side_by_side_png  # noqa: E402
from lab_common import (  # noqa: E402
    check_no_reparse_in_path,
    is_reparse_or_symlink,
    make_unique_out_dir_under,
    sha256,
    validate_empty_out_dir,
)

ROOT = Path(__file__).resolve().parents[2]
PREVIEW_ROOT = ROOT / "build/whut-art-preview"
EXE = ROOT / "build/FORZERO 2.exe"
REQUIRED_BUILD_FILES = ("scene.fzmb", "world.fzwq", "props.fzpr", "signs.fzsg")

GPU_FRAME_LINE_RE = re.compile(r"^\[GPU-FRAME\] (.+)$")
STATS_LINE_RE = re.compile(r"^\[STATS\] (.+)$")
GPU_ALLOWED_KEYS = frozenset({"singleFenceGpu", "swapWait", "fenceOverhead"})
MS_NUM_RE = re.compile(r"^([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)ms$")
INT_RE = re.compile(r"^\d+$")


def _is_same_or_descendant(candidate: Path, parent_dir: Path) -> bool:
    real_cand = os.path.normcase(os.path.realpath(str(candidate)))
    real_parent = os.path.normcase(os.path.realpath(str(parent_dir)))
    try:
        return os.path.commonpath([real_cand, real_parent]) == real_parent
    except ValueError:
        return False


def check_out_dir_not_inside_inputs(out_dir: Path, build_dir: Path) -> str | None:
    for side in ("before", "after"):
        side_dir = build_dir / side
        if _is_same_or_descendant(out_dir, side_dir):
            return f"Refusing output path inside read-only input directory '{side}': {out_dir} (under {side_dir})"
    return None


def make_unique_out_dir(prefix: str = "capture") -> Path:
    return make_unique_out_dir_under(PREVIEW_ROOT, prefix)


def validate_out_dir(raw: Path | None, build_dir: Path | None = None) -> tuple[Path | None, str | None]:
    extra = (lambda p: check_out_dir_not_inside_inputs(p, build_dir)) if build_dir is not None else None
    return validate_empty_out_dir(raw, make_default=lambda: make_unique_out_dir("capture"), extra_check=extra)


def validate_build_dir(raw: Path | None) -> tuple[Path | None, dict[str, dict[str, str]], str | None]:
    if raw is None:
        return None, {}, "--build-dir is required unless --parse-gpu-logs is used."
    build_dir = Path(os.path.abspath(str(raw)))
    err = check_no_reparse_in_path(build_dir)
    if err:
        return None, {}, err
    if not build_dir.is_dir():
        return None, {}, f"Build directory does not exist: {build_dir}"
    hashes: dict[str, dict[str, str]] = {"before": {}, "after": {}}
    missing = []
    for side in ("before", "after"):
        side_dir = build_dir / side
        if is_reparse_or_symlink(side_dir) or not side_dir.is_dir():
            missing.append(str(side_dir))
            continue
        for name in REQUIRED_BUILD_FILES:
            fp = side_dir / name
            if not fp.is_file():
                missing.append(str(fp))
            else:
                hashes[side][name] = sha256(fp)
    if missing:
        return None, hashes, f"Missing required build-dir inputs: {missing}"
    return build_dir, hashes, None


def write_controls(path: Path, total_ticks: int, mode: str):
    lines = []
    for tick in range(total_ticks):
        if mode == "stop":
            gas = sprint = False
            brake = True
        elif mode == "gas_full":
            gas = True
            brake = False
            sprint = False
        elif mode == "cruise":
            gas = tick < int(total_ticks * 0.92)
            brake = False
            sprint = False
        elif mode == "sprint":
            gas = True
            brake = False
            sprint = True
        else:
            raise ValueError(f"Unknown control mode: {mode}")
        lines.append(json.dumps({
            "tick": tick,
            "tMs": tick * 1000.0 / 120.0,
            "gas": gas,
            "gasPressure": 1.0 if gas else 0.0,
            "brake": brake,
            "brakePressure": 0.5 if brake else 0.0,
            "digitalBrake": False,
            "steering": 0.0,
            "left": False,
            "right": False,
            "sprint": sprint,
            "brakePress": 1 if brake else 0,
        }))
    path.write_text("\n".join(lines) + "\n", encoding="utf8")


def run_client(label: str, variant: str, out_dir: Path, before_dir: Path, after_dir: Path,
               start: str, input_path: Path, exit_ticks: int, capture_ticks: list[int] | None,
               sky: str = "clear", time_str: str = "12:00", weather: str | None = None,
               width=1280, height=720, fullscreen=False, perf=False, profile_gpu: str = "off") -> tuple[str, Path]:
    out_dir.mkdir(parents=True, exist_ok=False)
    save_dir = out_dir / "save"
    save_dir.mkdir(parents=True, exist_ok=False)
    asset_dir = before_dir if variant == "before" else after_dir
    cmd = [
        str(EXE), "--no-audio",
        f"--width={width}", f"--height={height}",
        "--quality=clear", "--render-scale=100",
        "--present-mode=immediate",
        "--map=whut",
        "--trace-camera",  # ALWAYS passed so traffic=0 is strictly enforced!
        "--script-mode=standard",
        f"--script-start={start}",
        f"--script-inputs={input_path}",
        f"--save-dir={save_dir}",
        f"--capture-dir={out_dir}",
        f"--sky={sky}",
        f"--time={time_str}",
        "--camera=third",
        f"--exit-after-ticks={exit_ticks}",
        f"--mesh={asset_dir / 'scene.fzmb'}",
        f"--world={asset_dir / 'world.fzwq'}",
    ]
    if weather:
        cmd.append(f"--weather={weather}")
    if capture_ticks:
        cmd.append("--capture-ticks=" + ",".join(map(str, capture_ticks)))
    if perf:
        cmd.extend(["--perf-frames", "--warmup-frames=60"])
    if profile_gpu != "off":
        cmd.append(f"--profile-gpu={profile_gpu}")
    if fullscreen:
        cmd.append("--fullscreen")

    (out_dir / "cmd.json").write_text(json.dumps(cmd, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
    log_path = out_dir / "run.log"
    print(f"[RUN] {variant}/{label}", flush=True)
    with log_path.open("wb") as log:
        res = subprocess.run(cmd, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, timeout=240,
                             creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    text = log_path.read_text(encoding="utf8", errors="replace")
    if res.returncode != 0 or "app exited cleanly" not in text:
        print(text[-1500:], file=sys.stderr)
        raise RuntimeError(f"{variant}/{label} failed (rc={res.returncode}), see {log_path}")

    if capture_ticks:
        motion_file = out_dir / "motion.jsonl"
        if not motion_file.is_file() or motion_file.stat().st_size == 0:
            raise RuntimeError(f"{variant}/{label} missing or empty motion.jsonl: {motion_file}")
        found_ticks = set()
        for bmp in out_dir.glob("frame-*.bmp"):
            m = re.search(r"tick(\d+)\.bmp$", bmp.name)
            if m:
                found_ticks.add(int(m.group(1)))
        missing_ticks = [t for t in capture_ticks if t not in found_ticks]
        if missing_ticks:
            raise RuntimeError(f"{variant}/{label} missing expected capture BMP ticks: {missing_ticks} in {out_dir}")
    return text, log_path


def parse_perf(text: str) -> dict:
    lines = text.splitlines()
    meta_line = next((l for l in lines if "app exited cleanly:" in l), None)
    if meta_line is None:
        raise ValueError("Missing 'app exited cleanly:' summary line in perf log.")
    info = dict(re.findall(r"(\w+)=([^\s\]]+)", meta_line))
    adapter = re.search(r"adapter=\[([^\]]+)\]", meta_line)
    field_line = next((s for s in lines if s.startswith("[FIELDS] ")), None)
    if field_line is None:
        raise ValueError("Missing '[FIELDS] ' header line in perf log.")
    keys = field_line.split()[1].split(",")
    rows = []
    for s in lines:
        if s.startswith("[FRAME] "):
            vals = next(csv.reader([s[8:]]))
            if len(vals) != len(keys):
                raise ValueError(f"Malformed [FRAME] row length {len(vals)} != {len(keys)}")
            rows.append({k: vals[i] for i, k in enumerate(keys)})
    if not rows:
        raise ValueError("Perf log contains zero [FRAME] rows.")
    samples = rows[60:] if len(rows) > 80 else rows

    def q(xs, p):
        xs = sorted(xs)
        idx = p * (len(xs) - 1)
        a = int(idx)
        return xs[a] + (xs[min(len(xs) - 1, a + 1)] - xs[a]) * (idx - a)

    intervals = [float(r["interval"]) for r in samples]
    return {
        "adapter": adapter.group(1) if adapter else "unknown",
        "drawable": info.get("drawable"),
        "frames": len(rows),
        "sample_frames": len(samples),
        "interval_ms": {
            "mean": round(mean(intervals), 3),
            "p50": round(q(intervals, 0.50), 3),
            "p95": round(q(intervals, 0.95), 3),
            "p99": round(q(intervals, 0.99), 3),
            "max": round(max(intervals), 3),
        },
        "main_draws": round(mean(float(r["main_draws"]) for r in samples), 2),
        "main_tris": round(mean(float(r["main_tris"]) for r in samples), 1),
        "shadow_draws": round(mean(float(r["shadow_draws"]) for r in samples), 2),
        "shadow_tris": round(mean(float(r["shadow_tris"]) for r in samples), 1),
        "sign_draws": round(mean(float(r["sign_draws"]) for r in samples), 2),
        "sign_tris": round(mean(float(r["sign_tris"]) for r in samples), 1),
        "ws": info.get("ws"),
        "peak": info.get("peak"),
        "priv": info.get("priv"),
    }


def _parse_kv_payload(payload: str, tag: str, allowed_keys: frozenset[str] | None = None) -> tuple[dict[str, str], str | None]:
    fields: dict[str, str] = {}
    tokens = payload.split()
    if not tokens:
        return {}, f"Empty {tag} payload."
    for tok in tokens:
        if "=" not in tok:
            return {}, f"Malformed {tag} token (missing '='): {tok!r}"
        key, val = tok.split("=", 1)
        if not key:
            return {}, f"Malformed {tag} token (empty key): {tok!r}"
        if key in fields:
            return {}, f"Duplicate {tag} key: {key!r}"
        if not val:
            return {}, f"Missing value for {tag} key {key!r}"
        if allowed_keys is not None and key not in allowed_keys:
            return {}, f"Unexpected {tag} key: {key!r}"
        fields[key] = val
    return fields, None


def parse_gpu_frame(text: str, log_path: Path | str) -> dict:
    """Strictly parse `[STATS]` + `[GPU-FRAME]` single-run fence timing reference.

    Separates `run_count` (always 1 run) from `sample_count` (frames averaged
    in `[STATS] samples=...`). Rejects prefix pollution, duplicate/empty keys,
    unknown keys, missing values, and non-finite/negative numbers.
    """
    log_str = str(log_path)

    def fail(msg: str) -> dict:
        return {
            "status": "FAILED",
            "single_run_reference": True,
            "unit": "ms",
            "run_count": 0,
            "sample_count": 0,
            "log_path": log_str,
            "error": msg,
        }

    gpu_lines = []
    stats_lines = []
    for line in text.splitlines():
        mg = GPU_FRAME_LINE_RE.match(line)
        if mg:
            gpu_lines.append(mg.group(1))
        ms = STATS_LINE_RE.match(line)
        if ms:
            stats_lines.append(ms.group(1))

    if len(gpu_lines) != 1:
        return fail(f"Expected exactly 1 '[GPU-FRAME] ...' line, found {len(gpu_lines)}.")
    if len(stats_lines) != 1:
        return fail(f"Expected exactly 1 '[STATS] ...' line, found {len(stats_lines)}.")

    gpu_fields, g_err = _parse_kv_payload(gpu_lines[0], "[GPU-FRAME]", GPU_ALLOWED_KEYS)
    if g_err:
        return fail(g_err)
    stats_fields, s_err = _parse_kv_payload(stats_lines[0], "[STATS]", None)
    if s_err:
        return fail(s_err)

    for req in ("singleFenceGpu", "swapWait"):
        if req not in gpu_fields:
            return fail(f"Missing required [GPU-FRAME] field '{req}' in: {gpu_lines[0]}")

    parsed_gpu: dict[str, float] = {}
    for key, raw_val in gpu_fields.items():
        m_num = MS_NUM_RE.match(raw_val)
        if not m_num:
            return fail(f"Malformed [GPU-FRAME] value for '{key}': {raw_val!r}")
        num = float(m_num.group(1))
        if not math.isfinite(num) or num < 0.0:
            return fail(f"Invalid non-finite or negative [GPU-FRAME] value for '{key}': {raw_val!r}")
        parsed_gpu[key] = num

    raw_samples = stats_fields.get("samples")
    if raw_samples is None or not INT_RE.match(raw_samples):
        return fail(f"Missing or malformed [STATS] 'samples' field: {raw_samples!r}")
    sample_count = int(raw_samples)
    if sample_count < 1:
        return fail(f"Invalid [STATS] 'samples' count (<1): {sample_count}")

    if "swapWait" in stats_fields:
        m_sw = MS_NUM_RE.match(stats_fields["swapWait"])
        if not m_sw or not math.isfinite(float(m_sw.group(1))) or float(m_sw.group(1)) < 0.0:
            return fail(f"Malformed [STATS] 'swapWait' value: {stats_fields['swapWait']!r}")

    out = {
        "status": "PASSED",
        "single_run_reference": True,
        "unit": "ms",
        "run_count": 1,
        "sample_count": sample_count,
        "log_path": log_str,
        "single_fence_gpu_ms": parsed_gpu["singleFenceGpu"],
        "swap_wait_ms": parsed_gpu["swapWait"],
    }
    if "fenceOverhead" in parsed_gpu:
        out["fence_overhead_ms"] = parsed_gpu["fenceOverhead"]
    return out


def make_comparison_png(before_bmp: Path, after_bmp: Path, dst: Path, title: str):
    make_side_by_side_png(before_bmp, after_bmp, dst, "BEFORE", "AFTER ", title)


def _load_motion_rows(path: Path, label: str) -> tuple[list[dict], list[str]]:
    errors: list[str] = []
    if not path.is_file():
        return [], [f"{label}: motion file missing: {path}"]
    text = path.read_text(encoding="utf8")
    raw_lines = [l for l in text.splitlines() if l.strip()]
    if not raw_lines:
        return [], [f"{label}: motion file is empty: {path}"]
    rows = []
    for idx, line in enumerate(raw_lines):
        try:
            row = json.loads(line)
        except json.JSONDecodeError as exc:
            return [], [f"{label}: invalid JSON at line {idx + 1}: {exc}"]
        tick = row.get("tick")
        pos = row.get("position")
        spd = row.get("speed")
        if not isinstance(tick, (int, float)) or isinstance(tick, bool) or not math.isfinite(tick) or int(tick) != tick:
            errors.append(f"{label}: invalid tick at row {idx}: {tick!r}")
            continue
        if not isinstance(pos, list) or len(pos) != 3 or not all(isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) for v in pos):
            errors.append(f"{label}: invalid position at tick {tick}: {pos!r}")
            continue
        if not isinstance(spd, (int, float)) or isinstance(spd, bool) or not math.isfinite(spd):
            errors.append(f"{label}: invalid speed at tick {tick}: {spd!r}")
            continue
        rows.append({"tick": int(tick), "position": [float(v) for v in pos], "speed": float(spd)})
    if not rows:
        errors.append(f"{label}: no valid motion rows parsed from {path}")
    return rows, errors


def compare_motion(
    before_motion: Path,
    after_motion: Path,
    expected_end_tick: int = 454,
    expected_end_xz: tuple[float, float] = (-816.393, 109.50),
    expected_end_speed: float = 7.15,
    pos_tol: float = 0.15,
    speed_tol: float = 0.05,
    tick_step: int = 2,
    first_tick: int = 2,
) -> dict:
    rb, errs_b = _load_motion_rows(before_motion, "before")
    ra, errs_a = _load_motion_rows(after_motion, "after")
    errors = errs_b + errs_a

    def check_seq(rows: list[dict], label: str):
        if not rows:
            return
        if rows[0]["tick"] != first_tick:
            errors.append(f"{label}: first tick {rows[0]['tick']} != expected {first_tick}")
        for i in range(1, len(rows)):
            delta = rows[i]["tick"] - rows[i - 1]["tick"]
            if delta != tick_step:
                errors.append(f"{label}: non-continuous tick gap {rows[i - 1]['tick']} -> {rows[i]['tick']} (expected step {tick_step})")
                break
        if rows[-1]["tick"] != expected_end_tick:
            errors.append(f"{label}: final tick {rows[-1]['tick']} != expected {expected_end_tick} (early exit or truncation)")
        ex, ez = expected_end_xz
        end_pos = rows[-1]["position"]
        end_spd = rows[-1]["speed"]
        if abs(end_pos[0] - ex) > pos_tol or abs(end_pos[2] - ez) > pos_tol:
            errors.append(f"{label}: final XZ ({end_pos[0]:.4f}, {end_pos[2]:.4f}) deviated from expected ({ex:.4f}, {ez:.4f}) beyond tol={pos_tol}")
        if abs(end_spd - expected_end_speed) > speed_tol:
            errors.append(f"{label}: final speed {end_spd:.4f} deviated from expected {expected_end_speed:.4f} beyond tol={speed_tol}")

    check_seq(rb, "before")
    check_seq(ra, "after")

    max_pos_err = None
    max_spd_err = None
    if rb and ra:
        if len(rb) != len(ra):
            errors.append(f"Motion row count mismatch: before={len(rb)} vs after={len(ra)}")
        else:
            mp = ms = 0.0
            for a, b in zip(ra, rb):
                if a["tick"] != b["tick"]:
                    errors.append(f"Tick mismatch: before={b['tick']} vs after={a['tick']}")
                    break
                pe = math.sqrt(sum((a["position"][k] - b["position"][k]) ** 2 for k in range(3)))
                se = abs(a["speed"] - b["speed"])
                mp = max(mp, pe)
                ms = max(ms, se)
            max_pos_err = mp
            max_spd_err = ms
            if mp >= 1e-6:
                errors.append(f"max_pos_err {mp:.8f} >= 1e-6")
            if ms >= 1e-6:
                errors.append(f"max_speed_err {ms:.8f} >= 1e-6")

    ok = len(errors) == 0
    return {
        "status": "PASSED" if ok else "FAILED",
        "errors": errors,
        "rows_before": len(rb),
        "rows_after": len(ra),
        "first_tick_before": rb[0]["tick"] if rb else None,
        "first_tick_after": ra[0]["tick"] if ra else None,
        "end_tick_before": rb[-1]["tick"] if rb else None,
        "end_tick_after": ra[-1]["tick"] if ra else None,
        "before_end_pos": [round(v, 4) for v in rb[-1]["position"]] if rb else None,
        "after_end_pos": [round(v, 4) for v in ra[-1]["position"]] if ra else None,
        "before_end_speed": round(rb[-1]["speed"], 4) if rb else None,
        "after_end_speed": round(ra[-1]["speed"], 4) if ra else None,
        "expected_end_tick": expected_end_tick,
        "expected_end_xz": list(expected_end_xz),
        "expected_end_speed": expected_end_speed,
        "max_pos_err": max_pos_err,
        "max_speed_err": max_spd_err,
        "exact_match": ok,
    }


def summarize_abbaab(runs: dict[str, list[dict]]) -> dict:
    def med(vs):
        return round(median(vs), 3)

    summary = {}
    for side in ("before", "after"):
        rs = runs[side]
        summary[side] = {
            "runs": rs,
            "median": {
                "main_draws": med([r["main_draws"] for r in rs]),
                "main_tris": med([r["main_tris"] for r in rs]),
                "shadow_draws": med([r["shadow_draws"] for r in rs]),
                "shadow_tris": med([r["shadow_tris"] for r in rs]),
                "interval_p50_ms": med([r["interval_ms"]["p50"] for r in rs]),
                "interval_p95_ms": med([r["interval_ms"]["p95"] for r in rs]),
                "interval_p99_ms": med([r["interval_ms"]["p99"] for r in rs]),
                "interval_mean_ms": med([r["interval_ms"]["mean"] for r in rs]),
            },
        }
    return summary


def cli_parse_gpu_logs(paths: list[Path]) -> int:
    results = []
    failed = False
    for p in paths:
        if not p.is_file():
            entry = {
                "status": "FAILED",
                "single_run_reference": True,
                "unit": "ms",
                "run_count": 0,
                "sample_count": 0,
                "log_path": str(p),
                "error": f"Log file not found: {p}",
            }
        else:
            entry = parse_gpu_frame(p.read_text(encoding="utf8", errors="replace"), p)
        results.append(entry)
        if entry["status"] != "PASSED":
            failed = True
    print(json.dumps({"failed": failed, "results": results}, indent=2, ensure_ascii=False))
    return 1 if failed else 0


def run_pipeline(args) -> tuple[int, dict | None]:
    build_dir, build_hashes, b_err = validate_build_dir(args.build_dir)
    if b_err or build_dir is None:
        print(f"[FAIL] {b_err}", file=sys.stderr)
        return 1, None

    if not EXE.is_file():
        print(f"[FAIL] Missing client executable: {EXE}", file=sys.stderr)
        return 1, None

    out_root, o_err = validate_out_dir(args.out_dir, build_dir)
    if o_err or out_root is None:
        print(f"[FAIL] {o_err}", file=sys.stderr)
        return 1, None

    print(f"[OUT_DIR] {out_root}", flush=True)

    before_dir = build_dir / "before"
    after_dir = build_dir / "after"
    cmp_dir = out_root / "compare"
    inputs_dir = out_root / "inputs"
    cmp_dir.mkdir(parents=True, exist_ok=False)
    inputs_dir.mkdir(parents=True, exist_ok=False)

    lawn_454 = inputs_dir / "lawn_454.jsonl"
    night_984 = inputs_dir / "night_984.jsonl"
    return_1854 = inputs_dir / "return_1854.jsonl"
    cruise_990 = inputs_dir / "cruise_990.jsonl"
    stop_50 = inputs_dir / "stop_50.jsonl"
    sprint_1090 = inputs_dir / "sprint_1090.jsonl"
    write_controls(lawn_454, 454, "gas_full")
    write_controls(night_984, 984, "gas_full")
    write_controls(return_1854, 1854, "gas_full")
    write_controls(cruise_990, 990, "cruise")
    write_controls(stop_50, 50, "stop")
    write_controls(sprint_1090, 1090, "sprint")

    client_sha = sha256(EXE)
    results: dict = {
        "out_dir": str(out_root),
        "build_dir": str(build_dir),
        "client_path": str(EXE),
        "client_sha256": client_sha,
        "build_hashes": build_hashes,
        "traffic_mode": "off (enforced via --trace-camera)",
        "phase_status": {
            "lawn_regression": "NOT_RUN",
            "captures": "NOT_RUN",
            "perf_abbaab_frame_interval": "NOT_RUN",
            "perf_gpu_frame_reference": "NOT_RUN",
        },
    }
    failed = False

    # Phase 1: Lawn passability regression (independent status)
    if not args.skip_captures:
        try:
            lawn_ticks = [60, 180, 240, 330, 450]
            for variant in ("before", "after"):
                run_client("lawn", variant, out_root / variant / "lawn", before_dir, after_dir,
                           "-835,109.5,0", lawn_454, 454, lawn_ticks)
            lawn_cmp = compare_motion(
                out_root / "before/lawn/motion.jsonl",
                out_root / "after/lawn/motion.jsonl",
                expected_end_tick=454,
                expected_end_xz=(-816.393, 109.50),
                expected_end_speed=7.15,
            )
            results["lawn_regression"] = lawn_cmp
            results["phase_status"]["lawn_regression"] = lawn_cmp["status"]
            print("[LAWN]", json.dumps(lawn_cmp, ensure_ascii=False), flush=True)
            if lawn_cmp["status"] != "PASSED":
                failed = True
            else:
                for bmp_b in sorted((out_root / "before/lawn").glob("frame-*.bmp")):
                    bmp_a = out_root / "after/lawn" / bmp_b.name
                    if not bmp_a.is_file():
                        raise RuntimeError(f"Missing paired lawn frame: {bmp_a}")
                    make_comparison_png(bmp_b, bmp_a, cmp_dir / f"lawn_{bmp_b.stem}.png", f"lawn {bmp_b.stem}")
        except Exception as exc:
            print(f"[FAIL] Lawn phase error: {exc}", file=sys.stderr)
            results["phase_status"]["lawn_regression"] = "FAILED"
            results["lawn_error"] = str(exc)
            failed = True

    # Phase 2: Visual captures (runs only if lawn passed; never overwrites lawn_regression)
    if not args.skip_captures and results["phase_status"]["lawn_regression"] == "PASSED":
        try:
            capture_specs = [
                ("night", "-862,77.3,0.202", night_984, 984, [360, 560, 760, 980], "clear", "21:00", None),
                ("return", "-700,106.3,3.303", return_1854, 1854, [550, 780, 1000, 1340, 1600, 1850], "clear", "12:00", None),
                ("approach", "-862,77.3,0.202", cruise_990, 990, [120, 360, 560, 760, 980], "clear", "12:00", "day"),
                ("closeup_canteen", "-774.5,86.0,-1.73", stop_50, 50, [40], "clear", "12:00", "day"),
                ("closeup_station", "-813.0,91.5,0.72", stop_50, 50, [40], "clear", "12:00", "day"),
                ("closeup_service", "-754.0,99.5,1.35", stop_50, 50, [40], "clear", "12:00", "day"),
                ("closeup_dorm", "-856.0,75.5,-2.55", stop_50, 50, [40], "clear", "12:00", "day"),
                ("boxue_avenue", "-655.0,30.8,0.22", sprint_1090, 900, [240, 540], "clear", "12:00", "day"),
            ]
            for name, start, inp, end_t, ticks, sky, time_s, weather in capture_specs:
                for variant in ("before", "after"):
                    run_client(name, variant, out_root / variant / name, before_dir, after_dir,
                               start, inp, end_t, ticks, sky=sky, time_str=time_s, weather=weather)
                for bmp_b in sorted((out_root / "before" / name).glob("frame-*.bmp")):
                    bmp_a = out_root / "after" / name / bmp_b.name
                    if not bmp_a.is_file():
                        raise RuntimeError(f"Missing paired frame for {name}: {bmp_a}")
                    make_comparison_png(bmp_b, bmp_a, cmp_dir / f"{name}_{bmp_b.stem}.png", f"{name} {bmp_b.stem}")
            results["phase_status"]["captures"] = "PASSED"
        except Exception as exc:
            print(f"[FAIL] Capture phase error: {exc}", file=sys.stderr)
            results["phase_status"]["captures"] = "FAILED"
            results["captures_error"] = str(exc)
            failed = True

    perf_benchmarks = [
        ("perf_zhiyuan", "-865,76.7,0.202", sprint_1090, 1090),
        ("perf_boxue", "-655,30.8,0.22", sprint_1090, 1090),
    ]

    # Phase 3: ABBAAB frame-interval benchmarks (independent status)
    if not args.skip_perf:
        try:
            order = ["before", "after", "after", "before", "before", "after"]
            perf_out = {}
            for bench_name, start, inp, end_t in perf_benchmarks:
                runs = {"before": [], "after": []}
                for i, variant in enumerate(order):
                    txt, log_path = run_client(f"{bench_name}-{i}-{variant}", variant,
                                               out_root / f"{bench_name}-{i}-{variant}", before_dir, after_dir,
                                               start, inp, end_t, None, sky="clear", time_str="12:00", perf=True)
                    entry = parse_perf(txt)
                    entry["log_path"] = str(log_path)
                    runs[variant].append(entry)
                perf_out[bench_name] = summarize_abbaab(runs)
                print(f"\n=== {bench_name} ABBAAB MEDIAN (frame interval only, traffic=0 via --trace-camera) ===")
                for side in ("before", "after"):
                    print(f"  {side:6s}:", perf_out[bench_name][side]["median"])
            results["perf_abbaab_frame_interval"] = perf_out
            results["phase_status"]["perf_abbaab_frame_interval"] = "PASSED"
        except Exception as exc:
            print(f"[FAIL] ABBAAB perf phase error: {exc}", file=sys.stderr)
            results["phase_status"]["perf_abbaab_frame_interval"] = "FAILED"
            results["perf_abbaab_error"] = str(exc)
            failed = True

    # Phase 4: Separate GPU-frame single-run reference (runs only if ABBAAB passed; never overwrites ABBAAB)
    if not args.skip_perf and results["phase_status"]["perf_abbaab_frame_interval"] == "PASSED":
        try:
            gpu_out = {}
            gpu_failed = False
            for bench_name, start, inp, end_t in perf_benchmarks:
                gpu_out[bench_name] = {}
                for variant in ("before", "after"):
                    txt, log_path = run_client(f"gpu_{bench_name}-{variant}", variant,
                                               out_root / f"gpu_{bench_name}-{variant}", before_dir, after_dir,
                                               start, inp, end_t, None, sky="clear", time_str="12:00",
                                               perf=True, profile_gpu="frame")
                    g = parse_gpu_frame(txt, log_path)
                    gpu_out[bench_name][variant] = g
                    if g["status"] != "PASSED":
                        print(f"[FAIL] GPU-FRAME parse failed for {bench_name}/{variant}: {g['error']}", file=sys.stderr)
                        gpu_failed = True
            results["perf_gpu_frame_reference"] = gpu_out
            results["phase_status"]["perf_gpu_frame_reference"] = "FAILED" if gpu_failed else "PASSED"
            if gpu_failed:
                failed = True
        except Exception as exc:
            print(f"[FAIL] GPU-FRAME phase error: {exc}", file=sys.stderr)
            results["phase_status"]["perf_gpu_frame_reference"] = "FAILED"
            results["perf_gpu_error"] = str(exc)
            failed = True

    results["failed"] = failed
    (out_root / "results.json").write_text(json.dumps(results, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
    return (1 if failed else 0), results


def main():
    ap = argparse.ArgumentParser(description="Safe real-client comparison & ABBAAB benchmark for WHUT.")
    ap.add_argument("--build-dir", type=Path, default=None, help="Read-only isolated build directory containing before/ and after/.")
    ap.add_argument("--out-dir", type=Path, default=None, help="Optional explicit EMPTY non-link output directory. Omit to create a unique directory.")
    ap.add_argument("--skip-perf", action="store_true")
    ap.add_argument("--skip-captures", action="store_true")
    ap.add_argument("--parse-gpu-logs", nargs="+", type=Path, default=None,
                    help="Read-only mode: parse [STATS] + [GPU-FRAME] lines from the given log files and exit.")
    args = ap.parse_args()

    if args.parse_gpu_logs is not None:
        return cli_parse_gpu_logs(args.parse_gpu_logs)

    rc, _ = run_pipeline(args)
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
