// @ts-check
'use strict';
const {makeBase,options}=require('./skin-bases.cjs');
const {check,num,int,list,vec,tessellate}=require('./skin-surfaces.cjs');

/** @typedef {Record<string,any>} Fields
 * @typedef {{spec:any,errors:Array<{path:string,reason:string}>}} Result */
const limits=Object.freeze({maxBytes:131072,maxParts:192,maxColors:64,maxTriangles:6000,
  maxDynamic:1800,maxPixels:2048,maxJoints:24,maxDepth:5,rig:'shared-rider-v2'});
const anchors=['body','back','head','neck','leftHand','rightHand','leftFoot','rightFoot'];
const isObject=/** @param {any} o */ o=>o!==null&&typeof o==='object'&&!Array.isArray(o);
const safeName=/** @param {unknown} s */ s=>typeof s==='string'&&/^[a-z][a-z0-9_-]{0,47}$/.test(s)&&s!=='constructor';
const baseKinds=['box','ellipsoid','tube','bevel-box'];
const enc=new TextEncoder();
/** @param {unknown} o */
const bytes=o=>enc.encode(JSON.stringify(o)).length;
/** @param {any} value @param {number} [depth] */
function dataOnly(value,depth=0){
  check(depth<=12,'too deeply nested');
  if(typeof value==='number')check(Number.isFinite(value),'non-finite number');
  if(typeof value==='string')check(value.length<=128&&!/[\u0000-\u001f]/.test(value),'invalid string');
  if(value&&typeof value==='object')for(const [key,v] of Object.entries(value)){
    check(!['__proto__','constructor','prototype','script','src','url','shader'].includes(key),'invalid field');
    dataOnly(v,depth+1);
  }
}
/** @param {any} v */
function frozen(v) {
  if(isObject(v)||Array.isArray(v)){ for(const item of Object.values(v))frozen(item);Object.freeze(v); }
  return v;
}
/** @param {Fields} p */
function mirrored(p){
  const copy=JSON.parse(JSON.stringify(p));
  copy.id=p.mirror;
  copy.anchor=/** @type {Record<string,string>} */ ({leftHand:'rightHand',rightHand:'leftHand',leftFoot:'rightFoot',rightFoot:'leftFoot'})[p.anchor]??p.anchor;
  copy.yaw=p.yaw?-p.yaw:0;
  for(const field of ['center','from','to','bend'])if(copy[field])copy[field][2]*=-1;
  for(const field of ['vertices','sections','path','corners'])if(copy[field])for(const row of copy[field])row[2]*=-1;
  if(copy.faces)for(const face of copy.faces)face.reverse();
  if(copy.motion)copy.motion.pivot[2]*=-1;
  return JSON.parse(JSON.stringify(copy));
}
/** Rotations on a validated chain, outermost joint first in the file.
 * @param {Fields} m */
