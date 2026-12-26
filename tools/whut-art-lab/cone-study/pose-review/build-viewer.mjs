// @ts-check
/**
 * Build a self-contained offline interactive HTML viewer (zero CDN / zero network)
 * from the exact pose_sweep.json and A/B cone meshes.
 *
 * Usage: node build-viewer.mjs --out-dir <dir>
 */
import { readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { loadConeModels } from './load-cones.mjs';
import { parseOutDirArgs } from '../cli-args.mjs';

function parseArgs() {
  return parseOutDirArgs('build-viewer.mjs');
}

function packMeshCompact(m) {
  const verts = [];
  for (let i = 0; i < m.vertices.length; i++) {
    // Keep the same vertex positions as the exported contact sweep.
    verts.push(i % m.stride < 3 ? m.vertices[i] : Math.round(m.vertices[i] * 100000) / 100000);
  }
  return {
    id: m.id,
    label: m.label,
    stride: m.stride,
    vertexCount: m.vertexCount,
    triangleCount: m.triangleCount,
    vertices: verts,
    indices: Array.from(m.indices),
  };
}

function buildHtml(embeddedData) {
  const jsonPayload = JSON.stringify(embeddedData).replaceAll('</script>', '<\\/script>');
  return `<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>ENV-2B-G1 · 施工锥桶接地与骑行视角离线回看</title>
<style>
  :root {
    --bg: #eef2f6;
    --card: #ffffff;
    --ink: #182230;
    --muted: #5a6a7e;
    --line: #d4dce6;
    --accent: #e86212;
    --cyan: #0088b8;
    --red: #c92a2a;
    --green: #1d8a4e;
    --amber: #c77700;
  }
  * { box-sizing: border-box; }
  body {
    margin: 0; font-family: "Microsoft YaHei", "Segoe UI", sans-serif;
    background: var(--bg); color: var(--ink); font-size: 13px;
  }
  header {
    background: #1a2433; color: #f4f7fb; padding: 12px 20px;
    display: flex; align-items: center; justify-content: space-between; gap: 16px;
    border-bottom: 3px solid var(--accent);
  }
  header h1 { margin: 0; font-size: 16px; font-weight: 600; }
  .badge {
    background: #3a2314; color: #ffb37e; border: 1px solid #d46b27;
    padding: 3px 9px; border-radius: 4px; font-size: 11px; white-space: nowrap;
  }
  .tabs {
    display: flex; gap: 2px; background: #dfe6ee; padding: 8px 20px 0;
    border-bottom: 1px solid var(--line);
  }
  .tab {
    border: 1px solid transparent; border-bottom: none; background: transparent;
    padding: 8px 16px; cursor: pointer; font-weight: 600; color: var(--muted);
    border-radius: 6px 6px 0 0; font-size: 13px;
  }
  .tab.active {
    background: var(--card); color: var(--ink); border-color: var(--line);
    position: relative; top: 1px;
  }
  .pane { display: none; padding: 14px 20px 24px; }
  .pane.active { display: block; }
  .layout {
    display: grid; grid-template-columns: 330px 1fr; gap: 14px; align-items: start;
  }
  .card {
    background: var(--card); border: 1px solid var(--line); border-radius: 8px;
    padding: 12px; box-shadow: 0 1px 2px rgba(20,30,45,.04);
  }
  .group { margin-bottom: 11px; padding-bottom: 10px; border-bottom: 1px solid #edf1f5; }
  .group:last-child { margin-bottom: 0; padding-bottom: 0; border-bottom: none; }
  .label { font-size: 11px; font-weight: 700; color: var(--muted); margin-bottom: 6px; text-transform: uppercase; }
  .btn-row { display: flex; flex-wrap: wrap; gap: 5px; }
  button.opt {
    padding: 5px 9px; font-size: 12px; border: 1px solid #c6d0dc;
    background: #f8fafc; color: var(--ink); border-radius: 4px; cursor: pointer;
  }
  button.opt.active { background: #1a2433; color: #fff; border-color: #1a2433; }
  button.opt.warn.active { background: var(--red); border-color: var(--red); color: #fff; }
  button.opt.ok.active { background: var(--cyan); border-color: var(--cyan); color: #fff; }
  select {
    width: 100%; padding: 6px 8px; border: 1px solid #c6d0dc; border-radius: 4px;
    background: #fff; color: var(--ink); font-size: 12px;
  }
  input[type=range] { width: 100%; accent-color: var(--accent); }
  .checks label { display: flex; align-items: center; gap: 6px; margin: 4px 0; cursor: pointer; font-size: 12px; }
  .canvas-wrap {
    position: relative; background: #dde5ef; border: 1px solid var(--line);
    border-radius: 8px; overflow: hidden;
  }
  canvas { display: block; width: 100%; height: 540px; cursor: grab; }
  canvas:active { cursor: grabbing; }
  .overlay-hint {
    position: absolute; left: 10px; top: 8px; font-size: 11px;
    background: rgba(255,255,255,.86); padding: 4px 8px; border-radius: 4px;
    border: 1px solid #cbd5e1; color: #334155; pointer-events: none;
  }
  .telemetry {
    margin-top: 12px; display: grid; grid-template-columns: repeat(4, 1fr); gap: 8px;
  }
  .stat {
    background: #f8fafc; border: 1px solid var(--line); border-radius: 6px; padding: 8px 10px;
  }
  .stat .k { font-size: 11px; color: var(--muted); }
  .stat .v { font-size: 15px; font-weight: 700; margin-top: 2px; font-family: Consolas, monospace; }
  .v.pen { color: var(--red); }
  .v.hov { color: var(--amber); }
  .v.gnd { color: var(--green); }
  .matrix-box {
    margin-top: 10px; background: #f8fafc; border: 1px solid var(--line);
    border-radius: 6px; padding: 8px 10px; font-family: Consolas, monospace; font-size: 11px;
    white-space: pre-wrap; color: #263445;
  }
  table { width: 100%; border-collapse: collapse; margin-top: 8px; font-size: 12px; }
  th, td { border: 1px solid var(--line); padding: 7px 9px; text-align: left; vertical-align: top; }
  th { background: #f1f5f9; font-weight: 700; }
  .gallery-grid { display: grid; grid-template-columns: 1fr; gap: 16px; }
  .gallery-grid img { width: 100%; border: 1px solid var(--line); border-radius: 6px; background: #fff; }
  .note {
    background: #fff8eb; border: 1px solid #f0c36d; color: #5c3d00;
    padding: 8px 12px; border-radius: 6px; margin-bottom: 12px; font-size: 12px;
  }
  @media (max-width: 980px) {
    .layout { grid-template-columns: 1fr; }
    .telemetry { grid-template-columns: repeat(2, 1fr); }
  }
</style>
</head>
<body>
<header>
  <div>
    <h1>ENV-2B-G1 · 施工锥桶离线接地扫描与骑行视角回看</h1>
    <div style="font-size:11px;color:#b8c7da;margin-top:2px;">首接对象：A（vehicles.fzms#30，124v/60t）｜对照样件：B（cone-candidate.mjs，444v/256t）｜右手米制系 +X前 +Y上 +Z右</div>
  </div>
  <div class="badge">离线几何姿态示意 · 非游戏实拍 · 非动力学仿真</div>
</header>

<div class="tabs">
  <button class="tab active" data-tab="inspector">交互姿态扫描</button>
  <button class="tab" data-tab="gallery">四桶倒地 / 坡面 / 远近对照图</button>
  <button class="tab" data-tab="sources">来源核对 / 高度语义 / B 审计</button>
</div>

<div class="pane active" id="tab-inspector">
  <div class="note">
    <strong>重要声明：</strong>本回看默认显示<strong>未校正（真实刚体旋转残差）</strong>，红色高亮为低于地面的穿插部分，青色虚线为应用建议支撑偏移后的参考位置。几何包络不等于真实质量、质心、转动惯量或碰撞求解。
  </div>
  <div class="layout">
    <div class="card">
      <div class="group">
        <div class="label">模型切换</div>
        <div class="btn-row" id="grp-model">
          <button class="opt active" data-v="original_a">A · 正式原件</button>
          <button class="opt" data-v="candidate_b">B · 离线候选</button>
          <button class="opt" data-v="overlay">A + B 叠显</button>
        </div>
      </div>
      <div class="group">
        <div class="label">倾倒方向 / 支点</div>
        <div class="btn-row" id="grp-dir">
          <button class="opt active" data-v="edge">底座边 (+X)</button>
          <button class="opt" data-v="corner">底座角 (+X/+Z)</button>
        </div>
      </div>
      <div class="group">
        <div class="label">地面坡度（含出处标注）</div>
        <select id="sel-slope"></select>
        <div id="slope-source" style="font-size:11px;color:var(--muted);margin-top:4px;"></div>
      </div>
      <div class="group">
        <div class="label">初始基准姿态</div>
        <div class="btn-row" id="grp-align">
          <button class="opt active" data-v="world_vertical">世界竖直 (模拟无滚转/跨坡)</button>
          <button class="opt" data-v="slope_aligned">贴坡法向 (0° 齐平)</button>
        </div>
      </div>
      <div class="group">
        <div class="label">连续倾角：<span id="lbl-angle" style="color:var(--accent);font-size:13px;">0.0°</span></div>
        <input type="range" id="rng-angle" min="0" max="180" step="0.5" value="0" />
        <div class="btn-row" style="margin-top:6px;">
          <button class="opt" id="btn-upright">直立 0°</button>
          <button class="opt" id="btn-pivot">绕支点 45°</button>
          <button class="opt" id="btn-side">侧躺几何参考</button>
          <button class="opt" id="btn-inv">倒置 180°</button>
        </div>
      </div>
      <div class="group">
        <div class="label">接地修正模式</div>
        <div class="btn-row" id="grp-corr">
          <button class="opt warn active" data-v="raw">未校正 (真实残差)</button>
          <button class="opt ok" data-v="offset">应用建议支撑偏移</button>
        </div>
      </div>
      <div class="group">
        <div class="label">观察视角</div>
        <div class="btn-row" id="grp-cam">
          <button class="opt active" data-v="orbit">轨道自由视角</button>
          <button class="opt" data-v="side">正侧剖面</button>
          <button class="opt" data-v="3p">3P 骑行视角</button>
          <button class="opt" data-v="1p">1P 骑行视角</button>
        </div>
      </div>
      <div class="group checks">
        <div class="label">辅助显示层</div>
        <label><input type="checkbox" id="chk-ground" checked /> 地面平面与网格</label>
        <label><input type="checkbox" id="chk-pivot" checked /> 旋转支点与转轴</label>
        <label><input type="checkbox" id="chk-contacts" checked /> 最低点 / 支撑接地点</label>
        <label><input type="checkbox" id="chk-env" checked /> 外形几何包络 (AABB)</label>
        <label><input type="checkbox" id="chk-ghost" checked /> 建议偏移虚线轮廓</label>
        <label><input type="checkbox" id="chk-rt" /> 配置参考框（+42 mm 相对高程基准，非路面净空）</label>
      </div>
    </div>

    <div>
      <div class="canvas-wrap">
        <canvas id="cv" width="960" height="540"></canvas>
        <div class="overlay-hint" id="hud-hint">左键拖动旋转 · 滚轮缩放 · 红面=低于地面 · 绿点=支点 · 黄点=接地点</div>
      </div>
      <div class="telemetry">
        <div class="stat"><div class="k">接触状态（未校正）</div><div class="v" id="st-state">-</div></div>
        <div class="stat"><div class="k">最小有符号距离（未校正）</div><div class="v" id="st-dist">-</div></div>
        <div class="stat"><div class="k">最大穿插 / 悬空（未校正）</div><div class="v" id="st-pen">-</div></div>
        <div class="stat"><div class="k">建议支撑偏移（法向 / 竖直Y）</div><div class="v" id="st-off">-</div></div>
      </div>
      <div class="matrix-box" id="mat-box"></div>
    </div>
  </div>
</div>

<div class="pane" id="tab-gallery">
  <div class="note">下列三张对照图由同一批 <code>pose_sweep.json</code> 与离线 2× SSAA 软件光栅器生成，非游戏实拍截图。</div>
  <div class="gallery-grid">
    <div class="card">
      <h3>1. 坡面接地与连续姿态对照（平地 / 纵坡 +8% / 横坡 +4% × 边倾与角倾）</h3>
      <img src="slope_grounding_compare.png" alt="slope grounding compare" />
    </div>
    <div class="card">
      <h3>2. 左右行四桶施工阵列一只倒地（原施工间距 3.8 m、收窄 0.28 m）与俯视间隙图</h3>
      <img src="works_knockdown_rh_lh.png" alt="works knockdown rh lh" />
    </div>
    <div class="card">
      <h3>3. 骑行视角连续近（6 m）/ 中（14 m）/ 远（28 m）与斜向 15° 接近对照（A vs B）</h3>
      <img src="rider_distance_oblique.png" alt="rider distance oblique" />
    </div>
  </div>
</div>

<div class="pane" id="tab-sources">
  <div class="card" style="margin-bottom:14px;">
    <h3 style="margin-top:0;">资产来源区分（工坊摆件 vs 交通模型 vs 测试几何）</h3>
    <table id="tbl-prov"></table>
  </div>
  <div class="card" style="margin-bottom:14px;">
    <h3 style="margin-top:0;">2A 基线的视觉高度、配置高度与接触查询语义（2B 动态锥桶须另验）</h3>
    <table id="tbl-sem"></table>
  </div>
  <div class="card" style="margin-bottom:14px;">
    <h3 style="margin-top:0;">二进制一致性核验（assets/traffic/vehicles.fzms）与工程参数</h3>
    <div id="parity-box" class="matrix-box"></div>
  </div>
  <div class="card">
    <h3 style="margin-top:0;">候选 B 审计与候选改法（原 A/B 未修改）</h3>
    <ul id="audit-list" style="line-height:1.65;margin:6px 0;"></ul>
    <div id="audit-fix" class="note" style="margin-top:8px;"></div>
  </div>
</div>

<script id="data-blob" type="application/json">${jsonPayload}</script>
<script>
(() => {
  const DATA = JSON.parse(document.getElementById('data-blob').textContent);
  const { models, sweep } = DATA;

  // Tabs
  document.querySelectorAll('.tab').forEach(btn => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('.tab').forEach(b => b.classList.remove('active'));
      document.querySelectorAll('.pane').forEach(p => p.classList.remove('active'));
      btn.classList.add('active');
      document.getElementById('tab-' + btn.dataset.tab).classList.add('active');
      if (btn.dataset.tab === 'inspector') render();
    });
  });

  // Fill static tables
  const tblProv = document.getElementById('tbl-prov');
  tblProv.innerHTML = '<tr><th>类别</th><th>源码 / 资产来源</th><th>尺寸 (m)</th><th>顶点/面</th><th>碰撞/查询</th><th>说明</th></tr>' +
    sweep.source_provenance.map(r =>
      '<tr><td><strong>' + r.category + '</strong></td><td><code>' + r.source + '</code></td><td>' + r.size_m + '</td><td>' + r.verts_tris + '</td><td>' + r.collider_or_query + '</td><td>' + r.notes + '</td></tr>'
    ).join('');

  const tblSem = document.getElementById('tbl-sem');
  tblSem.innerHTML = '<tr><th>项目</th><th>数值</th><th>工程出处</th><th>语义说明</th></tr>' +
    sweep.height_and_contact_semantics.map(r =>
      '<tr><td><strong>' + r.item + '</strong></td><td><code>' + r.value + '</code></td><td><code>' + r.source + '</code></td><td>' + r.meaning + '</td></tr>'
    ).join('');

  const p = sweep.parity;
  document.getElementById('parity-box').textContent =
    'FZMS: ' + p.fzms_path + ' (v' + p.version + ', ' + p.total_meshes + ' meshes)\\n' +
    '施工锥桶: events.cone=' + p.cone_mesh_index + ' (' + p.cone_mesh_name + '), ' + p.vertex_count + ' 顶点 / ' + (p.index_count/3) + ' 三角面\\n' +
    '与 buildOriginalCone() 误差: pos=' + p.max_pos_diff_m + ' m, norm=' + p.max_norm_diff + ', color=' + p.max_color_diff + ', indexDiffs=' + p.index_diffs + ' (PASS=' + p.parity_passed + ')\\n' +
    '共用地图: ' + sweep.cone_maps.map(m => m.id + '(leftHand=' + m.leftHand + ',pitch=' + m.pitch + ')').join(' | ') + '\\n' +
    '显式假设: ' + sweep.engineering_params.assumptions.notes;

  document.getElementById('audit-list').innerHTML = sweep.b_audit.findings.map(f => '<li>' + f + '</li>').join('');
  document.getElementById('audit-fix').innerHTML = '<strong>候选改法：</strong>' + sweep.b_audit.candidate_fix;

  // Populate slopes
  const selSlope = document.getElementById('sel-slope');
  sweep.engineering_params.slopes.forEach(s => {
    const opt = document.createElement('option');
    opt.value = s.id;
    opt.textContent = s.label + (s.isAssumption ? ' *' : '');
    selSlope.appendChild(opt);
  });

  // State
  const state = {
    model: 'original_a',
    dir: 'edge',
    slopeId: 'flat',
    align: 'world_vertical',
    angleDeg: 0,
    corrected: false,
    camMode: 'orbit',
    yaw: 0.35,
    pitch: 0.25,
    dist: 2.35,
    showGround: true,
    showPivot: true,
    showContacts: true,
    showEnv: true,
    showGhost: true,
    showRt: false,
  };

  function bindGroup(id, key, onChange) {
    const el = document.getElementById(id);
    el.querySelectorAll('button.opt').forEach(b => {
      b.addEventListener('click', () => {
        el.querySelectorAll('button.opt').forEach(x => x.classList.remove('active'));
        b.classList.add('active');
        state[key] = b.dataset.v === 'offset' ? true : b.dataset.v === 'raw' ? false : b.dataset.v;
        if (onChange) onChange();
        render();
      });
    });
  }
  bindGroup('grp-model', 'model');
  bindGroup('grp-dir', 'dir');
  bindGroup('grp-align', 'align');
  bindGroup('grp-corr', 'corrected');
  bindGroup('grp-cam', 'camMode');

  selSlope.addEventListener('change', () => {
    state.slopeId = selSlope.value;
    render();
  });

  const rngAngle = document.getElementById('rng-angle');
  rngAngle.addEventListener('input', () => {
    state.angleDeg = Number(rngAngle.value);
    render();
  });

  function currentSweep() {
    const key = state.model === 'candidate_b' ? 'candidate_b' : 'original_a';
    return sweep.sweeps[key].find(s => s.plane_id === state.slopeId && s.direction === state.dir && s.alignment === state.align);
  }
  function setAngle(deg) {
    state.angleDeg = Math.max(0, Math.min(180, deg));
    rngAngle.value = String(state.angleDeg);
    render();
  }
  document.getElementById('btn-upright').onclick = () => setAngle(0);
  document.getElementById('btn-pivot').onclick = () => setAngle(45);
  document.getElementById('btn-side').onclick = () => setAngle(currentSweep().side_lying_rest.restAngleDeg);
  document.getElementById('btn-inv').onclick = () => setAngle(180);

  ['ground','pivot','contacts','env','ghost','rt'].forEach(k => {
    const map = { ground:'showGround', pivot:'showPivot', contacts:'showContacts', env:'showEnv', ghost:'showGhost', rt:'showRt' };
    document.getElementById('chk-' + k).addEventListener('change', e => {
      state[map[k]] = e.target.checked;
      render();
    });
  });

  // Minimal exact column-major math matching pose-geometry.mjs
  const dot = (a,b) => a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
  const sub = (a,b) => [a[0]-b[0],a[1]-b[1],a[2]-b[2]];
  const add = (a,b) => [a[0]+b[0],a[1]+b[1],a[2]+b[2]];
  const scl = (a,s) => [a[0]*s,a[1]*s,a[2]*s];
  const crs = (a,b) => [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
  const norm = a => { const l = Math.hypot(a[0],a[1],a[2]) || 1; return [a[0]/l,a[1]/l,a[2]/l]; };
  function mul4(a,b){
    const r=new Array(16);
    for(let c=0;c<16;c+=4) for(let ro=0;ro<4;ro++)
      r[c+ro]=a[ro]*b[c]+a[ro+4]*b[c+1]+a[ro+8]*b[c+2]+a[ro+12]*b[c+3];
    return r;
  }
  const tr4 = t => [1,0,0,0, 0,1,0,0, 0,0,1,0, t[0],t[1],t[2],1];
  function rotAxis4(ax, rad){
    const [u,v,w]=norm(ax), c=Math.cos(rad), s=Math.sin(rad), t=1-c;
    return [
      t*u*u+c,   t*u*v+s*w, t*u*w-s*v, 0,
      t*u*v-s*w, t*v*v+c,   t*v*w+s*u, 0,
      t*u*w+s*v, t*v*w-s*u, t*w*w+c,   0,
      0,0,0,1
    ];
  }
  const xfP = (m,p) => [m[0]*p[0]+m[4]*p[1]+m[8]*p[2]+m[12], m[1]*p[0]+m[5]*p[1]+m[9]*p[2]+m[13], m[2]*p[0]+m[6]*p[1]+m[10]*p[2]+m[14]];
  const xfN = (m,n) => norm([m[0]*n[0]+m[4]*n[1]+m[8]*n[2], m[1]*n[0]+m[5]*n[1]+m[9]*n[2], m[2]*n[0]+m[6]*n[1]+m[10]*n[2]]);

  const cv = document.getElementById('cv');
  const ctx = cv.getContext('2d');
  let dragging = false, lx = 0, ly = 0;
  cv.addEventListener('pointerdown', e => { dragging = true; lx = e.clientX; ly = e.clientY; cv.setPointerCapture(e.pointerId); });
  cv.addEventListener('pointermove', e => {
    if (!dragging || state.camMode !== 'orbit') return;
    state.yaw -= (e.clientX - lx) * 0.008;
    state.pitch = Math.max(-0.4, Math.min(1.4, state.pitch + (e.clientY - ly) * 0.008));
    lx = e.clientX; ly = e.clientY;
    render();
  });
  cv.addEventListener('pointerup', () => { dragging = false; });
  cv.addEventListener('wheel', e => {
    if (state.camMode !== 'orbit') return;
    e.preventDefault();
    state.dist = Math.max(1.1, Math.min(8.0, state.dist + e.deltaY * 0.002));
    render();
  }, { passive: false });

  function getPlane() {
    return sweep.engineering_params.slopes.find(s => s.id === state.slopeId);
  }
  function getPivot(mesh) {
    const minY = 0;
    const h = 0.27;
    if (state.dir === 'edge') {
      return { pivot: [h, minY, 0], axis: [0, 0, -1], seg: [[h, minY, -h], [h, minY, h]] };
    }
    return { pivot: [h, minY, h], axis: norm([1, 0, -1]), seg: [[h, minY, h], [h, minY, h]] };
  }
  function poseEval(mesh, plane) {
    const pv = getPivot(mesh);
    const rad = state.angleDeg * Math.PI / 180;
    const localTip = mul4(tr4(pv.pivot), mul4(rotAxis4(pv.axis, rad), tr4(scl(pv.pivot, -1))));
    const rawMat = state.align === 'slope_aligned' ? mul4(plane.frameMat, localTip) : localTip;
    const pivotW = state.align === 'slope_aligned' ? xfP(plane.frameMat, pv.pivot) : pv.pivot;
    const segW = pv.seg.map(pt => state.align === 'slope_aligned' ? xfP(plane.frameMat, pt) : pt);

    const n = plane.normal;
    let minD = Infinity, maxD = -Infinity, minPt = [0,0,0];
    let x0=Infinity,y0=Infinity,z0=Infinity,x1=-Infinity,y1=-Infinity,z1=-Infinity;
    const pts = [];
    for (let i = 0; i < mesh.vertexCount; i++) {
      const o = i * mesh.stride;
      const wp = xfP(rawMat, [mesh.vertices[o], mesh.vertices[o+1], mesh.vertices[o+2]]);
      const d = dot(wp, n);
      pts.push({ wp, d });
      if (d < minD) { minD = d; minPt = wp; }
      if (d > maxD) maxD = d;
      if (wp[0]<x0) x0=wp[0]; if (wp[0]>x1) x1=wp[0];
      if (wp[1]<y0) y0=wp[1]; if (wp[1]>y1) y1=wp[1];
      if (wp[2]<z0) z0=wp[2]; if (wp[2]>z1) z1=wp[2];
    }
    const sup = [];
    for (const item of pts) {
      if (item.d <= minD + 1e-4 && !sup.some(q => Math.hypot(q[0]-item.wp[0],q[1]-item.wp[1],q[2]-item.wp[2]) < 1e-4)) {
        sup.push(item.wp);
      }
    }
    const offN = -minD;
    const offVec = scl(n, offN);
    const postMat = mul4(tr4(offVec), rawMat);
    return {
      rawMat, postMat, pivotW, segW, minD, maxD, minPt, sup,
      offN, offY: offN / n[1], offVec,
      aabb: { min:[x0,y0,z0], max:[x1,y1,z1] },
    };
  }

  function makeCam(W, H, target) {
    let eye, tgt = target, fov = 0.72;
    if (state.camMode === 'side') {
      eye = [target[0], target[1] + 0.05, 2.55];
      fov = 0.62;
    } else if (state.camMode === '3p') {
      const c3 = sweep.engineering_params.camera.third;
      eye = [-c3.distance_m, c3.height_m, c3.shoulder_m];
      tgt = [c3.look_ahead_m - 2.0, c3.look_height_m - 0.9, 0];
      fov = c3.fov_rad;
    } else if (state.camMode === '1p') {
      const c1 = sweep.engineering_params.camera.first;
      eye = [-5.0, c1.eye_h_bike_m, 0];
      tgt = [9.0, c1.eye_h_bike_m + Math.tan(-c1.gaze_down_deg * Math.PI / 180) * 14, 0];
      fov = c1.fov_rad;
    } else {
      eye = [
        target[0] + state.dist * Math.cos(state.pitch) * Math.sin(state.yaw),
        target[1] + state.dist * Math.sin(state.pitch),
        target[2] + state.dist * Math.cos(state.pitch) * Math.cos(state.yaw),
      ];
    }
    const back = norm(sub(eye, tgt));
    const right = norm(crs([0, 1, 0], back));
    const up = crs(back, right);
    const tanY = Math.tan(fov * 0.5), tanX = tanY * (W / H);
    return { eye, right, up, back, tanX, tanY, W, H };
  }
  function proj(cam, p) {
    const r = sub(p, cam.eye);
    const depth = -dot(r, cam.back);
    if (depth <= 0.1) return null;
    const x = (dot(r, cam.right) / (depth * cam.tanX) * 0.5 + 0.5) * cam.W;
    const y = (0.5 - dot(r, cam.up) / (depth * cam.tanY) * 0.5) * cam.H;
    return [x, y, depth];
  }
  function drawSeg(cam, a, b, color, width = 1.5, dash = []) {
    const pa = proj(cam, a), pb = proj(cam, b);
    if (!pa || !pb) return;
    ctx.save(); ctx.strokeStyle = color; ctx.lineWidth = width; ctx.setLineDash(dash);
    ctx.beginPath(); ctx.moveTo(pa[0], pa[1]); ctx.lineTo(pb[0], pb[1]); ctx.stroke(); ctx.restore();
  }
  function drawWireBox(cam, aabb, color, dash=[4,3], lw=1.2) {
    const [x0,y0,z0]=aabb.min,[x1,y1,z1]=aabb.max;
    const c=[[x0,y0,z0],[x1,y0,z0],[x1,y0,z1],[x0,y0,z1],[x0,y1,z0],[x1,y1,z0],[x1,y1,z1],[x0,y1,z1]];
    [[0,1],[1,2],[2,3],[3,0],[4,5],[5,6],[6,7],[7,4],[0,4],[1,5],[2,6],[3,7]].forEach(([i,j])=>drawSeg(cam,c[i],c[j],color,lw,dash));
  }
  const L1 = norm([0.45, 0.82, 0.35]);
  function drawMeshSolid(cam, mesh, mat, plane, alpha, tintPen) {
    const tris = [];
    const v = mesh.vertices, idx = mesh.indices, st = mesh.stride;
    for (let t = 0; t < idx.length; t += 3) {
      const ia=idx[t]*st, ib=idx[t+1]*st, ic=idx[t+2]*st;
      const p0=xfP(mat,[v[ia],v[ia+1],v[ia+2]]);
      const p1=xfP(mat,[v[ib],v[ib+1],v[ib+2]]);
      const p2=xfP(mat,[v[ic],v[ic+1],v[ic+2]]);
      const s0=proj(cam,p0), s1=proj(cam,p1), s2=proj(cam,p2);
      if (!s0||!s1||!s2) continue;
      const z = (s0[2]+s1[2]+s2[2])/3;
      const n = xfN(mat, [(v[ia+3]+v[ib+3]+v[ic+3])/3,(v[ia+4]+v[ib+4]+v[ic+4])/3,(v[ia+5]+v[ib+5]+v[ic+5])/3]);
      const k = 0.45 + 0.52 * Math.max(0, dot(n, L1));
      let r = Math.min(255, Math.round(((v[ia+6]+v[ib+6]+v[ic+6])/3)*k*255));
      let g = Math.min(255, Math.round(((v[ia+7]+v[ib+7]+v[ic+7])/3)*k*255));
      let b = Math.min(255, Math.round(((v[ia+8]+v[ib+8]+v[ic+8])/3)*k*255));
      const below = tintPen && (dot(p0, plane.normal) < -0.002 || dot(p1, plane.normal) < -0.002 || dot(p2, plane.normal) < -0.002);
      if (below) { r = Math.min(255, Math.round(r*0.4 + 150)); g = Math.round(g*0.25); b = Math.round(b*0.25); }
      tris.push({ z, s0, s1, s2, fill: 'rgba(' + r + ',' + g + ',' + b + ',' + alpha + ')' });
    }
    tris.sort((a,b) => b.z - a.z);
    for (const tr of tris) {
      ctx.beginPath(); ctx.moveTo(tr.s0[0],tr.s0[1]); ctx.lineTo(tr.s1[0],tr.s1[1]); ctx.lineTo(tr.s2[0],tr.s2[1]); ctx.closePath();
      ctx.fillStyle = tr.fill; ctx.fill();
      ctx.strokeStyle = 'rgba(20,30,45,.08)'; ctx.lineWidth = 0.5; ctx.stroke();
    }
  }
  function drawMeshWire(cam, mesh, mat, color) {
    const v = mesh.vertices, idx = mesh.indices, st = mesh.stride;
    ctx.save(); ctx.strokeStyle = color; ctx.lineWidth = 1; ctx.setLineDash([4,3]);
    ctx.beginPath();
    for (let t = 0; t < idx.length; t += 3) {
      const p0=proj(cam,xfP(mat,[v[idx[t]*st],v[idx[t]*st+1],v[idx[t]*st+2]]));
      const p1=proj(cam,xfP(mat,[v[idx[t+1]*st],v[idx[t+1]*st+1],v[idx[t+1]*st+2]]));
      const p2=proj(cam,xfP(mat,[v[idx[t+2]*st],v[idx[t+2]*st+1],v[idx[t+2]*st+2]]));
      if(!p0||!p1||!p2) continue;
      ctx.moveTo(p0[0],p0[1]); ctx.lineTo(p1[0],p1[1]); ctx.lineTo(p2[0],p2[1]); ctx.closePath();
    }
    ctx.stroke(); ctx.restore();
  }

  function render() {
    const plane = getPlane();
    document.getElementById('lbl-angle').textContent = state.angleDeg.toFixed(1) + '°';
    document.getElementById('slope-source').textContent = '出处：' + plane.source;

    const primaryMesh = state.model === 'candidate_b' ? models.candidate_b : models.original_a;
    const ev = poseEval(primaryMesh, plane);
    const activeMat = state.corrected ? ev.postMat : ev.rawMat;

    const W = cv.width, H = cv.height;
    ctx.clearRect(0, 0, W, H);
    ctx.fillStyle = '#dde6f0'; ctx.fillRect(0, 0, W, H);

    const tgt = state.camMode === 'orbit' || state.camMode === 'side' ? [0.22, 0.25, 0] : [0.22, 0.25, 0];
    const cam = makeCam(W, H, tgt);

    // Draw mesh solid
    if (state.model === 'overlay') {
      drawMeshSolid(cam, models.original_a, activeMat, plane, 0.52, !state.corrected);
      drawMeshWire(cam, models.candidate_b, activeMat, 'rgba(0,136,184,0.85)');
    } else {
      drawMeshSolid(cam, primaryMesh, activeMat, plane, 0.96, !state.corrected);
    }

    // Ghost post-offset contour when showing raw residual
    if (state.showGhost && !state.corrected && Math.abs(ev.minD) > 0.002) {
      drawMeshWire(cam, primaryMesh, ev.postMat, '#0088b8');
    }

    // Ground plane overlay
    if (state.showGround) {
      const gx = plane.longGrade, gz = plane.crossGrade, hs = 1.4;
      const gp = (x,z) => [x, gx*x + gz*z, z];
      const corners = [proj(cam,gp(-hs,-hs)), proj(cam,gp(hs,-hs)), proj(cam,gp(hs,hs)), proj(cam,gp(-hs,hs))];
      if (corners.every(Boolean)) {
        ctx.fillStyle = 'rgba(130, 146, 165, 0.26)';
        ctx.beginPath(); ctx.moveTo(corners[0][0],corners[0][1]);
        corners.slice(1).forEach(p=>ctx.lineTo(p[0],p[1])); ctx.closePath(); ctx.fill();
      }
      for (let v=-hs; v<=hs+1e-4; v+=0.25) {
        const maj = Math.abs(v) < 1e-4;
        drawSeg(cam, gp(v,-hs), gp(v,hs), maj ? '#334155' : 'rgba(90,108,130,0.45)', maj ? 1.8 : 0.8);
        drawSeg(cam, gp(-hs,v), gp(hs,v), maj ? '#334155' : 'rgba(90,108,130,0.45)', maj ? 1.8 : 0.8);
      }
      // World axes
      drawSeg(cam, [0,0,0], [0.9,0,0], '#c92a2a', 2);
      drawSeg(cam, [0,0,0], [0,0.9,0], '#1d8a4e', 2);
      drawSeg(cam, [0,0,0], [0,0,0.9], '#1c7ed6', 2);
    }

    if (state.showEnv) {
      const ab = state.corrected
        ? { min: add(ev.aabb.min, ev.offVec), max: add(ev.aabb.max, ev.offVec) }
        : ev.aabb;
      drawWireBox(cam, ab, '#475569', [5,3], 1.2);
    }
    if (state.showRt) {
      drawWireBox(cam, { min:[-0.27, 0.042, -0.27], max:[0.27, 0.942, 0.27] }, '#1d8a4e', [6,3], 1.6);
    }
    if (state.showPivot) {
      const seg = state.corrected ? ev.segW.map(p=>add(p, ev.offVec)) : ev.segW;
      if (state.dir === 'edge') drawSeg(cam, seg[0], seg[1], '#1d8a4e', 4);
      const pv = proj(cam, state.corrected ? add(ev.pivotW, ev.offVec) : ev.pivotW);
      if (pv) { ctx.fillStyle='#1d8a4e'; ctx.beginPath(); ctx.arc(pv[0],pv[1],6,0,Math.PI*2); ctx.fill(); }
    }
    if (state.showContacts) {
      const pts = state.corrected ? ev.sup.map(p=>add(p, ev.offVec)) : ev.sup;
      pts.slice(0, 8).forEach(pt => {
        const sp = proj(cam, pt);
        if (!sp) return;
        ctx.fillStyle = state.corrected ? '#0088b8' : '#f59f00';
        ctx.strokeStyle = '#1a2433'; ctx.lineWidth = 1.2;
        ctx.beginPath(); ctx.arc(sp[0], sp[1], 5, 0, Math.PI*2); ctx.fill(); ctx.stroke();
      });
    }

    // Telemetry (ALWAYS reports uncorrected residual explicitly!)
    const pen = Math.max(0, -ev.minD), hov = Math.max(0, ev.minD);
    const st = pen > 1e-4 ? '穿地 (PENETRATING)' : hov > 1e-4 ? '悬空 (HOVERING)' : '贴地 (GROUNDED)';
    const stEl = document.getElementById('st-state');
    stEl.textContent = st;
    stEl.className = 'v ' + (pen > 1e-4 ? 'pen' : hov > 1e-4 ? 'hov' : 'gnd');
    document.getElementById('st-dist').textContent = (ev.minD >= 0 ? '+' : '') + (ev.minD * 1000).toFixed(2) + ' mm';
    document.getElementById('st-pen').textContent = '穿 ' + (pen * 1000).toFixed(2) + ' / 悬 ' + (hov * 1000).toFixed(2) + ' mm';
    document.getElementById('st-off').textContent = (ev.offN >= 0 ? '+' : '') + (ev.offN * 1000).toFixed(2) + ' / ' + (ev.offY >= 0 ? '+' : '') + (ev.offY * 1000).toFixed(2) + ' mm';

    const sw = currentSweep();
    document.getElementById('mat-box').textContent =
      '当前模式: ' + (state.corrected ? '已应用建议支撑偏移（仅预览）' : '未校正刚体矩阵（真实残差）') +
      ' | 解析侧躺几何参考角: ' + sw.side_lying_rest.restAngleDeg + '°' +
      ' | 最低点(未校正): [' + ev.minPt.map(x=>x.toFixed(4)).join(', ') + '] m' +
      ' | 支撑点数: ' + ev.sup.length + '\\n' +
      '列主序 4×4 矩阵 (' + (state.corrected ? 'post_offset' : 'uncorrected') + '):\\n' +
      '  [' + activeMat.map(x => x.toFixed(5)).join(', ') + ']';
  }

  render();
})();
</script>
</body>
</html>
`;
}

async function main() {
  const { outDir } = parseArgs();
  const sweep = JSON.parse(readFileSync(join(outDir, 'pose_sweep.json'), 'utf8'));
  const rawModels = loadConeModels();
  const embedded = {
    models: {
      original_a: packMeshCompact(rawModels.original_a),
      candidate_b: packMeshCompact(rawModels.candidate_b),
    },
    sweep,
  };
  const html = buildHtml(embedded);
  writeFileSync(join(outDir, 'index.html'), html, 'utf8');
  console.log(`[VIEWER] Wrote self-contained index.html (${(Buffer.byteLength(html) / 1024).toFixed(1)} KiB)`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  main().catch((err) => {
    console.error(err);
    process.exit(1);
  });
}
