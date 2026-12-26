#!/usr/bin/env python3
"""Build, validate, visually compare, and benchmark the isolated WHUT
Zhiyuan shadow optimization candidate (`V6_candidate`) against
`V5_current_after` and `V0_official`.

Workspace `tools/map-kit/` remains 100% READ-ONLY; `candidate.patch` is
generated and applied exclusively inside `TemporaryDirectory`.
"""
from __future__ import annotations

import json
import os
import shutil
import statistics
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[3]
PREVIEW_ROOT = ROOT / "build/whut-art-preview"
BAKER = ROOT / "build/forzero_bake.exe"
PROBE = ROOT / "build/forzero_asset_probe.exe"
ROADSIDE_CHECK = ROOT / "build/forzero_roadside_check.exe"
EXE = ROOT / "build/FORZERO 2.exe"

STUDY_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(STUDY_DIR))
sys.path.insert(0, str(ROOT / "tools/whut-art-lab"))
import make_candidate_patch as mcp  # noqa: E402
import run_ablation as ab  # noqa: E402
import capture_compare as cc  # noqa: E402
from image_compare import make_side_by_side_png  # noqa: E402
from shadow_common import (  # noqa: E402
    create_study_out_dir,
    execute_client_run,
    parse_perf_split as _parse_perf_split,
)


def build_candidate(out_dir: Path, patched_src: str) -> dict:
    print("\n[BUILD] V6_candidate (clean staged + patched whut-zhiyuan.js)", flush=True)
    v_dir = out_dir / "variants/V6_candidate"
    logs_dir = out_dir / "logs/V6_candidate"
    v_dir.mkdir(parents=True, exist_ok=False)
    logs_dir.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if k.upper() not in {"NODE_OPTIONS", "NODE_PATH"}}
    node_exe = shutil.which("node")
    assert node_exe
    checks = []

    with TemporaryDirectory(prefix="shd-cand-") as tmp:
        staged = Path(tmp)
        ab.stage_clean_base(staged)
        # Apply candidate optimization ONLY inside temp copy
        (staged / "tools/map-kit/src/world/assets/whut-zhiyuan.js").write_text(patched_src, encoding="utf8")

        def step(label, cmd, cwd=staged):
            lp = logs_dir / f"{label}.log"
            res = subprocess.run(cmd, cwd=cwd, stdout=lp.open("wb"), stderr=subprocess.STDOUT, env=env)
            txt = lp.read_text(encoding="utf8", errors="replace")
            ok = res.returncode == 0
            checks.append({"name": label, "status": "PASSED" if ok else "FAILED", "returncode": res.returncode, "log": str(lp)})
            if not ok:
                print(f"[FAIL] {label}:\n{txt[-1500:]}", file=sys.stderr)
                raise RuntimeError(f"V6_candidate/{label} failed")
            return txt

        exp_log = step("export-whut", [node_exe, "tools/export-maps.mjs", "--map=whut", "--defer-bake"])
        print(exp_log.strip(), flush=True)
        step("export-signs", [node_exe, "tools/roadside/export.mjs", "--defer-bake"])
        bake_log = step("bake-whut", [str(BAKER), "--map=whut"])
        print(bake_log.strip(), flush=True)
        step("bake-check", [str(BAKER), "--map=whut", "--check"])
        step("asset-probe-whut", [str(PROBE), "whut"])
        step("roadside-check", [str(ROADSIDE_CHECK), str(staged / "assets/maps")], cwd=ROOT)
        step("verify-map-registration", [node_exe, "tools/map-kit/scripts/verify-map-registration.mjs"])
        step("verify-maps", [node_exe, "tools/map-kit/scripts/verify-maps.mjs"])
        step("verify-map-assets-perf", [node_exe, "tools/map-kit/scripts/verify-map-assets-perf.mjs"])
        step("verify-geometry", [node_exe, "tools/map-kit/lab/verify-geometry.mjs"])
        step("other-7-maps-check", [node_exe, "tools/export-maps.mjs", "--map=tai-tam-tuk,bloomsbury,yuehai,shunde,shunde2,gdut,zzu", "--check-map", "--defer-bake"])

        for name in ab.REQUIRED_FILES:
            src = staged / "assets/maps/whut" / name
            assert src.is_file() and src.stat().st_size > 0, f"missing {name}"
            shutil.copyfile(src, v_dir / name)

    submeshes = ab.parse_fzmesh_submeshes(v_dir / "scene.fzmesh")
    protos = ab.parse_fzpr_protos(v_dir / "props.fzpr")
    hashes = {n: ab.sha256(v_dir / n) for n in ab.REQUIRED_FILES}
    off_w = ab.sha256(ROOT / "assets/maps/whut/world.fzwq")
    off_s = ab.sha256(ROOT / "assets/maps/whut/signs.fzsg")
    w_ok = hashes["world.fzwq"] == off_w
    s_ok = hashes["signs.fzsg"] == off_s
    checks.append({"name": "world-fzwq-byte-identical", "status": "PASSED" if w_ok else "FAILED"})
    checks.append({"name": "signs-fzsg-byte-identical", "status": "PASSED" if s_ok else "FAILED"})

    # 5B trunk audit
    sys.path.insert(0, str(ROOT / "tools/whut-art-lab"))
    import build_preview as bp  # noqa: E402
    audit_5b = bp.audit_whut_5b(v_dir / "world.fzwq", v_dir / "props.fzpr")
    checks.append({"name": "whut-5b-trunk-audit", **audit_5b})
    assert w_ok and s_ok and audit_5b["status"] == "PASSED"

    # Extract cw / backCull audit lines from export-whut.log
    scenery_line = next((l.strip() for l in exp_log.splitlines() if l.strip().startswith("scenery ")), "")
    masonry_line = next((l.strip() for l in exp_log.splitlines() if l.strip().startswith("masonry ")), "")
    print(f"  [WINDING] {masonry_line}", flush=True)
    print(f"  [WINDING] {scenery_line}", flush=True)
    assert "backCull=true" in scenery_line and "cw=     0" in scenery_line, f"scenery winding broken: {scenery_line}"

    return {
        "variant": "V6_candidate",
        "dir": str(v_dir),
        "hashes": hashes,
        "sizes": {n: (v_dir / n).stat().st_size for n in ab.REQUIRED_FILES},
        "submeshes": submeshes,
        "protos": protos,
        "static_shadow_tris": sum(s["tris"] for s in submeshes.values() if s["casts_shadow"]),
        "winding": {"masonry": masonry_line, "scenery": scenery_line},
        "audit_5b": audit_5b,
        "checks": checks,
    }


