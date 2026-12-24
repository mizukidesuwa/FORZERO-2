import { identity, multiply, perspective, transform, viewAt } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { createPreviewRenderer } from '../render/preview-mesh.js';
import { footprintCorners } from '../world/geometry.js';

// A single, reusable canvas. Mesh buffers and event listeners live only while the dialog is open.
const views = { '透视':[.42,.34], '正面':[0,0], '侧面':[Math.PI/2,0], '俯视':[0,Math.PI/2-.001] };

function gridMesh([x,,z],radius,elevation) {
  const grid=new Shape();
  const step=10**Math.floor(Math.log10(radius));
  const spacing=radius/step>4?step*2:radius/step>2?step:step/2;
  const span=spacing*Math.ceil(radius/spacing);
  const width=radius*.0018;
  for(const swap of [false,true]) for(let k=-span;k<=span+width;k+=spacing) {
    const at=(u,d)=>{
      const a=x+(swap?d:u), b=z+(swap?u:d);
      return [a,elevation(a,b),b];
    };
    for(let j=0;j<16;j++) {
      const a=span*(j/8-1), b=a+span/8;
      grid.quad(at(a,k-width),at(a,k+width),at(b,k+width),at(b,k-width),Math.abs(k)<width?'#708c82':'#385149');
    }
  }
  return {grid,spacing};
}

