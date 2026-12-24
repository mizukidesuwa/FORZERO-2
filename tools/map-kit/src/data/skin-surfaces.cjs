// @ts-check
'use strict';

/**
 * QSS 2 surfaces use rider-local metres. No evaluation of expressions or
 * external resources. Validation and drawing share the exact tessellation.
 * @typedef {number[]} Point
 * @typedef {{vertices:Point[], faces:number[][], colors:string[], tint:string[]}} Surface
 * @typedef {Record<string,any>} Fields
 */
/** @param {unknown} value @param {string} [reason] */
function check(value,reason='invalid value') { if(!value) throw new RangeError(reason); }
/** @param {any} v @param {number} min @param {number} max */
function num(v,min,max) {
  check(Number.isFinite(v) && v>=min && v<=max, 'expected '+min+'…'+max);
  return Number(v);
}
/** @param {any} v @param {number} min @param {number} max */
function int(v,min,max) { check(Number.isInteger(v),'integer required'); return num(v,min,max); }
/** @param {any} v @param {number} min @param {number} max @returns {any[]} */
function list(v,min,max) { check(Array.isArray(v)&&v.length>=min&&v.length<=max,'array length '+min+'…'+max); return v; }
/** @param {any} v @param {number} [n] @param {number} [lo] @param {number} [hi] @returns {Point} */
function vec(v,n=3,lo=-2.5,hi=2.5) { return list(v,n,n).map(k=>num(k,lo,hi)); }
/** @param {Point} a @param {Point} b */
function sub(a,b){ return a.map((x,i)=>x-b[i]); }
/** @param {Point} a @param {Point} b */
function cross(a,b){return [a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];}
/** @param {Point} a */
function unit(a){const len=Math.hypot(...a);check(len>1e-7,'coincident path or collinear face');return a.map(x=>x/len);}
/** @param {Point} p @param {Point} c @param {number} roll @param {number} yaw */
function rotate(p,c,roll,yaw) {
  const x=p[0]*Math.cos(roll)-p[1]*Math.sin(roll), y=p[0]*Math.sin(roll)+p[1]*Math.cos(roll);
  return [c[0]+x*Math.cos(yaw)+p[2]*Math.sin(yaw),c[1]+y,c[2]-x*Math.sin(yaw)+p[2]*Math.cos(yaw)];
}

/** Build bounded, indexed triangles. Palette refs remain symbolic until emission.
 * @param {Fields} p @returns {Surface} */
