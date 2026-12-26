#!/usr/bin/env python3
"""Isolated build, bake, and strict validation pipeline for WHUT Zhiyuan art preview.

Safety guarantees:
- Writes only to a brand-new unique directory (or explicit empty non-link dir).
- NEVER deletes existing output trees or copies stale WHUT generated outputs
  into the staging directory.
- Verifies newly produced required files after EACH production stage.
- Catches staging/manifest/runtime exceptions and persists FAILED status plus
  NOT_RUN markers for downstream steps in `build_report.json`.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

_LAB_DIR = str(Path(__file__).resolve().parent)
if _LAB_DIR not in sys.path:
    sys.path.insert(0, _LAB_DIR)
from lab_common import (  # noqa: E402
    check_no_reparse_in_path,
    is_reparse_or_symlink,
    make_unique_out_dir_under,
    sha256,
    validate_empty_out_dir,
)

ROOT = Path(__file__).resolve().parents[2]
PREVIEW_ROOT = ROOT / "build/whut-art-preview"
KIT = Path("tools/map-kit")
BAKER = ROOT / "build/forzero_bake.exe"
PROBE = ROOT / "build/forzero_asset_probe.exe"
ROADSIDE_CHECK = ROOT / "build/forzero_roadside_check.exe"
ROADSIDE_CANVAS_PKG = ROOT / "build/roadside/node_modules/@napi-rs/canvas/package.json"
REQUIRED_FILES = ("scene.fzmb", "scene.fzmesh", "world.fzwq", "props.fzpr", "signs.fzsg")
EXPORT_WHUT_OUTPUTS = ("scene.fzmesh", "world.fzwq", "props.fzpr")
EXPORT_SIGNS_OUTPUTS = ("signs.fzsg",)
BAKE_WHUT_OUTPUTS = ("scene.fzmb",)
ALL_STEPS = (
    "stage-tree",
    "export-whut",
    "export-signs",
    "bake-whut",
    "bake-check",
    "asset-probe-whut",
    "roadside-check",
    "verify-map-registration",
    "verify-maps",
    "verify-map-assets-perf",
    "verify-geometry",
    "world-fzwq-byte-identical",
    "whut-5b-trunk-audit",
    "signs-fzsg-byte-identical",
)

sys.path.insert(0, str(ROOT / "scripts"))
import audit_collision as ac  # noqa: E402

SUPPORT = [
    "bake-content.mjs",
    "export-maps.mjs",
    "roadside/export.mjs",
    *[f"roadside/{name}.mjs" for name in ("props", "clearance", "rock-colliders", "trunks", "whut-trees", "palms", "puddles")],
]


def make_unique_out_dir(prefix: str = "preview") -> Path:
    return make_unique_out_dir_under(PREVIEW_ROOT, prefix)


def validate_out_dir(raw: Path | None) -> tuple[Path | None, str | None]:
    return validate_empty_out_dir(raw, make_default=lambda: make_unique_out_dir("preview"))


def iter_sources(repo_root: Path = ROOT):
    seen = set()
    for name in ("sources.txt", "production.txt"):
        manifest = repo_root / KIT / name
        if not manifest.is_file():
            raise FileNotFoundError(f"Missing manifest file: {manifest}")
        yield KIT / name
        for line in manifest.read_text(encoding="utf8").splitlines():
            if not line or "\\" in line or ".." in line.split("/") or line.startswith("/") or ":" in line or line in seen:
                raise ValueError(f"Invalid source in {name}: {line}")
            seen.add(line)
            yield KIT / line
    for rel in SUPPORT:
        yield Path("tools") / rel


def stage_tree(folder: Path, repo_root: Path = ROOT):
    """Stage authoring sources and non-generated inputs into isolated temp tree.

    Explicitly omits the 5 WHUT generated outputs (`REQUIRED_FILES`) so stale
    official binaries can never masquerade as fresh build outputs.
    """
    for rel in iter_sources(repo_root):
        src = repo_root / rel
        if not src.is_file():
            raise FileNotFoundError(f"Missing source listed in manifest: {src}")
        dest = folder / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dest)
    src_maps = repo_root / "assets/maps"
    dst_maps = folder / "assets/maps"
    dst_maps.mkdir(parents=True, exist_ok=True)
    generated_set = set(REQUIRED_FILES)
    for map_dir in src_maps.iterdir():
        if not map_dir.is_dir():
            continue
        if map_dir.name == "whut":
            whut_dst = dst_maps / "whut"
            whut_dst.mkdir(parents=True, exist_ok=True)
            for item in map_dir.iterdir():
                if item.name in generated_set:
                    continue
                if item.is_file():
                    shutil.copyfile(item, whut_dst / item.name)
                elif item.is_dir():
                    shutil.copytree(item, whut_dst / item.name)
        else:
            shutil.copytree(map_dir, dst_maps / map_dir.name)
    canvas = repo_root / "build/roadside/node_modules/@napi-rs"
    if (canvas / "canvas/package.json").is_file():
        for pkg in canvas.glob("canvas*"):
            if pkg.is_dir() and (pkg / "package.json").is_file():
                shutil.copytree(pkg, folder / pkg.relative_to(repo_root))
        (folder / "build/roadside/package.json").write_text('{"type":"module"}\n', encoding="utf8")
    (folder / "src/world").mkdir(parents=True, exist_ok=True)


def verify_stage_outputs(whut_dir: Path, required_names: tuple[str, ...]) -> list[str]:
    missing = []
    for name in required_names:
        p = whut_dir / name
        if not p.is_file() or p.stat().st_size <= 0:
            missing.append(name)
    return missing


def run_step(cmd, cwd: Path, label: str, log_dir: Path, checks: list[dict], required_outputs: tuple[str, ...] = (), out_whut_dir: Path | None = None) -> tuple[bool, str]:
    print(f"[RUN] {label}", flush=True)
    env = {k: v for k, v in os.environ.items() if k.upper() not in {"NODE_OPTIONS", "NODE_PATH"}}
    log_path = log_dir / f"{label}.log"
    try:
        with log_path.open("wb") as log:
            res = subprocess.run(cmd, cwd=cwd, stdout=log, stderr=subprocess.STDOUT, env=env)
    except OSError as exc:
        msg = f"Failed to launch command: {exc}"
        log_path.write_text(msg + "\n", encoding="utf8")
        checks.append({"name": label, "status": "FAILED", "returncode": None, "error": msg, "cmd": [str(c) for c in cmd], "log": str(log_path)})
        print(f"[FAIL] {label}: {msg}", file=sys.stderr)
        return False, msg
    text = log_path.read_text(encoding="utf8", errors="replace")
    if res.returncode != 0:
        checks.append({"name": label, "status": "FAILED", "returncode": res.returncode, "cmd": [str(c) for c in cmd], "log": str(log_path)})
        print(f"[FAIL] {label} (rc={res.returncode}):\n{text[-2000:]}", file=sys.stderr)
        return False, text
    if required_outputs and out_whut_dir is not None:
        missing = verify_stage_outputs(out_whut_dir, required_outputs)
        if missing:
            err = f"Command exited 0 but did not produce required non-empty outputs: {missing}"
            checks.append({"name": label, "status": "FAILED", "returncode": 0, "error": err, "missing_outputs": missing, "cmd": [str(c) for c in cmd], "log": str(log_path)})
            print(f"[FAIL] {label}: {err}", file=sys.stderr)
            return False, text
    checks.append({"name": label, "status": "PASSED", "returncode": 0, "cmd": [str(c) for c in cmd], "log": str(log_path)})
    return True, text


def parse_fzpr_stats(path: Path):
    data = path.read_bytes()
    magic, version, crc, n_proto = struct.unpack_from("<4sIII", data, 0)
    if magic != b"FZPR":
        raise ValueError(f"Bad FZPR magic in {path}: {magic!r}")
    off = 16
    protos = []
    total_instances = 0
    total_proto_tris = 0
    total_rendered_tris = 0
    for _ in range(n_proto):
        name = data[off:off + 32].split(b"\0", 1)[0].decode("utf8")
        flags = struct.unpack_from("<I", data, off + 32)[0]
        vc, ic, fvc, fic, inst_c = struct.unpack_from("<5I", data, off + 48)
        off += 112
        tris = ic // 3
        total_instances += inst_c
        total_proto_tris += tris
        total_rendered_tris += tris * inst_c
        protos.append({"name": name, "flags": flags, "verts": vc, "tris": tris, "far_tris": fic // 3, "instances": inst_c})
    return {
        "bytes": len(data),
        "crc": f"0x{crc:08x}",
        "prototypes": n_proto,
        "instances": total_instances,
        "proto_tris": total_proto_tris,
        "instanced_near_tris_sum": total_rendered_tris,
        "protos": protos,
    }


def diff_world_fzwq(before_path: Path, after_path: Path) -> dict:
    b_sha, a_sha = sha256(before_path), sha256(after_path)
    wb = ac.parse_fzwq(before_path)
    wa = ac.parse_fzwq(after_path)
    fp_diffs = []
    for i in range(min(len(wb["footprints"]), len(wa["footprints"]))):
        if wb["footprints"][i] != wa["footprints"][i]:
            fp_diffs.append({"index": i, "before": wb["footprints"][i], "after": wa["footprints"][i]})
    tree_diffs = []
    for i in range(min(len(wb["trees"]), len(wa["trees"]))):
        if wb["trees"][i] != wa["trees"][i]:
            tree_diffs.append({"index": i, "before": wb["trees"][i], "after": wa["trees"][i]})
    return {
        "byte_identical": b_sha == a_sha,
        "before_sha256": b_sha,
        "after_sha256": a_sha,
        "before_bytes": before_path.stat().st_size,
        "after_bytes": after_path.stat().st_size,
        "version_before": wb["version"],
        "version_after": wa["version"],
        "footprints_before": len(wb["footprints"]),
        "footprints_after": len(wa["footprints"]),
        "footprint_ordered_diffs": fp_diffs[:25],
        "footprint_ordered_diff_count": len(fp_diffs),
        "trees_before": len(wb["trees"]),
        "trees_after": len(wa["trees"]),
        "tree_ordered_diff_count": len(tree_diffs),
        "poly_lots_before": len(wb["poly_lots"]),
        "poly_lots_after": len(wa["poly_lots"]),
    }


def audit_whut_5b(world_path: Path, props_path: Path) -> dict:
    w = ac.parse_fzwq(world_path)
    ave_protos = ac.parse_fzpr_avenue_trees(props_path)
    by_key = {}
    for tr in w["trees"]:
        by_key.setdefault((int(round(tr["x"] * 2)), int(round(tr["z"] * 2))), []).append(tr)

    def circle_at(tr, h):
        t = max(0.0, min(1.0, h / max(1e-6, tr["top_y"])))
        return (tr["x"] + tr["lean_x"] * t, tr["z"] + tr["lean_z"] * t, tr["r"] + (tr["r_top"] - tr["r"]) * t)

    matched = 0
    max_cx_035 = max_cx_105 = max_r_035 = max_r_105 = 0.0
    for proto in ave_protos:
        loc_cache = {}
        for ix, iy, iz, scale, meta_yaw, phase, tint, kind in proto["instances"]:
            bx, bz = int(round(ix * 2)), int(round(iz * 2))
            tr, bd = None, 1e9
            for dx in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for cand in by_key.get((bx + dx, bz + dz), []):
                        d = math.hypot(cand["x"] - ix, cand["z"] - iz)
                        if d < bd:
                            bd, tr = d, cand
            if tr is None or bd >= 0.01:
                return {"status": "FAILED", "error": f"Missing WHUT tree at ({ix},{iz})", "matched": matched}
            matched += 1
            c, s = math.cos(meta_yaw), math.sin(meta_yaw)
            sc_key = int(round(scale * 1000))
            for yw, is_top in ((0.35, False), (1.05, True)):
                ck = (sc_key, yw)
                if ck not in loc_cache:
                    hull = ac.slice_local_tris_at_y(proto["trunk_tris"], yw / scale)
                    if len(hull) < 3:
                        return {"status": "FAILED", "error": f"Degenerate trunk slice for {proto['name']} at y={yw}", "matched": matched}
                    loc_cache[ck] = ac.min_enclosing_circle(hull)
                lcx, lcz, lr = loc_cache[ck]
                vcx = ix + (lcx * c - lcz * s) * scale
                vcz = iz + (lcx * s + lcz * c) * scale
                vr = lr * scale
                ccx, ccz, cr = circle_at(tr, yw)
                cerr, rerr = math.hypot(vcx - ccx, vcz - ccz), abs(vr - cr)
                if is_top:
                    max_cx_105 = max(max_cx_105, cerr)
                    max_r_105 = max(max_r_105, rerr)
                else:
                    max_cx_035 = max(max_cx_035, cerr)
                    max_r_035 = max(max_r_035, rerr)
    ok = matched > 0 and max_cx_035 < 0.03 and max_cx_105 < 0.03 and max_r_035 < 0.03 and max_r_105 < 0.03
    return {
        "status": "PASSED" if ok else "FAILED",
        "matched": matched,
        "max_cx_err_035": round(max_cx_035, 6),
        "max_r_err_035": round(max_r_035, 6),
        "max_cx_err_105": round(max_cx_105, 6),
        "max_r_err_105": round(max_r_105, 6),
    }


def mark_remaining_not_run(checks: list[dict], reason: str):
    seen = {c["name"] for c in checks}
    for name in ALL_STEPS:
        if name not in seen:
            checks.append({"name": name, "status": "NOT_RUN", "reason": reason})


def write_reports(out_dir: Path, checks: list[dict], failed: bool, metrics: dict | None = None, error: str | None = None):
    out_dir.mkdir(parents=True, exist_ok=True)
    report: dict = {
        "out_dir": str(out_dir),
        "failed": failed,
        "checks": checks,
    }
    if error:
        report["error"] = error
    if metrics is not None:
        report["files"] = metrics.get("files", {})
        (out_dir / "metrics.json").write_text(json.dumps(metrics, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
    (out_dir / "build_report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf8")


def main():
    ap = argparse.ArgumentParser(description="Safe isolated build/bake/validation for WHUT art preview.")
    ap.add_argument("--out-dir", type=Path, default=None, help="Optional explicit EMPTY non-link output directory. Omit to create a unique directory.")
    ap.add_argument("--repo-root", type=Path, default=ROOT, help="Optional repo root (for isolated negative tests).")
    ap.add_argument("--export-cmd-json", type=str, default=None, help="Optional JSON command array overriding export-whut (for negative tests).")
    ap.add_argument("--signs-cmd-json", type=str, default=None, help="Optional JSON command array overriding export-signs (for negative tests).")
    ap.add_argument("--baker-cmd-json", type=str, default=None, help="Optional JSON command array overriding bake-whut (for negative tests).")
    ap.add_argument("--no-require-world-identical", dest="require_world_identical", action="store_false", default=True,
                    help="Record world.fzwq byte diff without treating it as a fatal failure.")
    args = ap.parse_args()

    out_dir, dir_err = validate_out_dir(args.out_dir)
    if dir_err or out_dir is None:
        print(f"[FAIL] {dir_err}", file=sys.stderr)
        return 1

    print(f"[OUT_DIR] {out_dir}", flush=True)
    repo_root = args.repo_root.resolve()
    checks: list[dict] = []
    failed = False

    # Upfront validation of required inputs and tools BEFORE creating/writing artifacts.
    missing_inputs = [str(repo_root / "assets/maps/whut" / name) for name in REQUIRED_FILES if not (repo_root / "assets/maps/whut" / name).is_file()]
    if missing_inputs:
        for p in missing_inputs:
            checks.append({"name": f"input:{Path(p).name}", "status": "MISSING_INPUT", "path": p})
        print(f"[FAIL] Missing required official whut inputs: {missing_inputs}", file=sys.stderr)
        failed = True

    node_exe = shutil.which("node")
    tool_reqs = [
        ("tool:node", node_exe is not None, node_exe or "node not found on PATH"),
        ("tool:forzero_bake", BAKER.is_file() or args.baker_cmd_json is not None, str(BAKER)),
        ("tool:forzero_asset_probe", PROBE.is_file(), str(PROBE)),
        ("tool:forzero_roadside_check", ROADSIDE_CHECK.is_file(), str(ROADSIDE_CHECK)),
        ("tool:roadside-canvas", (repo_root / "build/roadside/node_modules/@napi-rs/canvas/package.json").is_file() or args.signs_cmd_json is not None, str(repo_root / "build/roadside/node_modules/@napi-rs/canvas/package.json")),
    ]
    for name, ok, detail in tool_reqs:
        if not ok:
            checks.append({"name": name, "status": "MISSING_TOOL", "detail": detail})
            print(f"[FAIL] Missing required tool ({name}): {detail}", file=sys.stderr)
            failed = True

    if failed:
        mark_remaining_not_run(checks, "aborted due to missing required input or tool")
        write_reports(out_dir, checks, True, error="Missing required input or tool")
        return 1

    before_dir = out_dir / "before"
    after_dir = out_dir / "after"
    logs_dir = out_dir / "logs"
    before_dir.mkdir(parents=True, exist_ok=False)
    after_dir.mkdir(parents=True, exist_ok=False)
    logs_dir.mkdir(parents=True, exist_ok=False)

    export_log = ""
    current_step = "stage-tree"
    try:
        # Snapshot baseline official files for comparison (read-only copy).
        for name in REQUIRED_FILES:
            shutil.copyfile(repo_root / "assets/maps/whut" / name, before_dir / name)

        export_cmd = json.loads(args.export_cmd_json) if args.export_cmd_json else [node_exe, "tools/export-maps.mjs", "--map=whut", "--defer-bake"]
        signs_cmd = json.loads(args.signs_cmd_json) if args.signs_cmd_json else [node_exe, "tools/roadside/export.mjs", "--defer-bake"]
        bake_cmd = json.loads(args.baker_cmd_json) if args.baker_cmd_json else [str(BAKER), "--map=whut"]

        with TemporaryDirectory(prefix="whut-art-build-") as tmp:
            staged = Path(tmp)
            staged_whut = staged / "assets/maps/whut"
            stage_tree(staged, repo_root)
            checks.append({"name": "stage-tree", "status": "PASSED"})

            current_step = "export-whut"
            ok, export_log = run_step(export_cmd, staged, "export-whut", logs_dir, checks,
                                      required_outputs=EXPORT_WHUT_OUTPUTS, out_whut_dir=staged_whut)
            if not ok:
                mark_remaining_not_run(checks, "export-whut failed")
                write_reports(out_dir, checks, True, error="export-whut failed")
                return 1
            print(export_log.strip(), flush=True)

            current_step = "export-signs"
            ok, sign_log = run_step(signs_cmd, staged, "export-signs", logs_dir, checks,
                                    required_outputs=EXPORT_SIGNS_OUTPUTS, out_whut_dir=staged_whut)
            if not ok:
                mark_remaining_not_run(checks, "export-signs failed")
                write_reports(out_dir, checks, True, error="export-signs failed")
                return 1
            print("\n".join(l for l in sign_log.splitlines() if l.startswith("whut")), flush=True)

            current_step = "bake-whut"
            ok, bake_log = run_step(bake_cmd, staged, "bake-whut", logs_dir, checks,
                                    required_outputs=BAKE_WHUT_OUTPUTS, out_whut_dir=staged_whut)
            if not ok:
                mark_remaining_not_run(checks, "bake-whut failed")
                write_reports(out_dir, checks, True, error="bake-whut failed")
                return 1
            print(bake_log.strip(), flush=True)

            for name in REQUIRED_FILES:
                src = staged_whut / name
                if src.is_file() and src.stat().st_size > 0:
                    shutil.copyfile(src, after_dir / name)
                else:
                    checks.append({"name": f"output:{name}", "status": "FAILED", "error": f"Expected freshly generated output missing: {name}"})
                    failed = True

            current_step = "bake-check"
            ok, _ = run_step([str(BAKER), "--map=whut", "--check"], staged, "bake-check", logs_dir, checks)
            failed |= not ok

            current_step = "asset-probe-whut"
            ok, p_log = run_step([str(PROBE), "whut"], staged, "asset-probe-whut", logs_dir, checks)
            if ok:
                print("[OK] asset_probe:", p_log.splitlines()[-1] if p_log.splitlines() else "ok", flush=True)
            failed |= not ok

            current_step = "roadside-check"
            ok, rc_log = run_step([str(ROADSIDE_CHECK), str(staged / "assets/maps")], ROOT, "roadside-check", logs_dir, checks)
            if ok:
                print("[OK] roadside_check:", "\n".join(l for l in rc_log.splitlines() if l.startswith("whut")), flush=True)
            failed |= not ok

            for label, script_args in [
                ("verify-map-registration", [node_exe, "tools/map-kit/scripts/verify-map-registration.mjs"]),
                ("verify-maps", [node_exe, "tools/map-kit/scripts/verify-maps.mjs"]),
                ("verify-map-assets-perf", [node_exe, "tools/map-kit/scripts/verify-map-assets-perf.mjs"]),
                ("verify-geometry", [node_exe, "tools/map-kit/lab/verify-geometry.mjs"]),
            ]:
                current_step = label
                ok, out = run_step(script_args, staged, label, logs_dir, checks)
                if ok:
                    print(f"[OK] {label}: {out.strip().splitlines()[-1] if out.strip() else 'ok'}", flush=True)
                failed |= not ok

        # Post-stage audits (only if required fresh after/ outputs exist)
        world_diff = None
        audit_5b = None
        signs_identical = None
        if (after_dir / "world.fzwq").is_file():
            current_step = "world-fzwq-byte-identical"
            world_diff = diff_world_fzwq(before_dir / "world.fzwq", after_dir / "world.fzwq")
            (out_dir / "world_diff.json").write_text(json.dumps(world_diff, indent=2, ensure_ascii=False) + "\n", encoding="utf8")
            ok_w = world_diff["byte_identical"] or not args.require_world_identical
            checks.append({
                "name": "world-fzwq-byte-identical",
                "status": "PASSED" if ok_w else "FAILED",
                "detail": {k: world_diff[k] for k in ("byte_identical", "footprint_ordered_diff_count", "tree_ordered_diff_count", "footprints_before", "footprints_after")},
            })
            if not ok_w:
                print(f"[FAIL] world.fzwq is NOT byte-identical! diffs={world_diff['footprint_ordered_diff_count']}", file=sys.stderr)
                failed = True
        else:
            checks.append({"name": "world-fzwq-byte-identical", "status": "NOT_RUN", "reason": "after/world.fzwq missing"})
            failed = True

        if (after_dir / "world.fzwq").is_file() and (after_dir / "props.fzpr").is_file():
            current_step = "whut-5b-trunk-audit"
            audit_5b = audit_whut_5b(after_dir / "world.fzwq", after_dir / "props.fzpr")
            checks.append({"name": "whut-5b-trunk-audit", **audit_5b})
            if audit_5b["status"] != "PASSED":
                failed = True
        else:
            checks.append({"name": "whut-5b-trunk-audit", "status": "NOT_RUN", "reason": "after/world.fzwq or after/props.fzpr missing"})
            failed = True

        if (after_dir / "signs.fzsg").is_file():
            current_step = "signs-fzsg-byte-identical"
            signs_identical = sha256(before_dir / "signs.fzsg") == sha256(after_dir / "signs.fzsg")
            checks.append({"name": "signs-fzsg-byte-identical", "status": "PASSED" if signs_identical else "FAILED"})
            if not signs_identical:
                failed = True
        else:
            checks.append({"name": "signs-fzsg-byte-identical", "status": "NOT_RUN", "reason": "after/signs.fzsg missing"})
            failed = True

        files_info = {}
        for name in REQUIRED_FILES:
            bp = before_dir / name
            ap_file = after_dir / name
            b_size = bp.stat().st_size if bp.is_file() else None
            a_size = ap_file.stat().st_size if ap_file.is_file() else None
            files_info[name] = {
                "before_bytes": b_size,
                "after_bytes": a_size,
                "delta_bytes": (a_size - b_size) if (a_size is not None and b_size is not None) else None,
                "delta_pct": round((a_size - b_size) * 100.0 / max(1, b_size), 2) if (a_size is not None and b_size is not None) else None,
                "before_sha256": sha256(bp) if bp.is_file() else None,
                "after_sha256": sha256(ap_file) if ap_file.is_file() else None,
            }

        props_before = parse_fzpr_stats(before_dir / "props.fzpr") if (before_dir / "props.fzpr").is_file() else None
        props_after = parse_fzpr_stats(after_dir / "props.fzpr") if (after_dir / "props.fzpr").is_file() else None
        proto_deltas = []
        if props_before and props_after:
            pb = {p["name"]: p for p in props_before["protos"]}
            pa = {p["name"]: p for p in props_after["protos"]}
            for name in sorted(pa):
                b = pb.get(name, {"tris": 0, "verts": 0, "instances": 0, "far_tris": 0})
                a = pa[name]
                if a["tris"] != b["tris"] or a["instances"] != b["instances"]:
                    proto_deltas.append({
                        "name": name, "instances": a["instances"],
                        "verts_before": b["verts"], "verts_after": a["verts"],
                        "tris_before": b["tris"], "tris_after": a["tris"],
                        "far_tris_before": b["far_tris"], "far_tris_after": a["far_tris"],
                        "delta_per_inst": a["tris"] - b["tris"],
                        "total_delta": (a["tris"] - b["tris"]) * a["instances"],
                    })

        metrics = {
            "out_dir": str(out_dir),
            "files": files_info,
            "world_diff": world_diff,
            "signs_identical": signs_identical,
            "audit_5b": audit_5b,
            "props_before": props_before,
            "props_after": props_after,
            "proto_deltas": proto_deltas,
            "export_log": export_log.strip().splitlines(),
            "checks": checks,
        }

        if any(c.get("status") != "PASSED" for c in checks):
            failed = True

        write_reports(out_dir, checks, failed, metrics)
    except Exception as exc:
        err_msg = f"{type(exc).__name__}: {exc}"
        print(f"[FAIL] Exception during {current_step}: {err_msg}", file=sys.stderr)
        if not any(c["name"] == current_step and c["status"] == "FAILED" for c in checks):
            checks.append({"name": current_step, "status": "FAILED", "error": err_msg})
        mark_remaining_not_run(checks, f"aborted due to exception in {current_step}: {err_msg}")
        write_reports(out_dir, checks, True, error=err_msg)
        return 1

    print("\n=== BUILD METRICS SUMMARY ===")
    for name, info in files_info.items():
        if info["before_bytes"] is not None and info["after_bytes"] is not None:
            print(f"  {name:14s}: {info['before_bytes']:10d} -> {info['after_bytes']:10d} ({info['delta_bytes']:+d} B, {info['delta_pct']:+.2f}%) sha256={info['after_sha256']}")
        else:
            print(f"  {name:14s}: MISSING")
    if world_diff:
        print(f"  world.fzwq byte-identical: {world_diff['byte_identical']} (fp diffs={world_diff['footprint_ordered_diff_count']}, tree diffs={world_diff['tree_ordered_diff_count']})")
    print(f"  signs.fzsg byte-identical: {signs_identical}")
    print(f"  5B trunk audit: {audit_5b}")
    print("  proto deltas:")
    for d in proto_deltas:
        print(f"    {d['name']:10s} insts={d['instances']:4d} tris {d['tris_before']:4d}->{d['tris_after']:4d} ({d['delta_per_inst']:+4d}, total {d['total_delta']:+8d})")
    print("\n=== CHECKS ===")
    for c in checks:
        print(f"  [{c['status']}] {c['name']}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
