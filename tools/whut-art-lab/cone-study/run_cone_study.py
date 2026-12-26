#!/usr/bin/env python3
"""Run the offline construction cone A/B study into a fresh unique directory.

Outputs:
- cone_report.json, handoff.md, cones_mesh.json
- compare/<shot>.png (side-by-side A vs B comparisons with headers & metrics)
- compare/overview_grid.png (2x2 contact sheet)
- index.html (self-contained offline viewer with comparison gallery, handoff table,
  and interactive Canvas2D orbit turntable of A vs B)
"""
from __future__ import annotations

import argparse
import html
import json
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[3]
PREVIEW_ROOT = ROOT / "build/whut-art-preview"
STUDY_DIR = Path(__file__).resolve().parent
if str(STUDY_DIR) not in sys.path:
    sys.path.insert(0, str(STUDY_DIR))
from path_safety import (  # noqa: E402
    check_no_reparse_in_path,
    is_reparse_or_symlink,
    make_unique_subdir,
    validate_out_dir,
)


def make_unique_out_dir() -> Path:
    return make_unique_subdir(PREVIEW_ROOT, "cone-study")


def load_font(size: int):
    for candidate in (
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/msyhbd.ttc",
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/arial.ttf",
    ):
        p = Path(candidate)
        if p.is_file():
            try:
                return ImageFont.truetype(str(p), size)
            except OSError:
                pass
    return ImageFont.load_default()


def compose_pair(ppm_a: Path, ppm_b: Path, dst: Path, title: str, a_info: dict, b_info: dict):
    im_a = Image.open(ppm_a).convert("RGB")
    im_b = Image.open(ppm_b).convert("RGB")
    w, h = im_a.size
    header_h = 54
    footer_h = 26
    canvas = Image.new("RGB", (w * 2, h + header_h + footer_h), (20, 24, 29))
    canvas.paste(im_a, (0, header_h))
    canvas.paste(im_b, (w, header_h))
    draw = ImageDraw.Draw(canvas)
    f_title = load_font(16)
    f_sub = load_font(13)

    draw.text((14, 7), f"A · 原件 emitCampusSignal  ({a_info['triangle_count']} 面 / {a_info['vertex_count']} 顶点)", fill=(230, 232, 238), font=f_title)
    draw.text((w + 14, 7), f"B · 候选 ConeCandidate  ({b_info['triangle_count']} 面 / {b_info['vertex_count']} 顶点)", fill=(116, 238, 190), font=f_title)
    draw.text((14, 30), f"{title}", fill=(176, 186, 198), font=f_sub)
    draw.text((w + 14, 30), f"{title}   |   1 批次 / 0 贴图 / 0 新着色器", fill=(176, 206, 194), font=f_sub)
    draw.line([(w, 0), (w, h + header_h)], fill=(235, 240, 245), width=2)
    draw.line([(0, header_h), (w * 2, header_h)], fill=(65, 76, 88), width=1)
    draw.line([(0, h + header_h), (w * 2, h + header_h)], fill=(65, 76, 88), width=1)

    footer_txt = (
        f"离线刚体姿态示意（非物理仿真 / 非客户端碰撞实测）  |  "
        f"A 侧躺倾角 {a_info['poses']['side_lying']['tilt_deg']}° 接触误差 {a_info['poses']['side_lying']['contact_error_m']}m  |  "
        f"B 侧躺倾角 {b_info['poses']['side_lying']['tilt_deg']}° 接触误差 {b_info['poses']['side_lying']['contact_error_m']}m"
    )
    draw.text((14, h + header_h + 5), footer_txt, fill=(168, 178, 190), font=f_sub)
    dst.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(dst)


def compose_overview(compare_dir: Path, names: list[str], dst: Path):
    imgs = [Image.open(compare_dir / f"{n}.png").convert("RGB") for n in names]
    tw, th = 720, int(imgs[0].size[1] * (720 / imgs[0].size[0]))
    grid = Image.new("RGB", (tw * 2 + 12, th * 2 + 12), (12, 15, 19))
    positions = [(0, 0), (tw + 12, 0), (0, th + 12), (tw + 12, th + 12)]
    for im, (x, y) in zip(imgs, positions):
        grid.paste(im.resize((tw, th), Image.Resampling.LANCZOS), (x, y))
    grid.save(dst)


