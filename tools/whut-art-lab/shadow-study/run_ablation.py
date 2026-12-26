#!/usr/bin/env python3
"""Single-variable shadow & geometry ablation study for WHUT Zhiyuan preview.

Builds 6 strictly isolated variants in TemporaryDirectory (ZERO edits to
`tools/map-kit/`, `src/`, or official assets):
  V0_official          : git HEAD baseline of the 6 modified map-kit files
  V1_zhiyuan_buildings : V0 + emitWhutCanteenFrontage / Service / Dorm ONLY
  V2_stations_only     : V0 + upgraded emitCampusStation (all 4 stations) ONLY
  V3_grounds_only      : V0 + emitWhutZhiyuanGrounds (pavement/tree pits/grass) ONLY
  V4_shared_props_only : V0 + upgraded whut-street.js (rack/shelter/parterre/notice/locker) ONLY
  V5_current_after     : exact current workspace tools/map-kit/ (all 4 groups)

Runs serial client geometry captures on `perf_zhiyuan` and `perf_boxue` using
the exact same `build/FORZERO 2.exe` SHA, records external process overlap,
splits normal vs far-shadow update frames, and verifies additivity.
"""
from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

_STUDY_DIR = str(Path(__file__).resolve().parent)
_LAB_DIR = str(Path(__file__).resolve().parents[1])
if _STUDY_DIR not in sys.path:
    sys.path.insert(0, _STUDY_DIR)
if _LAB_DIR not in sys.path:
    sys.path.insert(0, _LAB_DIR)
from lab_common import sha256  # noqa: E402
from shadow_common import (  # noqa: E402
    create_study_out_dir,
    execute_client_run,
    parse_perf_split,
)

ROOT = Path(__file__).resolve().parents[3]
PREVIEW_ROOT = ROOT / "build/whut-art-preview"
KIT = Path("tools/map-kit")
BAKER = ROOT / "build/forzero_bake.exe"
EXE = ROOT / "build/FORZERO 2.exe"

MODIFIED_FILES = [
    "tools/map-kit/sources.txt",
    "tools/map-kit/src/world/assets/index.js",
    "tools/map-kit/src/world/assets/whut-landmarks.js",
    "tools/map-kit/src/world/assets/whut-street.js",
    "tools/map-kit/src/world/maps/campuses/landmarks.js",
    "tools/map-kit/src/world/maps/campuses/whut-grounds.js",
]
REQUIRED_FILES = ("scene.fzmb", "scene.fzmesh", "world.fzwq", "props.fzpr", "signs.fzsg")
SUPPORT = [
    "bake-content.mjs",
    "export-maps.mjs",
    "roadside/export.mjs",
    *[f"roadside/{name}.mjs" for name in ("props", "clearance", "rock-colliders", "trunks", "whut-trees", "palms", "puddles")],
]

sys.path.insert(0, str(ROOT / "scripts"))
import audit_collision as ac  # noqa: E402


def git_show(rel_path: str) -> bytes:
    res = subprocess.run(["git", "show", f"HEAD:{rel_path}"], cwd=ROOT, capture_output=True, check=True)
    return res.stdout


def external_client_running() -> list[str]:
    res = subprocess.run(
        ["powershell", "-NoProfile", "-Command",
         "Get-Process -Name 'FORZERO 2' -ErrorAction SilentlyContinue | ForEach-Object { \"$($_.Id):$($_.ProcessName)\" }"],
        capture_output=True, text=True,
    )
    return [line.strip() for line in res.stdout.splitlines() if line.strip()]