export function showAssetPreview({mesh,solids,report},elevation=()=>0,standalone=false) {
  const panel=document.getElementById('asset-preview') ?? document.createElement('dialog');
  panel.id='asset-preview';
  panel.setAttribute('aria-labelledby','asset-name');
  if(!panel.isConnected) {
    panel.innerHTML=`
      <style>
        #asset-preview { color-scheme:dark; width:min(92vw,900px); max-height:94dvh; padding:0; border:1px solid #50635a;
          border-radius:12px; background:#1b2723; color:#edf5eb; font:15px/1.45 system-ui,sans-serif; }
        #asset-preview::backdrop { background:#081411bf; }
        #asset-preview header,#asset-preview footer {display:flex;align-items:center;flex-wrap:wrap;gap:.65rem;padding:.8rem 1rem}
        #asset-preview header strong {font-size:1.1rem; margin-right:auto}
        #asset-preview button {color:#e8f0e9;background:#2b3b35;border:1px solid #50635a;padding:.4rem .8rem;
          border-radius:6px;font:inherit;cursor:pointer}
        #asset-preview button[aria-pressed=true] {background:#d3ef9a;color:#152211}
        #asset-preview label {display:flex;align-items:center;gap:.25rem;color:#ffb39c}
        #asset-preview input {accent-color:#ffb39c}
        #asset-preview section {height:clamp(220px,54dvh,540px);position:relative}
        #asset-preview canvas {position:absolute;inset:0;width:100%;height:100%;touch-action:none;cursor:grab}
        #asset-preview canvas+canvas {pointer-events:none}
        #asset-preview output {color:#c7d6cd}
        #asset-preview p {margin:0 1rem .9rem;color:#c7d6cd;font-size:.86rem}
      </style>
      <header><strong id="asset-name"></strong><output></output><button id="asset-close">关闭</button></header>
      <section><canvas id="asset-3d" aria-label="拖动旋转模型"></canvas><canvas aria-hidden="true"></canvas></section>
      <footer><label><input type="checkbox" checked>碰撞足迹</label></footer><p></p>`;
    document.body.append(panel);
  }
  const find=q=>panel.querySelector(q);
  const [canvas,overlay]=panel.querySelectorAll('canvas');
  const {asset,bounds,triangles,footprints,issues}=report;
  const close=find('#asset-close');
  close.hidden=standalone;
  find('strong').textContent=asset;
  find('output').textContent=triangles.toLocaleString()+' 三角面 · '+footprints+' 处足迹 · '+(issues.length?issues.length+' 项提示':'检查通过');
  find('footer').querySelectorAll('button').forEach(node=>node.remove());
  panel.showModal();
  panel.oncancel=event=>{if(standalone) event.preventDefault();};
  close.onclick=()=>panel.close();
  const info=find('p');
  const low=bounds.low,high=bounds.high;
  const target=low.map((v,i)=>(v+high[i])/2);
  const radius=Math.max(.05,Math.hypot(...high.map((v,i)=>v-target[i])));
  const {grid,spacing}=gridMesh(target,radius,elevation);
  const hint=issues.map(issue=>issue.part+' · '+issue.hint).join(' ');
  info.textContent=hint || '拖动旋转 · 滚轮缩放 · 每格 '+Number(spacing.toPrecision(3))+' m · 世界坐标，Y 向上 · 仅预览几何与顶点色';
  const toggle=find('input');
  toggle.disabled=!footprints;
  toggle.checked=Boolean(footprints);
  let gpu;
  try { gpu=createPreviewRenderer(canvas); }
  catch { info.textContent='设备无法启用 WebGL 2。可继续查看面数、诊断和二维地图。'; return; }
  const model=new gpu.Mesh(mesh), floor=new gpu.Mesh(grid), unit=identity();
  const ctx=overlay.getContext('2d');
  let [angle,pitch]=views['透视'], zoom=1, drag;
  function draw() {
    const scale=Math.min(2,window.devicePixelRatio||1);
    const width=Math.max(1,Math.round(canvas.clientWidth*scale)),height=Math.max(1,Math.round(canvas.clientHeight*scale));
    if(canvas.width!==width||canvas.height!==height) {
      canvas.width=overlay.width=width;
      canvas.height=overlay.height=height;
    }
    const distance=radius*2.95*Math.max(1,height/width)/zoom, d=distance*Math.cos(pitch);
    const eye=[target[0]+d*Math.sin(angle),target[1]+distance*Math.sin(pitch),target[2]+d*Math.cos(angle)];
    const view=viewAt(eye,target);
    const matrix=multiply(perspective(.74,width/height,distance*.02,distance+radius*4),view.matrix);
    gpu.drawFrame([[floor,unit],[model,unit]],matrix);
    ctx.clearRect(0,0,width,height);
    ctx.lineWidth=2*scale;
    if(toggle.checked) for(const lot of solids) {
      ctx.beginPath();
      for(const [i,[x,,z]] of footprintCorners(lot).entries()) {
        const [u,v,,w]=transform(matrix,[x,elevation(x,z),z]);
        ctx[i?'lineTo':'moveTo']((1+u/w)*width/2,(1-v/w)*height/2);
      }
      ctx.closePath();
      ctx.fillStyle='#ff896233';
      ctx.strokeStyle='#ffa180';
      ctx.fill();
      ctx.stroke();
    }
    const ox=54*scale,oy=height-54*scale;
    ctx.font='bold '+13*scale+'px system-ui';
    for(const [i,color] of ['#ffab92','#d3ef9a','#8fceff'].entries()) {
      const dx=view.right[i]*31*scale, dy=-view.up[i]*31*scale;
      ctx.strokeStyle=ctx.fillStyle=color;
      ctx.beginPath();ctx.moveTo(ox,oy);ctx.lineTo(ox+dx,oy+dy);ctx.stroke();
      ctx.fillText('XYZ'[i],ox+dx*1.25-4*scale,oy+dy*1.25+4*scale);
    }
    canvas.dataset.view=angle.toFixed(3)+','+pitch.toFixed(3);
    for(const b of find('footer').querySelectorAll('button')) {
      const [a,p]=views[b.textContent];
      b.setAttribute('aria-pressed',String(angle===a && pitch===p));
    }
  }
  for(const [name,pose] of Object.entries(views)) {
    const button=document.createElement('button');
    button.textContent=name;
    button.onclick=()=>{ [angle,pitch]=pose; zoom=1; draw(); };
    find('footer').insertBefore(button,find('label'));
  }
  toggle.onchange=draw;
  canvas.onwheel=e=>{
    e.preventDefault();
    zoom=Math.max(.55,Math.min(2.5,zoom*Math.exp(-e.deltaY*.001)));
    draw();
  };
  canvas.onpointerdown=e=>{
    drag=[e.clientX,e.clientY,angle,pitch];
    canvas.setPointerCapture(e.pointerId);
  };
  canvas.onlostpointercapture=()=>{drag=null;};
  canvas.onpointermove=e=>{
    if(!drag) return;
    angle=drag[2]-(e.clientX-drag[0])*.01;
    pitch=Math.max(-1.54,Math.min(1.54,drag[3]+(e.clientY-drag[1])*.01));
    draw();
  };
  const observer=new ResizeObserver(draw);
  observer.observe(canvas);
  panel.onclose=()=>{
    observer.disconnect();
    model.dispose();floor.dispose();gpu.dispose();
    canvas.onwheel=canvas.onpointerdown=canvas.onpointermove=canvas.onlostpointercapture=toggle.onchange=null;
    find('footer').querySelectorAll('button').forEach(node=>node.remove());
    panel.onclose=null;
  };
  draw();
}