def build_html(out_dir: Path, report: dict, manifest: list[dict], mesh_data: dict):
    a = report["original_a"]
    b = report["candidate_b"]
    disc = report["source_discrepancies"]
    cards = []
    for item in manifest:
        img_rel = f"compare/{item['name']}.png"
        cards.append(
            f'<figure class="card"><figcaption>{html.escape(item["title"])}</figcaption>'
            f'<a href="{img_rel}" target="_blank"><img src="{img_rel}" alt="{html.escape(item["title"])}" loading="lazy"></a></figure>'
        )
    # Compact mesh payload for interactive offline Canvas2D turntable
    slim_mesh = {}
    for key in ("original_a", "candidate_b"):
        m = mesh_data[key]
        slim_mesh[key] = {
            "v": [round(x, 4) for x in m["vertices"]],
            "i": m["indices"],
            "p": {
                pn: {"ang": round(pv["angle_rad"], 5), "piv": pv["pivot"], "oy": round(pv["offset_y"], 5)}
                for pn, pv in m["poses"].items()
            },
        }
    mesh_json = json.dumps(slim_mesh, separators=(",", ":"))
    rh_str = " → ".join(f"({p['x']}, {p['z']})" for p in report["works_arrays"]["right_hand"]["array"])
    lh_str = " → ".join(f"({p['x']}, {p['z']})" for p in report["works_arrays"]["left_hand"]["array"])
    page = f"""<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<title>FORZERO 2 · 施工锥桶离线样件对照 (A vs B)</title>
<style>
  :root {{ color-scheme: dark; }}
  body {{ margin:0; font-family:"Microsoft YaHei","PingFang SC",system-ui,sans-serif; background:#12161b; color:#e6ebf0; }}
  header {{ padding:20px 28px; border-bottom:1px solid #2a333d; background:#181d24; }}
  h1 {{ margin:0 0 6px; font-size:20px; }}
  .warn {{ display:inline-block; margin-top:6px; padding:4px 10px; border-radius:4px; background:#3a2c15; color:#ffd07a; font-size:12px; }}
  main {{ max-width:1480px; margin:0 auto; padding:20px 28px 60px; }}
  table {{ width:100%; border-collapse:collapse; margin:12px 0 24px; font-size:13px; background:#181e25; }}
  th, td {{ border:1px solid #2c3642; padding:8px 10px; text-align:left; }}
  th {{ background:#202833; color:#c8d4e3; }}
  .grid {{ display:grid; grid-template-columns:1fr; gap:18px; }}
  .card {{ margin:0; background:#181e25; border:1px solid #2c3642; border-radius:6px; overflow:hidden; }}
  .card figcaption {{ padding:8px 12px; font-size:13px; color:#c8d4e3; border-bottom:1px solid #2c3642; }}
  .card img {{ width:100%; height:auto; display:block; }}
  .turntable {{ background:#181e25; border:1px solid #2c3642; border-radius:6px; padding:14px; margin-bottom:22px; }}
  .controls {{ display:flex; gap:12px; align-items:center; flex-wrap:wrap; margin-bottom:10px; font-size:13px; }}
  canvas {{ width:100%; max-width:1040px; height:360px; display:block; background:#0f1318; border:1px solid #2c3642; border-radius:4px; cursor:grab; }}
  button, select {{ background:#26303c; color:#e6ebf0; border:1px solid #3c4a5c; border-radius:4px; padding:5px 10px; cursor:pointer; }}
  code {{ background:#232c37; padding:1px 5px; border-radius:3px; }}
</style>
</head>
<body>
<header>
  <h1>FORZERO 2 · 施工锥桶离线样件对照（原件 A vs 候选 B）</h1>
  <div class="warn">离线刚体几何样件与姿态示意 — 非物理仿真 / 非客户端碰撞实测 / 未接入正式版本</div>
</header>
<main>
  <h2>一、交互式离线转台预览（拖拽旋转角度）</h2>
  <section class="turntable">
    <div class="controls">
      <label>姿态：
        <select id="poseSel">
          <option value="upright">直立 (0°)</option>
          <option value="tipping">倾倒中间姿态示意 (38°)</option>
          <option value="side_lying">侧躺姿态示意</option>
        </select>
      </label>
      <button id="resetCam">重置视角</button>
      <span id="angleReadout">yaw=40° pitch=22°</span>
    </div>
    <canvas id="cv" width="1040" height="360"></canvas>
  </section>

  <h2>二、A / B 几何与源数据差异摘要</h2>
  <table>
    <tr><th>属性</th><th>A · 原件 emitCampusSignal</th><th>B · 候选 emitConstructionConeCandidate</th></tr>
    <tr><td>三角面 / 顶点</td><td>{a['triangle_count']} / {a['vertex_count']}</td><td>{b['triangle_count']} / {b['vertex_count']}（+{b['triangle_count']-a['triangle_count']} 面）</td></tr>
    <tr><td>实测包围盒 (m)</td><td>{a['aabb']['size']}</td><td>{b['aabb']['size']}</td></tr>
    <tr><td>底座中心 / 尺寸 (y=0)</td><td>{a['base_footprint_at_y0']['center']} / {a['base_footprint_at_y0']['width_x']}×{a['base_footprint_at_y0']['depth_z']} m</td><td>{b['base_footprint_at_y0']['center']} / {b['base_footprint_at_y0']['width_x']}×{b['base_footprint_at_y0']['depth_z']} m</td></tr>
    <tr><td>材质 / 批次 / 贴图</td><td>1 批次纯顶点色，0 贴图</td><td>1 批次纯顶点色，0 贴图</td></tr>
    <tr><td>侧躺倾角 / 接地点数 / 误差</td><td>{a['poses']['side_lying']['tilt_deg']}° / {a['poses']['side_lying']['contact_count']} 点 / {a['poses']['side_lying']['contact_error_m']} m</td><td>{b['poses']['side_lying']['tilt_deg']}° / {b['poses']['side_lying']['contact_count']} 点 / {b['poses']['side_lying']['contact_error_m']} m</td></tr>
    <tr><td>几何与尺寸检查</td><td>非有限={a['non_finite_values']} 退化={a['degenerate_triangles']} 绕序错误={a['winding_mismatch_triangles']} 尺寸错误={len(a['dimension_errors'])}</td><td>非有限={b['non_finite_values']} 退化={b['degenerate_triangles']} 绕序错误={b['winding_mismatch_triangles']} 尺寸错误={len(b['dimension_errors'])}</td></tr>
    <tr><td>法线偏差审计（最大角）</td><td>面-顶点 {a['max_face_vertex_normal_dev_deg']}°</td><td>平面/顶口内壁 {b['max_flat_face_normal_dev_deg']}° / 底裙同平面差 {b['max_coplanar_skirt_normal_diff_deg']}° / 锥身 {b['max_face_vertex_normal_dev_deg']}°</td></tr>
  </table>
  <table>
    <tr><th>只读源数据差异与收窄阵列</th><th>实测值</th></tr>
    <tr><td>运行时碰撞盒 vs 视觉高</td><td>碰撞 {disc['runtime_box_half_l']*2}×{disc['runtime_box_half_w']*2}×{disc['runtime_box_height_m']} m vs 视觉高 {a['aabb']['size'][1]} m（差 +{disc['runtime_height_minus_visual_m']} m）</td></tr>
    <tr><td>运行时 Y 抬高 / 默认质量</td><td>p.y += {disc['runtime_traffic_y_offset_m']} m / <code>mass("cone")</code> 落入默认 {disc['traffic_contact_default_mass_for_cone']}</td></tr>
    <tr><td>赛事定时施工 / 编辑器锥桶</td><td>比赛跳过定时施工锥桶；编辑器 <code>cone</code> 不共用实现（{disc['editor_scenery_cone_visual_size_m']} m）</td></tr>
    <tr><td>右行四锥阵列（+X前进）</td><td><code>{html.escape(rh_str)}</code>（向路中 -Z 收窄）</td></tr>
    <tr><td>左行镜像四锥阵列</td><td><code>{html.escape(lh_str)}</code>（向路中 +Z 收窄）</td></tr>
  </table>

  <h2>三、同机位 A / B 对照图集</h2>
  <div class="grid">
    {''.join(cards)}
  </div>
</main>
<script>
const MESH = {mesh_json};
const cv = document.getElementById('cv');
const ctx = cv.getContext('2d');
const poseSel = document.getElementById('poseSel');
const readout = document.getElementById('angleReadout');
let yaw = 0.70, pitch = 0.38, drag = false, lx = 0, ly = 0;

function xformPt(v, o, pose) {{
  const x = v[o], y = v[o+1], z = v[o+2];
  const c = Math.cos(pose.ang), s = Math.sin(pose.ang);
  const dx = x - pose.piv[0], dy = y - pose.piv[1];
  return [pose.piv[0] + dx*c + dy*s, pose.piv[1] - dx*s + dy*c + pose.oy, z];
}}
function renderHalf(mesh, poseName, ox, w, h, label) {{
  const pose = mesh.p[poseName];
  const target = poseName === 'side_lying' ? [0.42, 0.24, 0] : [0.06, 0.42, 0];
  const dist = 2.05;
  const eye = [
    target[0] + Math.cos(pitch)*Math.sin(yaw)*dist,
    target[1] + Math.sin(pitch)*dist,
    target[2] + Math.cos(pitch)*Math.cos(yaw)*dist,
  ];
  const sub = (a,b) => [a[0]-b[0],a[1]-b[1],a[2]-b[2]];
  const dot = (a,b) => a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
  const cr = (a,b) => [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
  const nr = (a) => {{ const l=Math.hypot(a[0],a[1],a[2])||1; return [a[0]/l,a[1]/l,a[2]/l]; }};
  const fwd = nr(sub(target, eye)), right = nr(cr(fwd, [0,1,0])), up = cr(right, fwd);
  const sun = nr([0.62, 0.72, 0.34]);
  const proj = (p) => {{
    const r = sub(p, eye), z = dot(r, fwd);
    if (z <= 0.05) return null;
    const f = 1.65 * (h * 0.5);
    return [ox + w*0.5 + dot(r, right)/z*f, h*0.5 - dot(r, up)/z*f, z];
  }};
  // Draw ground grid
  ctx.strokeStyle = '#242c36'; ctx.lineWidth = 1;
  for (let k = -2; k <= 2; k++) {{
    const a = proj([k*0.4,0,-0.8]), b = proj([k*0.4,0,0.8]);
    if (a && b) {{ ctx.beginPath(); ctx.moveTo(a[0],a[1]); ctx.lineTo(b[0],b[1]); ctx.stroke(); }}
    const c = proj([-0.8,0,k*0.4]), d = proj([0.8,0,k*0.4]);
    if (c && d) {{ ctx.beginPath(); ctx.moveTo(c[0],c[1]); ctx.lineTo(d[0],d[1]); ctx.stroke(); }}
  }}
  const tris = [];
  const vs = mesh.v, idx = mesh.i;
  for (let t = 0; t < idx.length; t += 3) {{
    const a = xformPt(vs, idx[t]*11, pose), b = xformPt(vs, idx[t+1]*11, pose), c = xformPt(vs, idx[t+2]*11, pose);
    const fn = cr(sub(b,a), sub(c,a));
    if (dot(fn, sub(eye, a)) <= 0) continue;
    const pa = proj(a), pb = proj(b), pc = proj(c);
    if (!pa || !pb || !pc) continue;
    const n = nr(fn);
    const lum = 0.36 + 0.68 * Math.max(0, dot(n, sun));
    const io = idx[t]*11;
    const r = Math.min(255, Math.round(vs[io+6]*255*lum));
    const g = Math.min(255, Math.round(vs[io+7]*255*lum));
    const bl = Math.min(255, Math.round(vs[io+8]*255*lum));
    tris.push({{ z: (pa[2]+pb[2]+pc[2])/3, pa, pb, pc, col: `rgb(${{r}},${{g}},${{bl}})` }});
  }}
  tris.sort((p,q) => q.z - p.z);
  for (const tr of tris) {{
    ctx.fillStyle = tr.col; ctx.strokeStyle = tr.col; ctx.lineWidth = 0.6;
    ctx.beginPath(); ctx.moveTo(tr.pa[0], tr.pa[1]); ctx.lineTo(tr.pb[0], tr.pb[1]); ctx.lineTo(tr.pc[0], tr.pc[1]); ctx.closePath();
    ctx.fill(); ctx.stroke();
  }}
  ctx.fillStyle = '#c8d4e3'; ctx.font = '13px Microsoft YaHei,sans-serif';
  ctx.fillText(label, ox + 12, 22);
}}
function draw() {{
  ctx.fillStyle = '#0f1318'; ctx.fillRect(0, 0, cv.width, cv.height);
  renderHalf(MESH.original_a, poseSel.value, 0, cv.width/2, cv.height, 'A · 原件 emitCampusSignal');
  renderHalf(MESH.candidate_b, poseSel.value, cv.width/2, cv.width/2, cv.height, 'B · 候选 Candidate');
  ctx.strokeStyle = '#3b4858'; ctx.lineWidth = 2;
  ctx.beginPath(); ctx.moveTo(cv.width/2, 0); ctx.lineTo(cv.width/2, cv.height); ctx.stroke();
  readout.textContent = `yaw=${{Math.round(yaw*180/Math.PI)}}° pitch=${{Math.round(pitch*180/Math.PI)}}°`;
}}
cv.addEventListener('pointerdown', e => {{ drag = true; lx = e.clientX; ly = e.clientY; cv.setPointerCapture(e.pointerId); }});
cv.addEventListener('pointerup', () => drag = false);
cv.addEventListener('pointermove', e => {{
  if (!drag) return;
  yaw -= (e.clientX - lx) * 0.012;
  pitch = Math.max(-0.45, Math.min(1.45, pitch + (e.clientY - ly) * 0.012));
  lx = e.clientX; ly = e.clientY;
  draw();
}});
poseSel.addEventListener('change', draw);
document.getElementById('resetCam').addEventListener('click', () => {{ yaw = 0.70; pitch = 0.38; draw(); }});
draw();
</script>
</body>
</html>
"""
    (out_dir / "index.html").write_text(page, encoding="utf8")