function motion(m){
  check(isObject(m)&&['x','y','z'].includes(m.axis),'invalid motion');
  return {axis:m.axis,pivot:vec(m.pivot),amount:num(m.amount,-.25,.25),phase:num(m.phase??0,-7,7)};
}
const canonical=new WeakSet();
const cache=new WeakMap();
/** @param {Fields} p */
function surface(p){
  if(baseKinds.includes(p.primitive))return null;
  let data=cache.get(p);
  if(!data){data=tessellate(p);cache.set(p,data);}
  return data;
}
/** @param {Fields} p */
function cost(p){
  if(p.primitive==='ellipsoid')return 2*p.sides*(Math.ceil(p.sides*.6)-1);
  if(p.primitive==='tube')return 4*p.sides;
  if(p.primitive==='box')return 12;
  if(p.primitive==='bevel-box')return 44;
  return surface(p).faces.length;
}
/** @type {Record<string,string[]>} */
const shapes={
  ellipsoid:['center','size','sides'],box:['center','size'],'bevel-box':['center','size'],
  tube:['from','to','radius','radius2','sides'],loft:['sections','sides','capped'],
  sweep:['path','sides','steps','capped'],mesh:['vertices','faces'],
  patch:['corners','bend','steps','pixels'],decal:['corners','bend','steps','pixels'],
  extrude:['outline','size','center'],wedge:['size','center'],
  ring:['center','radius','width','span','steps','sides'],arc:['center','radius','width','span','steps','sides'],
};
for(const k of ['cylinder','cone','capsule','prism'])shapes[k]=shapes.tube;
const common=['id','primitive','material','anchor','yaw','roll','bands','pattern','vertexColors','finish','motion','joint','bind'];
/** @param {Fields} raw @param {Fields} palette @param {Map<string,any>} nodes */
function part(raw,palette,nodes){
  check(isObject(raw)&&safeName(raw.id),'invalid part id');
  const shape=raw.primitive;
  check(typeof shape==='string'&&Object.hasOwn(shapes,shape),'unknown primitive');
  for(const key of Object.keys(raw))check(common.includes(key)||shapes[shape].includes(key),'unknown '+shape+' field '+key);
  const valid=/** @param {unknown} k */ k=>typeof k==='string'&&Object.hasOwn(palette,k);
  check(valid(raw.material),'unknown material');
  /** @type {Fields} */
  const p={...raw,anchor:raw.anchor??'body',yaw:num(raw.yaw??0,-13,13),roll:num(raw.roll??0,-13,13)};
  check(anchors.includes(p.anchor),'unknown anchor');
  if(p.bind!==undefined)check(['upper','lower','end'].includes(p.bind)&&anchors.indexOf(p.anchor)>=4,'invalid limb binding');
  if(p.finish!==undefined)check(['matte','metal','glass','glow'].includes(p.finish),'invalid finish');
  if(p.capped!==undefined)check(typeof p.capped==='boolean','expected boolean');
  if(p.motion!==undefined)p.motion=motion(p.motion);
  if(p.joint!==undefined)check(nodes.has(p.joint),'unknown joint');
  if(p.joint||p.motion)check(anchors.indexOf(p.anchor)<4,'motion requires torso/head anchor');
  if(baseKinds.includes(shape)){
    check(!p.vertexColors&&!p.pattern&&!p.bands,'use a surface for patterns');
    if(shape==='tube'){
      p.from=vec(p.from);p.to=vec(p.to);p.radius=num(p.radius,.002,.205);p.radius2=num(p.radius2??p.radius,.002,.205);
      check(Math.hypot(...vec(p.to).map((x,i)=>x-p.from[i]))>.0001,'tube length');
      p.sides=int(p.sides??10,3,24);
    } else {
      p.center=vec(p.center);p.size=vec(p.size,3,.002,shape==='ellipsoid'?.48:.96);
      if(shape==='ellipsoid')p.sides=int(p.sides??12,5,24);
    }
  } else {
    const s=surface(p);
    check(s.colors.every(valid)&&s.tint.every(valid),'invalid surface color');
  }
  return p;
}
/** @param {Fields} p @param {Fields} rules @returns {{low:number[], high:number[]}} */
function boundsFor(p,rules) {
  const s=surface(p);
  if(!s) {
    const {low,high}=rules.envelope([p],rules.defaults);
    return {low,high};
  }
  const low=[Infinity,Infinity,Infinity],high=[-Infinity,-Infinity,-Infinity];
  for(const point of s.vertices)for(let i=0;i<3;i++){
    low[i]=Math.min(low[i],point[i]);high[i]=Math.max(high[i],point[i]);
  }
  return {low,high};
}
/** Canonical v2 files always carry expanded parts. Recipes and mirrors
 * are import conveniences, never executable payloads or network dependencies.
 * @param {Fields} source @param {Fields} rules @returns {Result} */
