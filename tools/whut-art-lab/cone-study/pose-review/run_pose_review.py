"""Reproducible isolated runner for ENV-2B-G1 cone pose review.

Safety guarantees:
- Writes outputs ONLY to a brand-new unique directory under build/whut-art-preview/.
- Refuses existing non-empty directories.
- Rejects symlinks AND Windows directory junctions / reparse points on target
  and every ancestor under the repository root.
- Runs existing cone-study test, new pure geometry + negative tests,
  continuous pose sweep, 2x SSAA offline rendering + PIL labeling, and
  self-contained offline HTML viewer generation.
- Does NOT run FORZERO 2.exe, does NOT modify src/ or production assets,
  does NOT clean or delete prior evidence.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[4]
PREVIEW_ROOT = REPO_ROOT / "build" / "whut-art-preview"
HERE = Path(__file__).resolve().parent
STUDY_DIR = HERE.parent
if str(STUDY_DIR) not in sys.path:
    sys.path.insert(0, str(STUDY_DIR))
from path_safety import (  # noqa: E402
    is_reparse_or_symlink as _is_reparse_or_symlink,
    validate_out_dir,
)


def _check_safe_out_dir(requested: str | None) -> Path:
    return validate_out_dir(
        requested,
        preview_root=PREVIEW_ROOT,
        unique_prefix="cone-pose-review",
        base_dir=REPO_ROOT,
        require_under_preview_root=True,
        create=True,
        reparse_prefix="Refusing symlink/junction in output path",
    )


def _load_font(size: int, bold: bool = False) -> ImageFont.FreeTypeFont:
    candidates = [
        r"C:\Windows\Fonts\msyhbd.ttc" if bold else r"C:\Windows\Fonts\msyh.ttc",
        r"C:\Windows\Fonts\simhei.ttf",
        r"C:\Windows\Fonts\Deng.ttf",
    ]
    for path in candidates:
        if Path(path).is_file():
            return ImageFont.truetype(path, size=size)
    raise RuntimeError("No CJK font found under C:\\Windows\\Fonts")


def _run_cmd(cmd: list[str], label: str, log_lines: list[str]) -> None:
    print(f"[RUN] {label}: {' '.join(cmd)}", flush=True)
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT), text=True, capture_output=True, encoding="utf-8", errors="replace")
    log_lines.append(f"=== {label} (rc={proc.returncode}) ===\nCMD: {' '.join(cmd)}\n")
    if proc.stdout:
        log_lines.append(proc.stdout)
        print(proc.stdout, end="", flush=True)
    if proc.stderr:
        log_lines.append(proc.stderr)
        print(proc.stderr, end="", file=sys.stderr, flush=True)
    if proc.returncode != 0:
        raise RuntimeError(f"Step failed ({label}) with exit code {proc.returncode}")


def _annotate_slope_sheet(out_dir: Path, data: dict) -> None:
    raw = out_dir / "slope_grounding_raw.ppm"
    img = Image.open(raw).convert("RGB")
    draw = ImageDraw.Draw(img)
    f_title = _load_font(22, bold=True)
    f_sub = _load_font(13)
    f_cell = _load_font(12, bold=True)
    f_small = _load_font(11)

    w, h = img.size
    draw.rectangle([0, 0, w, 66], fill=(26, 36, 51))
    draw.text((16, 10), "施工锥桶连续姿态与坡面接地对照（未校正残差 vs 建议支撑偏移）", fill=(244, 247, 251), font=f_title)
    draw.text(
        (16, 40),
        "离线几何姿态与视角示意（非游戏实拍 / 非动力学仿真）｜左半格=A(vehicles.fzms#30) 右半格=B(候选)｜红=穿地 绿点=支点 黄点=最低支撑点 青虚线=建议偏移后轮廓",
        fill=(255, 198, 140),
        font=f_sub,
    )

    cell_w, cell_h = 400, 300
    pad_top, gap = 70, 8
    rows = [
        ("flat", "edge", "slope_aligned", "平地 0% · 边倾(+X)"),
        ("long_up_8", "edge", "world_vertical", "纵坡 +8% · 边倾(世界竖直)"),
        ("cross_4", "corner", "world_vertical", "横坡 +4%(假设) · 角倾(世界竖直)"),
    ]
    poses = [("upright", "直立 0°"), ("over_pivot", "绕支点 45°"), ("side_lying", "侧躺几何参考"), ("inverted", "倒置 180°")]

    for r, (pid, dirc, align, rlabel) in enumerate(rows):
        for c, (pkey, plabel) in enumerate(poses):
            x0 = gap + c * (cell_w + gap)
            y0 = pad_top + gap + r * (cell_h + gap)
            sw_a = next(s for s in data["sweeps"]["original_a"] if s["plane_id"] == pid and s["direction"] == dirc and s["alignment"] == align)
            sw_b = next(s for s in data["sweeps"]["candidate_b"] if s["plane_id"] == pid and s["direction"] == dirc and s["alignment"] == align)
            pa = sw_a["critical_poses"][pkey]
            pb = sw_b["critical_poses"][pkey]
            draw.rectangle([x0, y0, x0 + cell_w, y0 + 22], fill=(38, 50, 68))
            draw.text((x0 + 8, y0 + 3), f"{rlabel} | {plabel}", fill=(240, 245, 250), font=f_cell)
            draw.rectangle([x0, y0 + cell_h - 36, x0 + cell_w, y0 + cell_h], fill=(248, 250, 252))
            da = pa["uncorrected"]["min_signed_dist_m"] * 1000
            db = pb["uncorrected"]["min_signed_dist_m"] * 1000
            draw.text((x0 + 6, y0 + cell_h - 33), f"A {pa['tilt_deg']}° 残差 {da:+.1f}mm", fill=(180, 35, 35) if da < -0.1 else (28, 120, 72), font=f_small)
            draw.text((x0 + 6, y0 + cell_h - 18), f"建议偏移 {pa['recommended_support_offset']['along_normal_m']*1000:+.1f}mm", fill=(0, 120, 165), font=f_small)
            draw.text((x0 + 206, y0 + cell_h - 33), f"B {pb['tilt_deg']}° 残差 {db:+.1f}mm", fill=(180, 35, 35) if db < -0.1 else (28, 120, 72), font=f_small)
            draw.text((x0 + 206, y0 + cell_h - 18), f"建议偏移 {pb['recommended_support_offset']['along_normal_m']*1000:+.1f}mm", fill=(0, 120, 165), font=f_small)
            draw.rectangle([x0, y0, x0 + cell_w, y0 + cell_h], outline=(160, 174, 192), width=1)

    img.save(out_dir / "slope_grounding_compare.png")
    raw.unlink(missing_ok=True)


def _draw_topdown_schematic(draw: ImageDraw.ImageDraw, box: tuple[int, int, int, int], data: dict) -> None:
    x0, y0, x1, y1 = box
    f_h = _load_font(15, bold=True)
    f_m = _load_font(12)
    f_s = _load_font(11)
    draw.rectangle([x0, y0, x1, y1], fill=(252, 253, 255), outline=(160, 174, 192), width=1)
    draw.text((x0 + 16, y0 + 12), "俯视尺度与净空示意图（右行 whut，假设路宽 7.0 m，原间距 3.8 m / 收窄 0.28 m）", fill=(24, 34, 48), font=f_h)

    rh = data["works_analysis"]["right_hand"]
    cl = rh["models"]["original_a"]["clearance_m"]
    curb_z = cl["curb_inset_m"]  # +1.12
    lane_mid_z = curb_z - cl["assumed_road_width_m"] * 0.5  # -2.38 (road centerline)
    opp_z = -(cl["assumed_road_width_m"] - curb_z)  # -5.88 (opposite curb)

    # Strict 1:1 equal metric scale (px/m identical on X and Z!) so shapes & angles are true
    wx0, wx1 = -1.2, 13.0
    wz0, wz1 = opp_z - 0.35, curb_z + 0.55
    avail_w = (x1 - 24) - (x0 + 36)
    avail_h = 262
    scale = min(avail_w / (wx1 - wx0), avail_h / (wz1 - wz0))
    plot_w = (wx1 - wx0) * scale
    plot_h = (wz1 - wz0) * scale
    px0 = x0 + 36 + (avail_w - plot_w) * 0.5
    py0 = y0 + 46 + (avail_h - plot_h) * 0.5
    px1 = px0 + plot_w
    py1 = py0 + plot_h

    def to_px(wx: float, wz: float) -> tuple[float, float]:
        return (px0 + (wx - wx0) * scale, py0 + (wz - wz0) * scale)

    # Road surface & curb
    r_tl = to_px(wx0, opp_z)
    r_br = to_px(wx1, curb_z)
    draw.rectangle([r_tl[0], r_tl[1], r_br[0], r_br[1]], fill=(225, 231, 238), outline=(100, 116, 139), width=1)
    c_br = to_px(wx1, wz1)
    draw.rectangle([r_tl[0], r_br[1], c_br[0], c_br[1]], fill=(204, 198, 186))
    # Road centerline (yellow dashed)
    for x in [-1, 1, 3, 5, 7, 9, 11]:
        p1, p2 = to_px(x, lane_mid_z), to_px(x + 1.1, lane_mid_z)
        draw.line([p1, p2], fill=(214, 165, 30), width=2)

    # Along-travel knocked footprint (blue outline)
    ka = rh["models"]["original_a"]["knocked_k1_aabb_along_travel"]
    a0, a1 = to_px(ka["min"][0], ka["min"][2]), to_px(ka["max"][0], ka["max"][2])
    draw.rectangle([a0[0], a0[1], a1[0], a1[1]], outline=(0, 128, 178), width=2)
    draw.text((a0[0] + 4, a1[1] + 3), "沿车流(+X)倒地包络", fill=(0, 110, 155), font=f_s)

    # Standing cones & roadward knocked k=1
    for c in rh["cones"]:
        if c["encounterIndex"] == 1:
            kr = rh["models"]["original_a"]["knocked_k1_aabb_roadward"]
            b0, b1 = to_px(kr["min"][0], kr["min"][2]), to_px(kr["max"][0], kr["max"][2])
            draw.rectangle([b0[0], b0[1], b1[0], b1[1]], fill=(255, 130, 56), outline=(165, 42, 12), width=2)
            draw.text((b0[0] - 88, (b0[1] + b1[1]) * 0.5 - 7), "k=1 向路中侧倒", fill=(140, 36, 8), font=f_s)
        else:
            b0, b1 = to_px(c["x"] - 0.27, c["z"] - 0.27), to_px(c["x"] + 0.27, c["z"] + 0.27)
            draw.rectangle([b0[0], b0[1], b1[0], b1[1]], fill=(255, 106, 21), outline=(45, 52, 62), width=2)
            draw.text((b0[0] - 2, b1[1] + 3), f"k={c['encounterIndex']}", fill=(24, 34, 48), font=f_s)

    # Clearance lines: (1) k=1 to road centerline (2) k=1 to opposite curb
    kr = rh["models"]["original_a"]["knocked_k1_aabb_roadward"]
    cx = (kr["min"][0] + kr["max"][0]) * 0.5
    lp_mid0, lp_mid1 = to_px(cx, lane_mid_z), to_px(cx, kr["min"][2])
    draw.line([lp_mid0, lp_mid1], fill=(210, 120, 0), width=3)
    draw.text((lp_mid0[0] + 6, (lp_mid0[1] + lp_mid1[1]) * 0.5 - 7), f"距中线 {cl['knocked_k1_roadward_to_centerline_m']:.2f} m", fill=(175, 92, 0), font=f_m)

    lp_opp0, lp_opp1 = to_px(cx - 0.65, opp_z), to_px(cx - 0.65, kr["min"][2])
    draw.line([lp_opp0, lp_opp1], fill=(20, 130, 72), width=3)
    draw.text((lp_opp0[0] + 6, (lp_opp0[1] + lp_opp1[1]) * 0.5 - 7), f"距对缘 {cl['knocked_k1_roadward_to_opposite_curb_m']:.2f} m", fill=(16, 110, 60), font=f_m)

    draw.text((px0 + 4, py0 + 4), "对侧路缘 (Z = -5.88 m, 路宽 7.0 m · 1:1 等比例)", fill=(70, 82, 98), font=f_s)
    draw.text((px0 + 4, r_br[1] + 2), "本侧路缘 / 人行道 (curbInset = 1.12 m, traffic.cpp:378)", fill=(70, 62, 52), font=f_s)

    # Numeric summary lines
    sy = y0 + 322
    lines = [
        f"• 锥桶向路中侧倒占用：原底面中心起 {cl['k1_roadward_extent_from_center_m']:.3f} m（较直立多占 +{cl['extra_lane_encroachment_vs_standing_m']:.3f} m）",
        f"• 距道路中心线：k=1 直立 {cl['standing_to_centerline_m']:.3f} m → k=1 侧倒 {cl['knocked_k1_roadward_to_centerline_m']:.3f} m",
        f"• 距对侧路缘净余：k=1 直立 {cl['standing_to_opposite_curb_m']:.3f} m → k=1 侧倒 {cl['knocked_k1_roadward_to_opposite_curb_m']:.3f} m（左行镜像一致）",
        f"• 沿车流 +X 倒地纵隙：距 k=0 为 {cl['knocked_k1_along_travel_gap_to_k0_m']:.3f} m｜距 k=2 为 {cl['knocked_k1_along_travel_gap_to_k2_m']:.3f} m（非动力学仿真）",
    ]
    for i, txt in enumerate(lines):
        draw.text((x0 + 18, sy + i * 26), txt, fill=(40, 52, 68), font=f_m)


def _annotate_works_sheet(out_dir: Path, data: dict) -> None:
    raw = out_dir / "works_knockdown_raw.ppm"
    img = Image.open(raw).convert("RGB")
    draw = ImageDraw.Draw(img)
    f_title = _load_font(22, bold=True)
    f_sub = _load_font(13)
    f_lbl = _load_font(13, bold=True)

    w, _ = img.size
    draw.rectangle([0, 0, w, 68], fill=(26, 36, 51))
    draw.text((16, 10), "左右行四桶施工阵列一只倒地对照（原施工间距 3.8 m / 收窄 0.28 m / 3P 骑行视角）", fill=(244, 247, 251), font=f_title)
    draw.text(
        (16, 42),
        "离线几何姿态与视角示意（非游戏实拍 / 非动力学仿真）｜3P 相机取自 camera.cpp (d=6.3m, h=3.05m, shoulder=0.94m, fov=0.96rad)｜绿虚线=配置高度 0.90 m",
        fill=(255, 198, 140),
        font=f_sub,
    )

    pw, ph, pad_top, gap = 800, 450, 72, 14
    labels = [
        (0, 0, "右行四桶 (whut) · A 正式原件 (vehicles.fzms#30) · k=1 向路中(-Z)侧倒"),
        (1, 0, "右行四桶 (whut) · B 离线候选 (cone-candidate.mjs) · k=1 向路中(-Z)侧倒"),
        (0, 1, "左行四桶 (bloomsbury) · A 正式原件 (镜像) · k=1 向路中(+Z)侧倒"),
    ]
    for col, row, txt in labels:
        x0 = gap + col * (pw + gap)
        y0 = pad_top + gap + row * (ph + gap)
        draw.rectangle([x0, y0, x0 + pw, y0 + 26], fill=(26, 36, 51))
        draw.text((x0 + 10, y0 + 5), txt, fill=(242, 246, 250), font=f_lbl)
        draw.rectangle([x0, y0, x0 + pw, y0 + ph], outline=(160, 174, 192), width=1)

    bx0 = gap + pw + gap
    by0 = pad_top + gap + ph + gap
    _draw_topdown_schematic(draw, (bx0, by0, bx0 + pw, by0 + ph), data)

    img.save(out_dir / "works_knockdown_rh_lh.png")
    raw.unlink(missing_ok=True)


def _annotate_distance_sheet(out_dir: Path, data: dict) -> None:
    raw = out_dir / "rider_distance_raw.ppm"
    img = Image.open(raw).convert("RGB")
    draw = ImageDraw.Draw(img)
    f_title = _load_font(22, bold=True)
    f_sub = _load_font(13)
    f_lbl = _load_font(12, bold=True)
    f_s = _load_font(11)

    w, _ = img.size
    draw.rectangle([0, 0, w, 68], fill=(26, 36, 51))
    draw.text((16, 10), "骑行视角连续近 / 中 / 远距离与斜向 15° 接近对照（A vs B · 16:9 比例）", fill=(244, 247, 251), font=f_title)
    draw.text(
        (16, 42),
        "离线几何姿态与视角示意（非游戏实拍 / 非动力学仿真）｜3P fov=0.96rad (55.0°)｜1P eye_h=1.78m fov=1.02rad (58.4°)｜按 1280×720 折算投影框高度与重叠率，非像素遮挡率",
        fill=(255, 198, 140),
        font=f_sub,
    )

    cw, ch, pad_top, gap = 480, 270, 72, 10
    views = [
        ("near_6m_3p", "近距 6m (3P)"),
        ("mid_14m_3p", "中距 14m (3P)"),
        ("far_28m_3p", "远距 28m (3P)"),
        ("oblique_10m_1p", "斜向 15° / 10m (1P)"),
    ]
    rows = [("original_a", "A 正式原件"), ("candidate_b", "B 离线候选")]
    for r, (mk, mlabel) in enumerate(rows):
        vm = data["works_analysis"]["right_hand"]["models"][mk]["views"]
        for c, (vid, vlabel) in enumerate(views):
            x0 = gap + c * (cw + gap)
            y0 = pad_top + gap + r * (ch + gap)
            info = vm[vid]
            b1 = info["cones_screen"][1]
            b2 = info["cones_screen"][2]
            h1 = b1["h_px"] if b1 else 0
            h2 = b2["h_px"] if b2 else 0
            draw.rectangle([x0, y0, x0 + cw, y0 + 24], fill=(26, 36, 51))
            draw.text((x0 + 8, y0 + 4), f"{mlabel} · {vlabel}", fill=(242, 246, 250), font=f_lbl)
            draw.rectangle([x0, y0 + ch - 22, x0 + cw, y0 + ch], fill=(248, 250, 252))
            draw.text(
                (x0 + 8, y0 + ch - 19),
                f"k=1(倒)高 {h1:.1f}px | k=2 高 {h2:.1f}px | 框1叠2 {info['k1_overlap_over_k2']*100:.0f}% | 框0叠1 {info['k0_overlap_over_k1']*100:.0f}%",
                fill=(38, 52, 70),
                font=f_s,
            )
            draw.rectangle([x0, y0, x0 + cw, y0 + ch], outline=(160, 174, 192), width=1)

    img.save(out_dir / "rider_distance_oblique.png")
    raw.unlink(missing_ok=True)


def main() -> int:
    parser = argparse.ArgumentParser(description="Run ENV-2B-G1 isolated cone pose review.")
    parser.add_argument("--out-dir", help="Optional empty subdirectory strictly under build/whut-art-preview/")
    args = parser.parse_args()

    out_dir = _check_safe_out_dir(args.out_dir)
    log_lines: list[str] = [f"ENV-2B-G1 out_dir={out_dir}\n"]
    print(f"[OUT] {out_dir}", flush=True)

    try:
        _run_cmd(["node", str(REPO_ROOT / "tools/whut-art-lab/cone-study/verify-cone.test.mjs")], "existing verify-cone.test.mjs", log_lines)
        _run_cmd(["node", "--test", str(HERE / "pose-geometry.test.mjs")], "new pose-geometry.test.mjs", log_lines)
        _run_cmd(["node", "--test", str(HERE / "works.test.mjs")], "works.test.mjs", log_lines)
        _run_cmd(["node", str(HERE / "generate-sweep.mjs"), "--out-dir", str(out_dir)], "generate-sweep.mjs", log_lines)
        _run_cmd(["node", str(HERE / "render-pose-review.mjs"), "--out-dir", str(out_dir)], "render-pose-review.mjs", log_lines)

        data = json.loads((out_dir / "pose_sweep.json").read_text(encoding="utf-8"))
        _annotate_slope_sheet(out_dir, data)
        _annotate_works_sheet(out_dir, data)
        _annotate_distance_sheet(out_dir, data)
        log_lines.append("[PIL] Annotated 3 PNG sheets successfully.\n")

        _run_cmd(["node", str(HERE / "build-viewer.mjs"), "--out-dir", str(out_dir)], "build-viewer.mjs", log_lines)
    except Exception as exc:
        log_lines.append(f"[FAILED] {exc}\n")
        (out_dir / "run_log.txt").write_text("".join(log_lines), encoding="utf-8")
        print(f"[FAILED] {exc} (evidence preserved at {out_dir})", file=sys.stderr)
        return 1

    (out_dir / "run_log.txt").write_text("".join(log_lines), encoding="utf-8")
    print(f"[OK] Offline review package ready: {out_dir / 'index.html'}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
