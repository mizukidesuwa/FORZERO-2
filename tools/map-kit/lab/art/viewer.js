import { createStudio, translated } from '../preview.js';
import { clamp } from '../../src/core/math.js';
import { original } from './bench.js';
import { inspect, importBench, release } from './asset.js';
import { limits } from './contract.js';
import embedded from './dist/courtyard.gltf';
import source from './quaternius-bench.glb';
import low from './dist/courtyard-far.glb';

const $=selector=>document.querySelector(selector);
const stage=$('#stage'), canvas=$('canvas'), info=$('#status'), badge=$('#badge');
const small=matchMedia('(max-width:680px)');
let selected=1, mode=small.matches?'focus':'compare', wire=false, sunset=false;
let yaw=.56, pitch=.318, zoom=1, drag=null, generation=0;

async function start(){
  const classic=original();
  const models=[
    {root:classic,budget:inspect(classic),scale:1},
    ...await Promise.all([importBench(embedded.buffer),importBench(source.buffer,true)]),
  ];
  const distant=await importBench(low.buffer);
  const engine=createStudio(canvas,true);
  function render(){
    const w=canvas.clientWidth,h=canvas.clientHeight;
    if(!w||!h)return;
    const row=mode==='row', targets=mode==='compare'?models:[models[selected]];
    const aspect=w/targets.length/h;
    const radius=(row?Math.max(6.6,aspect*3.33):Math.max(1.38,aspect*.89))/zoom;
    const distance=row ? 12/zoom : 5, center=row ? .32 : .48;
    const eye=[Math.sin(yaw)*Math.cos(pitch)*distance,Math.sin(pitch)*distance+center,Math.cos(yaw)*Math.cos(pitch)*distance];
    let count=0;
    targets.forEach(({root},index)=>{
      const items=row?[-3.6,0,3.6].map(z=>{
        const far=Math.hypot(eye[0],eye[1],eye[2]-z)>=12;
        if(far)count++;
        return translated((far?distant.root:root)[0],z);
      }):root.map(g=>[g]);
      engine.paint(items,eye,[0,center,0],{radius,columns:targets.length,index,evening:sunset,wire});
    });
    const near=models[1].budget.triangles,far=distant.budget.triangles;
    const faces=((3-count)*near+count*far)*3;
    badge.textContent=row?'9 把 · 3 个实例批次 · 近景 '+(3-count)*3+' 把 / 远景 '+count*3+' 把 · '+faces+' 个三角面':
      mode==='compare'?'同一机位与光照 · 椅宽 2.07 m':(sunset?'夕照':'日光')+'  /  '+(zoom*100).toFixed(0)+'%';
    stage.dataset.ready='true';
  }

  function refresh(){
    stage.dataset.mode=mode;
    stage.classList.toggle('sunset',sunset);
    for (const b of document.querySelectorAll('[data-index]')) {
      b.setAttribute('aria-pressed',String(+b.dataset.index===selected));
      b.querySelector('em').textContent=models[+b.dataset.index].budget.triangles+' 面';
    }
    for(const b of document.querySelectorAll('#mode button'))b.setAttribute('aria-pressed',String(b.dataset.mode===mode));
    $('#wire').setAttribute('aria-pressed',String(wire));
    $('#light').setAttribute('aria-pressed',String(sunset));
    const {size,triangles,draws,vertices,textures}=models[selected].budget;
    info.textContent='ABC'[selected]+'   '+size.map(x=>x.toFixed(2)).join(' × ')+' m  ·  '+triangles+' 面  ·  '+vertices+' 顶点  ·  '+draws+' 批次  ·  '+textures+' 贴图';
    render();
  }
  function reset(){
    yaw=mode==='row' ? .42 : .56;
    pitch=mode==='row' ? .44 : .318;
    zoom=1;
    refresh();
  }
  for (const button of document.querySelectorAll('[data-index]')) button.onclick=()=>{
    selected=+button.dataset.index;
    if(mode==='row'){mode='focus';reset();}else refresh();
  };
  for(const b of document.querySelectorAll('#mode button')) b.onclick=()=>{
    mode=b.dataset.mode;
    if(mode==='row')selected=1;
    reset();
  };
  $('#light').onclick=()=>{sunset=!sunset;refresh();};
  $('#wire').onclick=()=>{wire=!wire;refresh();};
  $('#back').onclick=()=>{yaw+=Math.PI;render();};
  $('#reset').onclick=()=>{wire=sunset=false;reset();};
  canvas.ondblclick=reset;
  canvas.onpointerdown=e=>{
    canvas.setPointerCapture(e.pointerId);
    drag={id:e.pointerId,x:e.clientX,y:e.clientY,yaw,pitch};
  };
  canvas.onpointermove=e=>{
    if(e.pointerId!==drag?.id)return;
    yaw=drag.yaw-(e.clientX-drag.x)*.012;
    pitch=clamp(drag.pitch+(e.clientY-drag.y)*.008,.06,1.28);
    render();
  };
  canvas.onlostpointercapture=()=>{drag=null;};
  canvas.addEventListener('wheel',e=>{
    e.preventDefault();
    zoom=clamp(zoom*Math.exp(-e.deltaY*.001),.62,1.6);
    render();
  },{passive:false});
  const picker=$('#file');
  $('#load').onclick=()=>picker.click();
  picker.onchange=async()=>{
    const file=picker.files[0]; picker.value='';
    if(!file)return;
    const token=++generation;
    try {
      if(file.size>limits.bytes)throw Error('超过 2 MiB');
      const next=await importBench(await file.arrayBuffer());
      if(token!==generation){release(next.root);return;}
      const previous=models[2];
      models[2]=next;
      $('[data-index="2"] strong').textContent='本地模型';
      $('[data-index="2"] small').textContent=file.name;
      selected=2;mode='focus';reset();
      release(previous.root);
    } catch(error) {
      if(token===generation)info.textContent='未替换 C 款 · '+error.message;
    }
  };
  small.addEventListener('change',()=>{if(small.matches&&mode==='compare'){mode='focus';reset();}});
  canvas.addEventListener('webglcontextrestored',()=>render());
  new ResizeObserver(()=>{
    engine.setSize(canvas.clientWidth,canvas.clientHeight,false);
    render();
  }).observe(stage);
  engine.setSize(canvas.clientWidth,canvas.clientHeight,false);
  refresh();
}
start().catch(error=>{badge.textContent='载入失败 · '+error.message;console.error(error);});