def parse_fzmesh_submeshes(path: Path) -> dict[str, dict]:
    data = path.read_bytes()
    if len(data) < 12:
        raise ValueError(f"Truncated FZMS header in {path}: {len(data)} bytes")
    magic, ver, count = struct.unpack_from("<4sII", data, 0)
    if magic != b"FZMS":
        raise ValueError(f"Bad FZMS magic in {path}: {magic!r}")
    if ver != 4:
        raise ValueError(f"Unsupported FZMS version {ver} in {path}; parse_fzmesh_submeshes requires v4")
    if len(data) < 156:
        raise ValueError(f"Truncated FZMS v4 header in {path}: {len(data)} bytes")
    table_end = 156 + count * 64
    if table_end > len(data):
        raise ValueError(f"Truncated FZMS v4 submesh table in {path}: need {table_end}, have {len(data)}")
    out = {}
    for i in range(count):
        base = 156 + i * 64
        nm = data[base:base + 32].split(b"\0", 1)[0].decode("utf8")
        mat, vc, ic = struct.unpack_from("<III", data, base + 32)
        out[nm] = {"mat": mat, "verts": vc, "tris": ic // 3, "casts_shadow": mat not in (4, 7)}
    return out


def parse_fzpr_protos(path: Path) -> dict[str, dict]:
    data = path.read_bytes()
    magic, ver, crc, n_proto = struct.unpack_from("<4sIII", data, 0)
    if magic != b"FZPR":
        raise ValueError(f"Bad FZPR magic in {path}: {magic!r}")
    out = {}
    for idx in range(n_proto):
        off = 16 + idx * 112
        name = data[off:off + 32].split(b"\0", 1)[0].decode("utf8")
        flags = struct.unpack_from("<I", data, off + 32)[0]
        vc, ic, fvc, fic, inst_c = struct.unpack_from("<5I", data, off + 48)
        out[name] = {"flags": flags, "verts": vc, "tris": ic // 3, "far_tris": fic // 3, "instances": inst_c}
    return out


def iter_workspace_sources():
    seen = set()
    for name in ("sources.txt", "production.txt"):
        yield KIT / name
        for line in (ROOT / KIT / name).read_text(encoding="utf8").splitlines():
            if not line or "\\" in line or ".." in line.split("/") or line.startswith("/") or ":" in line or line in seen:
                raise ValueError(f"Invalid source in {name}: {line}")
            seen.add(line)
            yield KIT / line
    for rel in SUPPORT:
        yield Path("tools") / rel


def stage_clean_base(folder: Path):
    """Copy current workspace sources + non-generated inputs (zero stale WHUT binaries)."""
    for rel in iter_workspace_sources():
        src = ROOT / rel
        dest = folder / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
    src_maps = ROOT / "assets/maps"
    dst_maps = folder / "assets/maps"
    dst_maps.mkdir(parents=True, exist_ok=True)
    gen_set = set(REQUIRED_FILES)
    for map_dir in src_maps.iterdir():
        if not map_dir.is_dir():
            continue
        if map_dir.name == "whut":
            w_dst = dst_maps / "whut"
            w_dst.mkdir(parents=True, exist_ok=True)
            for item in map_dir.iterdir():
                if item.name in gen_set:
                    continue
                if item.is_file():
                    shutil.copyfile(item, w_dst / item.name)
                elif item.is_dir():
                    shutil.copytree(item, w_dst / item.name)
        else:
            shutil.copytree(map_dir, dst_maps / map_dir.name)
    canvas = ROOT / "build/roadside/node_modules/@napi-rs"
    for pkg in canvas.glob("canvas*"):
        if pkg.is_dir() and (pkg / "package.json").is_file():
            shutil.copytree(pkg, folder / pkg.relative_to(ROOT))
    (folder / "build/roadside/package.json").write_text('{"type":"module"}\n', encoding="utf8")
    (folder / "src/world").mkdir(parents=True, exist_ok=True)


def apply_variant_overlay(staged: Path, variant: str, head_bytes: dict[str, bytes]):
    if variant == "V5_current_after":
        return  # workspace copy as-is

    # Start by resetting all 6 modified files to git HEAD and removing whut-zhiyuan.js
    for rel in MODIFIED_FILES:
        (staged / rel).write_bytes(head_bytes[rel])
    wz = staged / "tools/map-kit/src/world/assets/whut-zhiyuan.js"
    if wz.exists():
        wz.unlink()

    if variant == "V0_official":
        return
    elif variant == "V1_zhiyuan_buildings":
        for rel in (
            "tools/map-kit/sources.txt",
            "tools/map-kit/src/world/assets/index.js",
            "tools/map-kit/src/world/maps/campuses/landmarks.js",
        ):
            shutil.copyfile(ROOT / rel, staged / rel)
        shutil.copyfile(ROOT / "tools/map-kit/src/world/assets/whut-zhiyuan.js", wz)
    elif variant == "V2_stations_only":
        rel = "tools/map-kit/src/world/assets/whut-landmarks.js"
        shutil.copyfile(ROOT / rel, staged / rel)
    elif variant == "V3_grounds_only":
        for rel in (
            "tools/map-kit/sources.txt",
            "tools/map-kit/src/world/assets/index.js",
            "tools/map-kit/src/world/maps/campuses/whut-grounds.js",
        ):
            shutil.copyfile(ROOT / rel, staged / rel)
        shutil.copyfile(ROOT / "tools/map-kit/src/world/assets/whut-zhiyuan.js", wz)
    elif variant == "V4_shared_props_only":
        rel = "tools/map-kit/src/world/assets/whut-street.js"
        shutil.copyfile(ROOT / rel, staged / rel)
    else:
        raise ValueError(variant)


def build_variant(variant: str, out_dir: Path, head_bytes: dict[str, bytes]) -> dict:
    print(f"\n[BUILD] {variant}", flush=True)
    v_dir = out_dir / "variants" / variant
    v_dir.mkdir(parents=True, exist_ok=False)
    env = {k: v for k, v in os.environ.items() if k.upper() not in {"NODE_OPTIONS", "NODE_PATH"}}
    node_exe = shutil.which("node")
    assert node_exe

    with TemporaryDirectory(prefix=f"shd-{variant}-") as tmp:
        staged = Path(tmp)
        stage_clean_base(staged)
        apply_variant_overlay(staged, variant, head_bytes)

        for label, cmd in [
            ("export-whut", [node_exe, "tools/export-maps.mjs", "--map=whut", "--defer-bake"]),
            ("export-signs", [node_exe, "tools/roadside/export.mjs", "--defer-bake"]),
            ("bake-whut", [str(BAKER), "--map=whut"]),
        ]:
            log_path = v_dir / f"{label}.log"
            with log_path.open("wb") as lf:
                res = subprocess.run(cmd, cwd=staged, stdout=lf, stderr=subprocess.STDOUT, env=env)
            if res.returncode != 0:
                raise RuntimeError(f"{variant}/{label} failed (rc={res.returncode}), see {log_path}")

        for name in REQUIRED_FILES:
            src = staged / "assets/maps/whut" / name
            assert src.is_file() and src.stat().st_size > 0, f"{variant}: missing {name}"
            shutil.copyfile(src, v_dir / name)

    submeshes = parse_fzmesh_submeshes(v_dir / "scene.fzmesh")
    protos = parse_fzpr_protos(v_dir / "props.fzpr")
    hashes = {n: sha256(v_dir / n) for n in REQUIRED_FILES}
    off_world_sha = sha256(ROOT / "assets/maps/whut/world.fzwq")
    off_signs_sha = sha256(ROOT / "assets/maps/whut/signs.fzsg")
    assert hashes["world.fzwq"] == off_world_sha, f"{variant}: world.fzwq drifted!"
    assert hashes["signs.fzsg"] == off_signs_sha, f"{variant}: signs.fzsg drifted!"
    static_shadow_tris = sum(s["tris"] for s in submeshes.values() if s["casts_shadow"])
    print(f"  [OK] {variant}: static_shadow_tris={static_shadow_tris} masonry={submeshes['masonry']['tris']} scenery={submeshes['scenery']['tris']} fzmb={ (v_dir/'scene.fzmb').stat().st_size } B", flush=True)
    return {
        "variant": variant,
        "dir": str(v_dir),
        "hashes": hashes,
        "sizes": {n: (v_dir / n).stat().st_size for n in REQUIRED_FILES},
        "submeshes": submeshes,
        "protos": protos,
        "static_shadow_tris": static_shadow_tris,
    }


def write_sprint(path: Path, n: int = 1090):
    lines = [json.dumps({
        "tick": t, "tMs": t * 1000.0 / 120.0,
        "gas": True, "gasPressure": 1.0,
        "brake": False, "brakePressure": 0.0, "digitalBrake": False,
        "steering": 0.0, "left": False, "right": False,
        "sprint": True, "brakePress": 0,
    }) for t in range(n)]
    path.write_text("\n".join(lines) + "\n", encoding="utf8")


def run_perf_one(variant: str, v_dir: Path, scene: str, start: str, inp: Path, run_dir: Path) -> tuple[dict, bool]:
    text, log_path, overlap_before = execute_client_run(
        EXE, ROOT, v_dir, run_dir, start, inp, 1090, None,
        sky="clear", time_str="12:00", perf=True,
        log_banner=f"[PERF] {variant}/{scene}",
        error_prefix=f"Perf failed for {variant}/{scene}",
        check_overlap_fn=external_client_running,
    )
    parsed = parse_perf_split(text, log_path, include_minmax=True, allow_empty_update=True)
    result = {"log_path": parsed["log_path"], "overlap_before": overlap_before}
    for k, v in parsed.items():
        if k != "log_path":
            result[k] = v
    return result, bool(overlap_before)


def main():
    out_dir = create_study_out_dir(PREVIEW_ROOT, "shadow-study")
    print(f"[OUT_DIR] {out_dir}", flush=True)

    head_bytes = {rel: git_show(rel) for rel in MODIFIED_FILES}
    variants = [
        "V0_official",
        "V1_zhiyuan_buildings",
        "V2_stations_only",
        "V3_grounds_only",
        "V4_shared_props_only",
        "V5_current_after",
    ]
    builds = {v: build_variant(v, out_dir, head_bytes) for v in variants}

    # Check V5 vs tree-restore reference SHA-256 (artificial manual audit only)
    ref_dir = PREVIEW_ROOT / "tree-restore-1798161731572/after"
    ref_match = {}
    if ref_dir.is_dir():
        for n in REQUIRED_FILES:
            ref_match[n] = builds["V5_current_after"]["hashes"][n] == sha256(ref_dir / n)
        print("[REF] V5 vs tree-restore-1798161731572/after:", ref_match, flush=True)

    # Serial real-client geometry capture
    inp = out_dir / "sprint_1090.jsonl"
    write_sprint(inp, 1090)
    client_sha = sha256(EXE)
    perf: dict[str, dict] = {"perf_zhiyuan": {}, "perf_boxue": {}}
    any_overlap = False
    for scene, start in [("perf_zhiyuan", "-865,76.7,0.202"), ("perf_boxue", "-655,30.8,0.22")]:
        for v in variants:
            res, ov = run_perf_one(v, Path(builds[v]["dir"]), scene, start, inp, out_dir / "perf" / scene / v)
            perf[scene][v] = res
            any_overlap |= ov

    # Print crisp attribution table & additivity check
    v0_b = builds["V0_official"]
    print("\n=== STATIC SUBMESH & PROP DELTAS vs V0_official ===")
    for v in variants[1:]:
        b = builds[v]
        sm_d = {k: b["submeshes"][k]["tris"] - v0_b["submeshes"][k]["tris"] for k in b["submeshes"] if b["submeshes"][k]["tris"] != v0_b["submeshes"][k]["tris"]}
        pr_d = {k: (b["protos"][k]["tris"] - v0_b["protos"][k]["tris"]) * b["protos"][k]["instances"] for k in b["protos"] if b["protos"][k]["tris"] != v0_b["protos"][k]["tris"]}
        print(f"  {v:22s}: static={sm_d}  props_inst_delta={pr_d}")

    summary = {}
    for scene in ("perf_zhiyuan", "perf_boxue"):
        print(f"\n=== REAL CLIENT ATTRIBUTION: {scene} (vs V0_official, traffic=0) ===")
        v0 = perf[scene]["V0_official"]
        sum_ov_sh = sum_nrm_sh = sum_upd_sh = sum_ov_mn = 0.0
        scene_rows = {}
        for v in variants:
            cur = perf[scene][v]
            d_ov_mn = round(cur["overall"]["main_tris"] - v0["overall"]["main_tris"], 1)
            d_ov_sh = round(cur["overall"]["shadow_tris"] - v0["overall"]["shadow_tris"], 1)
            d_nrm_sh = round(cur["normal"]["shadow_tris"] - v0["normal"]["shadow_tris"], 1)
            d_upd_sh = round(cur["update"]["shadow_tris"] - v0["update"]["shadow_tris"], 1)
            d_718 = cur["tick_718"]["shadow_tris"] - v0["tick_718"]["shadow_tris"]
            d_228 = cur["tick_228"]["shadow_tris"] - v0["tick_228"]["shadow_tris"]
            d_sh_dr = round(cur["overall"]["shadow_draws"] - v0["overall"]["shadow_draws"], 2)
            if v in ("V1_zhiyuan_buildings", "V2_stations_only", "V3_grounds_only", "V4_shared_props_only"):
                sum_ov_mn += d_ov_mn
                sum_ov_sh += d_ov_sh
                sum_nrm_sh += d_nrm_sh
                sum_upd_sh += d_upd_sh
            scene_rows[v] = {
                "d_overall_main_tris": d_ov_mn,
                "d_overall_shadow_tris": d_ov_sh,
                "d_overall_shadow_draws": d_sh_dr,
                "d_normal_shadow_tris": d_nrm_sh,
                "d_update_shadow_tris": d_upd_sh,
                "d_tick_718_shadow_tris": d_718,
                "d_tick_228_shadow_tris": d_228,
            }
            print(f"  {v:22s}: main={d_ov_mn:+8.1f}  sh_mean={d_ov_sh:+8.1f}  sh_nrm={d_nrm_sh:+8.1f}  sh_upd={d_upd_sh:+8.1f}  t718={d_718:+6d}  t228={d_228:+6d}  sh_dr={d_sh_dr:+5.2f}  p50={cur['interval_ms']['p50']:.3f}ms")
        v5 = scene_rows["V5_current_after"]
        print(f"  {'SUM(V1..V4)':22s}: main={sum_ov_mn:+8.1f}  sh_mean={sum_ov_sh:+8.1f}  sh_nrm={sum_nrm_sh:+8.1f}  sh_upd={sum_upd_sh:+8.1f}")
        print(f"  {'RESIDUAL(V5-SUM)':22s}: main={v5['d_overall_main_tris']-sum_ov_mn:+8.1f}  sh_mean={v5['d_overall_shadow_tris']-sum_ov_sh:+8.1f}  sh_nrm={v5['d_normal_shadow_tris']-sum_nrm_sh:+8.1f}  sh_upd={v5['d_update_shadow_tris']-sum_upd_sh:+8.1f}")
        summary[scene] = scene_rows

    report = {
        "out_dir": str(out_dir),
        "client_sha256": client_sha,
        "any_overlap_detected": any_overlap,
        "v5_matches_tree_restore": ref_match,
        "builds": builds,
        "perf": perf,
        "attribution_summary": summary,
    }
    (out_dir / "ablation_report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
    print(f"\n[DONE] {out_dir / 'ablation_report.json'}", flush=True)


if __name__ == "__main__":
    raise SystemExit(main())