def main():
    ap = argparse.ArgumentParser(description="Run offline construction cone A/B art study.")
    ap.add_argument("--out-dir", type=Path, default=None)
    args = ap.parse_args()

    try:
        out_dir = validate_out_dir(
            args.out_dir,
            preview_root=PREVIEW_ROOT,
            unique_prefix="cone-study",
            require_under_preview_root=False,
            create=False,
        )
    except (RuntimeError, OSError) as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1

    node_exe = shutil.which("node")
    if not node_exe:
        print("[FAIL] node not found on PATH", file=sys.stderr)
        return 1

    out_dir.mkdir(parents=True, exist_ok=True)
    print(f"[OUT_DIR] {out_dir}", flush=True)

    for label, script in [
        ("verify-cone", STUDY_DIR / "verify-cone.mjs"),
        ("render-cone-study", STUDY_DIR / "render-cone-study.mjs"),
    ]:
        print(f"[RUN] {label}", flush=True)
        res = subprocess.run([node_exe, str(script), "--out-dir", str(out_dir)], cwd=ROOT, text=True)
        if res.returncode != 0:
            print(f"[FAIL] {label} exited {res.returncode}", file=sys.stderr)
            return 1

    report = json.loads((out_dir / "cone_report.json").read_text(encoding="utf8"))
    manifest = json.loads((out_dir / "raw/manifest.json").read_text(encoding="utf8"))
    mesh_data = json.loads((out_dir / "cones_mesh.json").read_text(encoding="utf8"))
    cmp_dir = out_dir / "compare"
    for item in manifest:
        compose_pair(
            out_dir / "raw" / item["fileA"],
            out_dir / "raw" / item["fileB"],
            cmp_dir / f"{item['name']}.png",
            item["title"],
            report["original_a"],
            report["candidate_b"],
        )
    compose_overview(
        cmp_dir,
        ["closeup_upright", "underside_contact", "row_4cones_upright", "rider_approach"],
        cmp_dir / "overview_grid.png",
    )
    build_html(out_dir, report, manifest, mesh_data)
    print(f"[DONE] index.html: {out_dir / 'index.html'}")
    print(f"[DONE] handoff.md: {out_dir / 'handoff.md'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