def make_pair_png(left_bmp: Path, right_bmp: Path, dst: Path, left_lbl: str, right_lbl: str, title: str):
    make_side_by_side_png(left_bmp, right_bmp, dst, left_lbl, right_lbl, title)


def run_client_capture(label: str, variant_name: str, v_dir: Path, run_dir: Path, start: str,
                       inp: Path, exit_ticks: int, capture_ticks: list[int] | None,
                       sky="clear", time_str="12:00", weather=None, perf=False, profile_gpu="off"):
    txt, lp, overlap = execute_client_run(
        EXE, ROOT, v_dir, run_dir, start, inp, exit_ticks, capture_ticks,
        sky=sky, time_str=time_str, weather=weather, perf=perf, profile_gpu=profile_gpu,
        log_banner=f"[RUN] {variant_name}/{label}",
        error_prefix=f"{variant_name}/{label} failed",
        check_overlap_fn=ab.external_client_running,
    )
    return txt, lp, bool(overlap)


def parse_perf_split(text: str, log_path: Path) -> dict:
    return _parse_perf_split(text, log_path, include_minmax=False, allow_empty_update=False)


def main():
    out_dir = create_study_out_dir(PREVIEW_ROOT, "shadow-candidate")
    print(f"[OUT_DIR] {out_dir}", flush=True)

    # 1. Generate reversible patch (workspace tools/map-kit/ stays untouched)
    patch_path = out_dir / "candidate.patch"
    patched_src = mcp.emit_patch(patch_path)
    print(f"[PATCH] {patch_path} ({patch_path.stat().st_size} B)", flush=True)

    # 2. Build V0_official, V5_current_after, V6_candidate cleanly in isolation
    head_bytes = {rel: ab.git_show(rel) for rel in ab.MODIFIED_FILES}
    builds = {
        "V0_official": ab.build_variant("V0_official", out_dir, head_bytes),
        "V5_current_after": ab.build_variant("V5_current_after", out_dir, head_bytes),
        "V6_candidate": build_candidate(out_dir, patched_src),
    }
    v0_dir = Path(builds["V0_official"]["dir"])
    v5_dir = Path(builds["V5_current_after"]["dir"])
    v6_dir = Path(builds["V6_candidate"]["dir"])

    print("\n=== STATIC SUBMESH COMPARISON (V0 / V5 / V6) ===")
    for k in ("terrain", "road", "pavement", "masonry", "scenery", "foliage", "water", "rain_puddles", "ridgelines"):
        t0 = builds["V0_official"]["submeshes"][k]["tris"]
        t5 = builds["V5_current_after"]["submeshes"][k]["tris"]
        t6 = builds["V6_candidate"]["submeshes"][k]["tris"]
        if t0 != t5 or t5 != t6:
            print(f"  {k:12s}: V0={t0:6d}  V5={t5:6d} ({t5-t0:+6d})  V6={t6:6d} ({t6-t0:+6d}, vs V5: {t6-t5:+6d})")

    # 3. Deterministic inputs
    inp_dir = out_dir / "inputs"
    inp_dir.mkdir()
    lawn_454 = inp_dir / "lawn_454.jsonl"
    night_984 = inp_dir / "night_984.jsonl"
    return_1854 = inp_dir / "return_1854.jsonl"
    cruise_990 = inp_dir / "cruise_990.jsonl"
    stop_50 = inp_dir / "stop_50.jsonl"
    sprint_1090 = inp_dir / "sprint_1090.jsonl"
    cc.write_controls(lawn_454, 454, "gas_full")
    cc.write_controls(night_984, 984, "gas_full")
    cc.write_controls(return_1854, 1854, "gas_full")
    cc.write_controls(cruise_990, 990, "cruise")
    cc.write_controls(stop_50, 50, "stop")
    cc.write_controls(sprint_1090, 1090, "sprint")

    client_sha = ab.sha256(EXE)
    any_overlap = False

    # 4. Lawn passability regression on V0, V5, V6
    for vn, vd in (("V0_official", v0_dir), ("V5_current_after", v5_dir), ("V6_candidate", v6_dir)):
        _, _, ov = run_client_capture("lawn", vn, vd, out_dir / "captures" / vn / "lawn", "-835,109.5,0", lawn_454, 454, [240])
        any_overlap |= ov
    lawn_v5_v6 = cc.compare_motion(out_dir / "captures/V5_current_after/lawn/motion.jsonl", out_dir / "captures/V6_candidate/lawn/motion.jsonl")
    lawn_v0_v6 = cc.compare_motion(out_dir / "captures/V0_official/lawn/motion.jsonl", out_dir / "captures/V6_candidate/lawn/motion.jsonl")
    print("[LAWN] V5 vs V6:", lawn_v5_v6["status"], "err=", lawn_v5_v6["max_pos_err"])
    print("[LAWN] V0 vs V6:", lawn_v0_v6["status"], "err=", lawn_v0_v6["max_pos_err"])
    assert lawn_v5_v6["status"] == "PASSED" and lawn_v0_v6["status"] == "PASSED"

    # 5. Visual comparisons (V5 vs V6 across all key scenes + V0 vs V6 on key scenes)
    cmp_dir = out_dir / "compare"
    specs = [
        ("approach", "-862,77.3,0.202", cruise_990, 990, [560, 760], "clear", "12:00", "day"),
        ("night", "-862,77.3,0.202", night_984, 984, [560, 760], "clear", "21:00", None),
        ("return", "-700,106.3,3.303", return_1854, 1854, [1000], "clear", "12:00", None),
        ("closeup_canteen", "-774.5,86.0,-1.73", stop_50, 50, [40], "clear", "12:00", "day"),
        ("closeup_station", "-813.0,91.5,0.72", stop_50, 50, [40], "clear", "12:00", "day"),
        ("closeup_service", "-754.0,99.5,1.35", stop_50, 50, [40], "clear", "12:00", "day"),
        ("closeup_dorm", "-856.0,75.5,-2.55", stop_50, 50, [40], "clear", "12:00", "day"),
        ("boxue_avenue", "-655.0,30.8,0.22", sprint_1090, 900, [240], "clear", "12:00", "day"),
    ]
    for name, start, inp, end_t, ticks, sky, ts, weather in specs:
        for vn, vd in (("V5_current_after", v5_dir), ("V6_candidate", v6_dir)):
            _, _, ov = run_client_capture(name, vn, vd, out_dir / "captures" / vn / name, start, inp, end_t, ticks, sky=sky, time_str=ts, weather=weather)
            any_overlap |= ov
        for bmp5 in sorted((out_dir / "captures/V5_current_after" / name).glob("frame-*.bmp")):
            bmp6 = out_dir / "captures/V6_candidate" / name / bmp5.name
            make_pair_png(bmp5, bmp6, cmp_dir / f"v5_vs_v6_{name}_{bmp5.stem}.png", "V5 (CURRENT)", "V6 (CANDIDATE)", f"{name} {bmp5.stem}")

    # Also capture V0 vs V6 for approach + canteen + service
    for name, start, inp, end_t, ticks in [
        ("approach", "-862,77.3,0.202", cruise_990, 990, [560]),
        ("closeup_canteen", "-774.5,86.0,-1.73", stop_50, 50, [40]),
        ("closeup_service", "-754.0,99.5,1.35", stop_50, 50, [40]),
    ]:
        _, _, ov = run_client_capture(name, "V0_official", v0_dir, out_dir / "captures/V0_official" / name, start, inp, end_t, ticks, weather="day")
        any_overlap |= ov
        for bmp0 in sorted((out_dir / "captures/V0_official" / name).glob("frame-*.bmp")):
            bmp6 = out_dir / "captures/V6_candidate" / name / bmp0.name
            make_pair_png(bmp0, bmp6, cmp_dir / f"v0_vs_v6_{name}_{bmp0.stem}.png", "V0 (OFFICIAL)", "V6 (CANDIDATE)", f"{name} {bmp0.stem}")

    # 6. Serial ABBAAB benchmark (V5 vs V6) + 1 V0 reference + single-run [GPU-FRAME]
    order = ["V5_current_after", "V6_candidate", "V6_candidate", "V5_current_after", "V5_current_after", "V6_candidate"]
    vmap = {"V0_official": v0_dir, "V5_current_after": v5_dir, "V6_candidate": v6_dir}
    perf_results: dict = {}
    gpu_results: dict = {}
    for scene, start in [("perf_zhiyuan", "-865,76.7,0.202"), ("perf_boxue", "-655,30.8,0.22")]:
        txt0, lp0, ov0 = run_client_capture(f"{scene}-V0-ref", "V0_official", v0_dir, out_dir / "perf" / f"{scene}-V0-ref", start, sprint_1090, 1090, None, perf=True)
        any_overlap |= ov0
        v0_parsed = parse_perf_split(txt0, lp0)
        runs = {"V5_current_after": [], "V6_candidate": []}
        for i, vn in enumerate(order):
            txt, lp, ov = run_client_capture(f"{scene}-{i}-{vn}", vn, vmap[vn], out_dir / "perf" / f"{scene}-{i}-{vn}", start, sprint_1090, 1090, None, perf=True)
            any_overlap |= ov
            runs[vn].append(parse_perf_split(txt, lp))
        perf_results[scene] = {"V0_ref": v0_parsed}
        for vn in ("V5_current_after", "V6_candidate"):
            rs = runs[vn]
            perf_results[scene][vn] = {
                "runs": rs,
                "median": {
                    "main_tris": statistics.median(r["overall"]["main_tris"] for r in rs),
                    "shadow_tris": statistics.median(r["overall"]["shadow_tris"] for r in rs),
                    "main_draws": statistics.median(r["overall"]["main_draws"] for r in rs),
                    "shadow_draws": statistics.median(r["overall"]["shadow_draws"] for r in rs),
                    "normal_shadow_tris": statistics.median(r["normal"]["shadow_tris"] for r in rs),
                    "update_shadow_tris": statistics.median(r["update"]["shadow_tris"] for r in rs),
                    "tick_718_shadow_tris": rs[0]["tick_718"]["shadow_tris"],
                    "tick_228_shadow_tris": rs[0]["tick_228"]["shadow_tris"],
                    "interval_p50_ms": round(statistics.median(r["interval_ms"]["p50"] for r in rs), 3),
                    "interval_p95_ms": round(statistics.median(r["interval_ms"]["p95"] for r in rs), 3),
                    "interval_p99_ms": round(statistics.median(r["interval_ms"]["p99"] for r in rs), 3),
                    "interval_mean_ms": round(statistics.median(r["interval_ms"]["mean"] for r in rs), 3),
                    "p50_runs": [r["interval_ms"]["p50"] for r in rs],
                },
            }
        # Separate GPU-FRAME single-run reference (V0, V5, V6)
        gpu_results[scene] = {}
        for vn in ("V0_official", "V5_current_after", "V6_candidate"):
            txt, lp, ov = run_client_capture(f"gpu_{scene}-{vn}", vn, vmap[vn], out_dir / "perf" / f"gpu_{scene}-{vn}", start, sprint_1090, 1090, None, perf=True, profile_gpu="frame")
            any_overlap |= ov
            gpu_results[scene][vn] = cc.parse_gpu_frame(txt, lp)

    report = {
        "out_dir": str(out_dir),
        "patch_path": str(patch_path),
        "client_sha256": client_sha,
        "any_overlap_detected": any_overlap,
        "builds": builds,
        "lawn_regression": {"v5_vs_v6": lawn_v5_v6, "v0_vs_v6": lawn_v0_v6},
        "perf": perf_results,
        "gpu_frame_reference": gpu_results,
    }
    (out_dir / "candidate_report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf8")

    print("\n=== FINAL V0 / V5 / V6 SUMMARY ===")
    for scene in ("perf_zhiyuan", "perf_boxue"):
        p0 = perf_results[scene]["V0_ref"]
        p5 = perf_results[scene]["V5_current_after"]["median"]
        p6 = perf_results[scene]["V6_candidate"]["median"]
        print(f"  [{scene}]")
        print(f"    V0: main={p0['overall']['main_tris']} sh_mean={p0['overall']['shadow_tris']} nrm={p0['normal']['shadow_tris']} upd={p0['update']['shadow_tris']} t718={p0['tick_718']['shadow_tris']} t228={p0['tick_228']['shadow_tris']} p50={p0['interval_ms']['p50']}ms")
        print(f"    V5: main={p5['main_tris']} sh_mean={p5['shadow_tris']} nrm={p5['normal_shadow_tris']} upd={p5['update_shadow_tris']} t718={p5['tick_718_shadow_tris']} t228={p5['tick_228_shadow_tris']} p50={p5['interval_p50_ms']}ms runs={p5['p50_runs']}")
        print(f"    V6: main={p6['main_tris']} sh_mean={p6['shadow_tris']} nrm={p6['normal_shadow_tris']} upd={p6['update_shadow_tris']} t718={p6['tick_718_shadow_tris']} t228={p6['tick_228_shadow_tris']} p50={p6['interval_p50_ms']}ms runs={p6['p50_runs']}")
        d_inc_5 = p5["shadow_tris"] - p0["overall"]["shadow_tris"]
        d_inc_6 = p6["shadow_tris"] - p0["overall"]["shadow_tris"]
        pct_cut = (d_inc_5 - d_inc_6) * 100.0 / max(1e-6, d_inc_5)
        print(f"    shadow_mean delta vs V0: V5={d_inc_5:+.1f} -> V6={d_inc_6:+.1f} (saved {d_inc_5-d_inc_6:.1f} tris/frame, -{pct_cut:.1f}% of overhead!)")
    print(f"\n[DONE] {out_dir / 'candidate_report.json'}")


if __name__ == "__main__":
    raise SystemExit(main())
