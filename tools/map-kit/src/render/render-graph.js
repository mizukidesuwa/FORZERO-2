// @ts-check
/** @typedef {{name:string, reads:string[], writes:string[]}} Pass */
/** @typedef {Record<string,()=>void>} Commands */

/** Compile single-assignment resources. In-place updates use successive names
 * for the same attachment. Only the owner of a physical attachment releases it.
 * @param {Pass[]} passes @param {string[]} inputs @param {string[]} outputs */
export function compileGraph(passes,inputs,outputs) {
  const imported=new Set(inputs), exported=new Set(outputs);
  const names=new Set();
  /** @type {Map<string,Pass>} */
  const writers=new Map();
  for(const pass of passes) {
    if(names.has(pass.name)) throw Error('Duplicate pass '+pass.name);
    names.add(pass.name);
    for(const resource of pass.writes){
      if(imported.has(resource)||writers.has(resource)) throw Error('Duplicate producer '+resource);
      writers.set(resource,pass);
    }
  }
  /** @type {Pass[]} */
  const order=[];
  const active=new Set(),done=new Set();
  /** @param {string} resource */
  function visit(resource){
    if(imported.has(resource)) return;
    const pass=writers.get(resource);
    if(!pass) throw Error('Unbound resource '+resource);
    if(done.has(pass))return;
    if(active.has(pass))throw Error('Pass cycle at '+pass.name);
    active.add(pass);
    for(const dep of pass.reads) visit(dep);
    active.delete(pass);
    done.add(pass);
    order.push(pass);
  }
  for(const output of outputs)visit(output);
  const steps=order.map(p=>p.name);
  /** @type {Map<string,number>} */
  const last=new Map();
  order.forEach((pass,i)=>{
    for(const key of [...pass.writes,...pass.reads]) if(!imported.has(key)&&!exported.has(key))last.set(key,i);
  });
  const retire=steps.map(()=>/** @type {string[]} */([]));
  last.forEach((i,key)=>retire[i].push(key));
  return {
    steps:Object.freeze(steps),
    /** @param {Commands} commands @param {(key:string)=>void} [release] */
    execute(commands,release) {
      for(let i=0;i<steps.length;i++){
        commands[steps[i]]();
        if(release)for(const resource of retire[i])release(resource);
      }
    },
  };
}

/** @typedef {{near:boolean, wet:boolean, field:boolean, mirror:boolean, rain:boolean, controls:boolean,volume?:boolean}} Layout */
/** @type {Map<number,ReturnType<typeof compileGraph>>} */
const compiled=new Map();
/** @param {Layout} flags */
export function sceneGraph({near,wet,field,mirror,rain,controls,volume=false}){
  const key=+near | +wet<<1 | +field<<2 | +mirror<<3 | +rain<<4 | +controls<<5 | +volume<<6;
  let graph=compiled.get(key);
  if(graph)return graph;
  const light=['farDepth',...(near?['nearDepth']:[]),...(field?[volume?'volumeLight':'irradiance']:[])];
  // An attachment is versioned on each blended or depth-tested write.
  graph=compileGraph([
    {name:'present',reads:[controls?'controls': 'particles'],writes:['screen']},
    {name:'visibility',reads:['world','camera'],writes:['visible','actors']},
    {name:'indirect',reads:['visible'],writes:['irradiance']},
    {name:'volume',reads:['irradiance'],writes:['volumeLight']},
    {name:'terrain',reads:['visible'],writes:['relief']},
    {name:'farShadow',reads:['visible'],writes:['farDepth']},
    {name:'nearShadow',reads:['actors','farDepth'],writes:['nearDepth']},
    {name:'reflection',reads:light,writes:['lake']},
    {name:'begin',reads:[...light,'relief',...(mirror?['lake']:[])],writes:['hdr']},
    {name:'opaque',reads:['hdr','visible','actors'],writes:['scenery']},
    {name:'capture',reads:['scenery'],writes:['wetView']},
    {name:'surfaces',reads:['scenery',...(wet?['wetView']:[]),'actors','relief'],writes:['paved']},
    {name:'puddles',reads:['paved'],writes:['standingWater']},
    {name:'effects',reads:[rain?'standingWater':'paved'],writes:['particles']},
    {name:'cockpit',reads:['particles'],writes:['controls']},
  ],['world','camera'],['screen']);
  compiled.set(key,graph);
  return graph;
}

/** @typedef {{ao:boolean,paired:boolean,bloom:boolean,compact:boolean,reduced:boolean,fxaa:boolean,focus?:boolean}} PostOptions */
/** @type {Map<number,ReturnType<typeof compileGraph>>} */
const outputs=new Map();
/** @param {PostOptions} opts */
export function presentationGraph({ao,paired,bloom,compact,reduced,fxaa,focus=false}){
  const key=+ao | +paired<<1 | +bloom<<2 | +compact<<3 | +reduced<<4 | +fxaa<<5 | +focus<<6;
  let graph=outputs.get(key);
  if(graph)return graph;
  const pair=ao&&paired&&bloom&&!compact;
  const highlights=compact?'bright':'glow';
  graph=compileGraph([
    {name:'resolve',reads:['scene'],writes:['hdr','depth','samples']},
    {name:'occlusion',reads:['depth',...(pair?['hdr']:[])],writes:pair?['raw','bright']:['raw']},
    {name:'prefilter',reads:['hdr'],writes:pair?[]:['bright']},
    {name:'downHalf',reads:['bright'],writes:['middle']},
    {name:'downQuarter',reads:['middle'],writes:['small']},
    {name:'upHalf',reads:['small','middle'],writes:['halo']},
    {name:'upFull',reads:['halo','bright'],writes:pair?[]:['glow']},
    {name:'blur',reads:pair?['raw','halo','bright']:['raw'],writes:pair?['ao','glow']:['ao']},
    {name:'tone',reads:['hdr',...(focus?['depth']:[]),...(ao?['ao']:[]),...(bloom?[highlights]:[])],writes:['mapped']},
    {name:'fxaa',reads:['mapped'],writes:['filtered']},
    {name:'upscale',reads:['hdr'],writes:['scaled']},
  ],['scene'],[reduced?'scaled':fxaa?'filtered':'mapped']);
  outputs.set(key,graph);
  return graph;
}