function tessellate(p) {
  /** @type {Surface} */
  const out={vertices:[],faces:[],colors:[],tint:[]};
  const {vertices:v,faces:f,colors}=out;
  const sides=int(p.sides??10,3,24);
  const bands=p.bands===undefined?[]:list(p.bands,1,64);
  const pattern=p.pattern??'bands';
  check(['bands','stripe','check'].includes(pattern),'unknown pattern');
  const shape=p.primitive;
  /** @param {number} a @param {number} b @param {number} c @param {number} i @param {number} j */
  const face=(a,b,c,i,j)=>{
    check(f.length<2048,'surface exceeds 2048 triangles');
    const band=pattern==='stripe'?j:pattern==='check'?i+j:i;
    f.push([a,b,c]); colors.push(bands.length?bands[band%bands.length]:p.material);
  };
  /** @param {number} n @param {number} rows @param {boolean} closed @param {boolean} capped */
  function connect(n,rows,closed,capped){
    for(let i=0;i<rows-1;i++) for(let j=0;j<(closed?n:n-1);j++){
      const a=i*n+j,b=i*n+(j+1)%n;
      face(a,b,b+n,i,j);face(a,b+n,a+n,i,j);
    }
    if (capped) for(let j=1;j<n-1;j++){
      const b=(rows-1)*n;
      face(0,j+1,j,0,j);face(b,b+j,b+j+1,rows-2,j);
    }
  }
  if(shape==='mesh'){
    v.push(...list(p.vertices,3,1152).map(x=>vec(x)));
    for(const [i,tri] of list(p.faces,1,2048).entries()) {
      const [a,b,c]=list(tri,3,3).map(k=>int(k,0,v.length-1));
      unit(cross(sub(v[b],v[a]),sub(v[c],v[a])));
      face(a,b,c,i,i);
    }
  } else if(shape==='patch'||shape==='decal') {
    const [a,b,c,d]=list(p.corners,4,4).map(x=>vec(x));
    const grid=p.pixels===undefined?null:list(p.pixels,1,32);
    const h=grid?.length??int(p.steps??4,1,24),w=grid?list(grid[0],1,32).length:h;
    const bend=vec(p.bend??[0,0,0],3,-.25,.25);
    for(let i=0;i<=h;i++)for(let j=0;j<=w;j++){
      const u=j/w,t=i/h;
      v.push(a.map((x,k)=>(1-t)*((1-u)*x+u*b[k])+t*((1-u)*d[k]+u*c[k])+bend[k]*16*u*(1-u)*t*(1-t)));
    }
    connect(w+1,h+1,false,false);
    if(grid) for(let i=0;i<h;i++)for(const [j,key] of list(grid[i],w,w).entries()) {
      colors[(i*w+j)*2]=colors[(i*w+j)*2+1]=key;
    }
  } else if(shape==='extrude'||shape==='wedge') {
    const poly=shape==='wedge'?[[.5,-.5],[-.5,.5],[-.5,-.5]]:list(p.outline,3,32).map(x=>vec(x,2));
    const size=vec(p.size,3,.002,1.2),c=vec(p.center);
    for(const z of [-.5,.5])for(const [x,y] of poly) v.push(rotate([x*size[0],y*size[1],z*size[2]],c,p.roll,p.yaw));
    connect(poly.length,2,true,true);
  } else if(shape==='loft') {
    // Cross sections [x,y,z,depth radius,half-width,fore-aft tilt,twist].
    const rows=list(p.sections,2,32);
    for(const row of rows) {
      const [x,y,z,rx,rz,tilt=0,twist=0]=list(row,5,7);
      const c=vec([x,y,z]); num(rx,.002,.62);num(rz,.002,.62);num(tilt,-.35,.35);num(twist,-7,7);
      for(let j=0;j<sides;j++){
        const a=-j*2*Math.PI/sides;
        v.push(rotate([rx*Math.cos(a),tilt*Math.cos(a),rz*Math.sin(a)],c,0,twist));
      }
    }
    connect(sides,rows.length,true,p.capped!==false);
  } else if(['sweep','cone','prism','cylinder','ring','arc','capsule'].includes(shape)){
    /** @type {number[][]} */
    let path=[];
    if(shape==='sweep'){
      path=list(p.path,2,48).map(row=>{
        const [x,y,z,r,w=r,twist=0]=list(row,4,6);
        return [...vec([x,y,z]),num(r,.001,.4),num(w,.001,.4),num(twist,-7,7)];
      });
      const steps=int(p.steps??1,1,6);
      if(steps>1){
        const knots=path;
        check((knots.length-1)*steps<=64,'too many curve segments');
        path=[knots[0]];
        for(let i=0;i<knots.length-1;i++)for(let j=1;j<=steps;j++){
          const t=j/steps;
          path.push(knots[i].map((a,k)=>{
            const b=knots[i+1][k];
            if(k>=3) return a+(b-a)*t;
            const l=knots[Math.max(0,i-1)][k],r=knots[Math.min(knots.length-1,i+2)][k];
            return a+.5*t*(b-l+t*(2*l-5*a+4*b-r+t*(3*(a-b)+r-l)));
          }));
        }
      }
    } else if(shape==='ring'||shape==='arc'){
      const c=vec(p.center),r=num(p.radius,.01,.56),w=num(p.width,.002,r*.8),span=num(p.span??2*Math.PI,.05,2*Math.PI);
      const n=int(p.steps??16,4,40);
      for(let i=0;i<=n;i++)path.push([...rotate([r*Math.cos(span*i/n),r*Math.sin(span*i/n),0],c,p.roll,p.yaw),w,w,0]);
    } else {
      const a=vec(p.from),b=vec(p.to),r=num(p.radius,.003,.35),end=num(p.radius2??(shape==='cone'?.002:r),.002,.4);
      path=[[...a,r,r,0],[...b,end,end,0]];
      if(shape==='capsule'){
        const dir=unit(sub(b,a));
        for(const t of [.7,.98]) {
          const s=Math.sqrt(1-t*t);
          path.unshift([...a.map((x,i)=>x-dir[i]*r*t),r*s,r*s,0]);
          path.push([...b.map((x,i)=>x+dir[i]*end*t),end*s,end*s,0]);
        }
      }
    }
    let axis=[0,0,1];
    for(let i=0;i<path.length;i++){
      const point=path[i], tangent=unit(sub(path[Math.min(i+1,path.length-1)].slice(0,3),path[Math.max(0,i-1)]));
      if(Math.abs(tangent.reduce((sum,x,k)=>sum+x*axis[k],0))>.99)axis=Math.abs(tangent[0])<.8?[1,0,0]:[0,1,0];
      const across=unit(cross(tangent,axis));
      axis=cross(across,tangent);
      for(let j=0;j<sides;j++) {
        const a=j*2*Math.PI/sides+point[5];
        v.push(tangent.map((_,k)=>point[k]+axis[k]*Math.cos(a)*point[3]+across[k]*Math.sin(a)*point[4]));
      }
    }
    connect(sides,path.length,true,p.capped!==false&&shape!=='ring');
  } else throw new RangeError('unknown primitive');
  if(p.vertexColors!==undefined)out.tint=list(p.vertexColors,v.length,v.length);
  check(v.length<=2048,'surface exceeds 2048 vertices');
  return out;
}
module.exports={tessellate,check,int,num,vec,list,sub,cross,unit,rotate};