function parse(source,rules){
  let path='spec';
  try {
    if(canonical.has(source))return {spec:source,errors:[]};
    check(isObject(source)&&source.schemaVersion===2&&bytes(source)<=limits.maxBytes,'invalid v2 size/version');
    dataOnly(source);
    const raw=JSON.parse(JSON.stringify(source));
    // Pasted quota reminders never override the admission policy.
    for(const [key,limit] of Object.entries(limits))if(key!=='rig'&&raw[key]===limit)delete raw[key];
    for(const field of Object.keys(raw))check(['schemaVersion','id','label','base','palette','parts','paint','model','class','rig','allowedVehicles','triangleBudget','proportions','bounds','unlock','headMode','limbMode','animationProfile','accessories','omit','joints'].includes(field),'unknown field '+field);
    check((raw.class===undefined||raw.class==='model')&&(raw.rig===undefined||raw.rig===limits.rig),'class/rig mismatch');
    check(raw.model===undefined||(raw.model?.version===2&&!raw.parts),'invalid model version');
    path='id';
    check(typeof raw.id==='string'&&rules.id.test(raw.id)&&!rules.retired.includes(raw.id)&&raw.id!=='default','invalid or reserved ID');
    path='label';
    const label=raw.label??raw.id;
    check(typeof label==='string'&&label.trim()&&label.length<=64,'invalid label');
    path='base';
    const base=raw.base===undefined?{palette:{},parts:[]}:makeBase(raw.base);
    path='palette';
    check(isObject(raw.palette??{}),'expected palette');
    const palette={...base.palette,...raw.palette};
    check(Object.keys(palette).length<=limits.maxColors,'too many colors');
    for(const [k,v] of Object.entries(palette)){
      path='palette.'+k;
      check(/^[a-z][a-zA-Z0-9_-]{0,31}$/.test(k)&&typeof v==='string'&&/^#[\da-f]{6}$/i.test(v),'expected #RRGGBB');
    }
    path='model.joints';
    const nodes=new Map();
    for(const j of list(raw.model?.joints??raw.joints??[],0,limits.maxJoints)){
      check(safeName(j.id)&&!nodes.has(j.id),'invalid joint id');
      const parent=j.parent??null;
      check(parent===null||nodes.has(parent),'parent must precede child');
      const chain=parent?nodes.get(parent).chain:[];
      check(chain.length<limits.maxDepth,'joint depth exceeded');
      const m=motion(j);
      nodes.set(j.id,{definition:{id:j.id,parent,...m},chain:[m,...chain]});
    }
    path='omit';
    const omit=list(raw.omit??[],0,limits.maxParts);
    check(omit.every(id=>base.parts.some(p=>p.id===id)),'omit must reference a base part');
    const all=new Map(base.parts.filter(p=>!omit.includes(p.id)).map(p=>[p.id,p]));
    const seen=new Set();
    const input=list(raw.model?.parts??raw.parts??[],0,limits.maxParts);
    const origin=new Map();
    for(const [i,p] of input.entries()){
      path=(raw.model?'model.parts[':'parts[')+i+']';
      check(isObject(p)&&safeName(p.id),'invalid part');
      const pair=p.mirror===undefined?[p]:[p,mirrored(p)];
      for(const q of pair){
        delete q.mirror;
        check(!seen.has(q.id),'duplicate part id');
        seen.add(q.id);all.set(q.id,q);origin.set(q.id,path);
      }
    }
    path='paint';
    if(raw.paint!==undefined){
      check(isObject(raw.paint),'expected part to palette mapping');
      for(const [key,ink] of Object.entries(raw.paint)){
        path='paint.'+key;
        check(all.has(key)&&typeof ink==='string'&&Object.hasOwn(palette,ink),'unknown part or color');
        const p=all.get(key);p.material=ink;
        if(p.bands)delete p.bands;
      }
    }
    check(all.size>=1&&all.size<=limits.maxParts,'expected 1…192 parts');
    const parts=[],joints=Array.from(nodes.values(),j=>j.definition);
    let triangles=0,dynamic=0,pixels=0,solid=false,glow=0,glass=0;
    const lo=[Infinity,Infinity,Infinity],hi=[-Infinity,-Infinity,-Infinity];
    for(const [id,value] of all){
      path=origin.get(id)??'base.'+id;
      const p=part(value,palette,nodes);
      const count=cost(p);
      triangles+=count;
      if(p.joint||p.motion||anchors.indexOf(p.anchor)>=4)dynamic+=count;
      if(p.pixels)pixels+=p.pixels.length*p.pixels[0].length;
      check(triangles<=limits.maxTriangles,'over 6000 triangles');
      check(dynamic<=limits.maxDynamic,'over 1800 animated triangles');
      check(pixels<=limits.maxPixels,'pixel budget exceeded');
      const {low,high}=boundsFor(p,rules);
      const size=high.map((x,i)=>x-low[i]),center=high.map((x,i)=>(low[i]+x)*.5);
      const chain=[...(p.motion?[p.motion]:[]),...(nodes.get(p.joint)?.chain??[])];
      let swing=0;
      for(const m of chain) {
        const radius=Math.hypot(...center.map((x,i)=>Math.abs(x-m.pivot[i])+size[i]*.5));
        swing+=(radius+swing)*Math.abs(m.amount);
      }
      check(swing<=.19,'excessive joint travel');
      if(p.finish==='glow'||p.finish==='glass') {
        const area=Math.max(size[0]*size[1],size[1]*size[2],size[2]*size[0]);
        if(p.finish==='glass')glass+=area;
        else glow+=area;
        check(glass<=.14,'glass area exceeded');
      }
      for(let k=0;k<3;k++){
        lo[k]=Math.min(lo[k],low[k]-swing);hi[k]=Math.max(hi[k],high[k]+swing);
        check(lo[k]>=[-.86,.14,-.64][k]&&hi[k]<=[.72,2.16,.64][k],'outside rider space');
      }
      if(anchors.indexOf(p.anchor)>=4)check(Math.max(...size)<=.68&&high[1]<=1.65,'limb size');
      if(!chain.length&&['body','back'].includes(p.anchor)&&p.finish!=='glass'&&
        ['box','ellipsoid','bevel-box','loft'].includes(p.primitive)&&size[0]>=.14&&size[1]>=.18&&size[2]>=.16&&
        Math.abs(center[0]+.14)<.27&&center[1]>=.99&&low[1]<=1.18&&high[1]>=1.13&&Math.abs(center[2])<.16){
        solid=p.primitive!=='loft'||p.sections.filter(/** @param {number[]} s */ s=>s[3]>=.07&&s[4]>=.08).some(
          (/** @type {number[]} */ row,/** @type {number} */ i,/** @type {number[][]} */ rows)=>i>0&&Math.abs(rows[0][1]-row[1])>=.12)||solid;
      }
      if(chain.length)Object.defineProperty(p,'chain',{value:frozen(chain)});
      if(!baseKinds.includes(p.primitive)){
        const geometry=frozen(surface(p));
        cache.set(p,geometry);
        Object.defineProperty(p,'geometry',{value:geometry});
      }
      Object.defineProperty(p,'v2',{value:true});
      parts.push(p);
    }
    // A thin loop and a solid panel can share the same bounds. Scale light
    // energy conservatively instead of losing an entire otherwise valid model.
    for(const p of parts)if(p.finish==='glow')Object.defineProperty(p,'intensity',{value:Math.min(1,.14/glow)});
    path='model.parts';
    check(solid,'visible torso required (body: box, ellipsoid, bevel-box or loft)');
    check(hi[0]-lo[0]<=1.36&&hi[2]-lo[2]<=1.2&&hi[1]-lo[1]>=.34,'rider span');
    path='triangleBudget';
    const budget=int(raw.triangleBudget??limits.maxTriangles,1,limits.maxTriangles);
    check(triangles<=budget,'declared budget exceeded');
    path='allowedVehicles';
    const vehicles=list(raw.allowedVehicles??rules.vehicles,1,4);
    check(vehicles.every(v=>rules.vehicles.includes(v))&&new Set(vehicles).size===vehicles.length,'invalid vehicles');
    const spec={schemaVersion:2,id:raw.id,label:label.trim(),class:'model',rig:limits.rig,palette,proportions:{...rules.defaults},
      headMode:'integrated',limbMode:'full',animationProfile:'seated-soft',accessories:[],allowedVehicles:[...vehicles],
      bounds:{depth:hi[0]-lo[0],height:hi[1]-lo[1],width:hi[2]-lo[2]},triangleBudget:budget,model:{version:2,parts,joints},unlock:null};
    path='model';
    check(bytes(spec)<=limits.maxBytes,'expanded model exceeds 128 KiB');
    canonical.add(frozen(spec));
    return {spec,errors:[]};
  } catch(e) {
    return {spec:null,errors:[{path,reason:e instanceof Error?e.message:'invalid skin'}]};
  }
}
module.exports={limits,parse,cost,options,boundsFor,surface};
