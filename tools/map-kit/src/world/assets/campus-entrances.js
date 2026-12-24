// @ts-check
import { cross, normalize, subtract } from '../../core/math.js';

/**
 * @typedef {Pick<import('../../core/shape.js').Shape, 'box'|'quad'|'triangle'|'tube'|'ellipsoid'>} EntranceMesh
 * @typedef {{name:string, form:string, accent:string, yaw:number, point:(u:number,y:number,v:number)=>number[]}} Gate
 * @typedef {{scenery: EntranceMesh, foliage: Pick<EntranceMesh,'ellipsoid'>,
 *   solid:(u:number,v:number,w:number,d:number,height:number)=>void,
 *   plaque:(text:string,u:number,y:number,v:number,w:number,h:number,reverse:boolean,vertical:boolean)=>void}} GateSinks
 */

/** @param {Gate} gate @param {GateSinks} sinks */
export function emitCampusEntrance({ name, form, yaw, point:p, accent }, { scenery, foliage, solid, plaque }) {
  const pale = '#dddace', cap = '#f0ebdc', bronze = '#434f4e', sill = '#918d83', glass = '#50747b';
  const sides = [-1, 1];
  /** @type {(u:number,y:number,v:number,w:number,h:number,d:number,color:string)=>void} */
  const box = (u,y,v,w,h,d,color) => scenery.box(p(u,y,v),[w,h,d],color,yaw);
  /** @type {EntranceMesh['quad']} */
  const panel = (a,b,c,d,color) => scenery.quad(a,b,c,d,color,normalize(cross(subtract(b,a),subtract(c,a))));
  /** @param {string} text @param {number} u @param {number} y @param {number} v @param {number} w @param {number} h */
  const label = (text,u,y,v,w,h,reverse=false,vertical=false) => plaque(text,u,y,v,w,h,reverse,vertical);
  /** @param {number} u @param {number} v @param {number} w */
  function planting(u,v,w) {
    box(u,.16,v,w,.31,.78,sill);
    box(u,.33,v,w+.08,.07,.85,pale);
    box(u,.43,v,w-.12,.2,.68,'#627c47');
    for (let i=-2; i<=2; i++) {
      const x=u+i*w*.18;
      foliage.ellipsoid(p(x,.56,v),[w*.13,.22,.35],i%2?'#8ca451':'#718f44',6,3,0,yaw);
      foliage.ellipsoid(p(x+.07,.74,v+.08),[w*.046,.08,.14],i%2?'#b94f65':'#e58679',5,2);
    }
    solid(u,v,w,.78,.63);
  }
  /** @param {number} u @param {number} v @param {number} w @param {number} d */
  function booth(u,v,w,d,round=false) {
    const h = 2.84;
    if (round) {
      /** @type {(lo:number,hi:number,r:number,color:string)=>void} */
      const drum = (lo,hi,r,color) => scenery.tube(p(u,lo,v),p(u,hi,v),r,r,color,16);
      drum(0,.62,w/2,sill);
      drum(.62,2.66,w/2-.065,glass);
      drum(2.66,h,w/2+.11,pale);
      for (let i=0;i<12;i++) {
        const a=i*Math.PI/6;
        box(u+Math.cos(a)*(w/2-.05),1.64,v+Math.sin(a)*(w/2-.05),.08,2.04,.08,bronze);
      }
    } else {
      box(u,.3,v,w,.6,d,sill);
      box(u,1.6,v,w-.1,2,d-.1,glass);
      for(const side of sides) {
        for(const i of [-1,0,1]) box(u+i*(w-.09)/2,1.6,v+side*(d-.08)/2,.072,2,.078,bronze);
        box(u+side*(w-.08)/2,1.6,v,.08,2,.06,bronze);
      }
      box(u,2.64,v,w+.15,.08,d+.15,bronze);
      box(u,2.76,v,w+.42,.16,d+.44,pale);
    }
    solid(u,v,w,d,h);
  }
  if (form === 'west') {
    // A low granite inscription between the diverging drives. Keep the long
    // axis clear above the stone so the sundial is visible from Nanhai Avenue.
    box(0,.15,3.66,3.62,.29,1.67,sill);
    box(0,.36,3.66,3.48,.13,1.36,'#764738');
    box(0,1.16,3.66,3.38,1.47,.91,accent);
    box(0,1.95,3.66,3.45,.11,.99,'#c5896e');
    solid(0,3.66,3.62,1.67,2);
    for (const s of sides) {
      label('深圳大学',0,1.16,3.66+s*.477,3.32,1.39,s<0);
      booth(s*10.62,5.96,2.45,2.22);
      // Curved white tiled cheeks, continuous dark plinth and pale coping.
      const plan = [[13.71,6.41],[13.71,6.93],[16.76,6.93],[16.76,8.05],[13.7,8.63],[11.6,9.30],[9.52,9.30]];
      for(let i=1;i<=8;i++) {
        const a=Math.PI*i/8;
        plan.push([9.52-1.74*Math.sin(a),7.85+1.45*Math.cos(a)]);
      }
      plan.push([12.4,6.4]);
      for(let i=0;i<plan.length;i++) {
        const a=plan[i], b=plan[(i+1)%plan.length];
        const left=s>0?a:b,right=s>0?b:a;
        /** @param {number[]} q @param {number} h */
        const edge=(q,h)=>p(s*q[0],h,q[1]);
        for(const [lo,hi,col] of /** @type {[number,number,string][]} */ ([[0,.3,sill],[.3,2.1,pale],[2.1,2.24,cap]]))
          panel(edge(right,lo),edge(left,lo),edge(left,hi),edge(right,hi),col);
        scenery.triangle(p(s*11,2.24,7.18),edge(right,2.24),edge(left,2.24),cap);
      }
      solid(s*9.64,7.85,3.73,2.90,2.24);
      solid(s*12.26,7.52,2.90,2.22,2.24);
      // Retain the outer shoulder and wind shadow along the ring start.
      solid(s*15.08,7.49,3.37,1.12,2.24);
      for(let i=0;i<6;i++) box(s*(9.1+i*.27),2.93,5.88,.11,.18,3.44,bronze);
      label(name,s*10.54,1.36,9.33,1.84,.68);
      label(name,s*10.62,1.48,4.82,2.12,.7,true);
      planting(s*9.96,9.74,2.64);
    }
    return;
  }
  if (form === 'fold') {
    // Faceted silver portal with a continuous folded soffit above two glass drums.
    const profile = [[-8.25,4.12],[-5.55,4.96],[-2,4.52],[2.31,3.97],[5.82,4.91],[8.25,4.22]];
    for (const s of sides) {
      booth(s*6.57,0,3.27,3.27,true);
      scenery.tube(p(s*6.57,2.84,0),p(s*6.57,5.1,0),1.46,1.46,'#969b99',16);
      box(s*9,3.31,0,1.5,6.62,4.36,'#9ba5a6');
      solid(s*9,0,1.5,4.36,6.62);
      label('深圳大学',s*9,2.3,s*2.21,.71,2.68,s<0,true);
      label(name,-s*9,2.3,s*2.21,.7,2.04,s<0,true);
      for (let i=0; i<profile.length-1; i++) {
        const [a,ha]=profile[i], [b,hb]=profile[i+1], v=s*2.18;
        const l=s>0?a:b,r=s>0?b:a;
        panel(p(l,s>0?ha:hb,v),p(r,s>0?hb:ha,v),p(r,6.62,v),p(l,6.62,v),i%2?'#a3acac':'#afb8b8');
        if (s===1) panel(p(a,ha,-2.18),p(b,hb,-2.18),p(b,hb,2.18),p(a,ha,2.18),'#777d78');
      }
      for (let i=0;i<5;i++) box(0,5.26+i*.29,s*2.22,19.55,.055,.08,'#d7ddda');
    }
    box(0,6.7,0,19.65,.16,4.55,cap);
    return;
  }
  if (form === 'towers') {
    for(const s of sides) {
      booth(s*6.23,-.56,2.5,2.8);
      box(s*7.81,1.6,-.48,1.02,3.2,3.78,accent);
      solid(s*7.81,-.48,1.02,3.78,7.5);
      for(const d of [-1.66,.7]) box(s*7.81,5.5,d,1.02,4.6,1.42,'#827e77');
      box(s*7.81,4.91,-.48,.84,2.12,1.03,'#827e77');
      for(let j=0;j<16;j++) for(const d of [-1.66,.7])
        box(s*7.81,3.3+j*.29,d,1.14,.093,1.52,'#b5b1a8');
      box(s*6.32,2.97,-.48,3.84,.26,4.18,cap);
      box(s*5.66,3.17,-.48,3.1,.14,4.27,'#afaa99');
      label('深圳大学',s*7.81,1.58,1.44,.59,2.17, false,true);
      label(name,s*7.81,1.6,-2.415,.59,1.78,true,true);
      label(name,s*5.89,1.57,.855,1.53,.6);
    }
    return;
  }
  if (form === 'portal') {
    // The original stone portal also supplies the two solid gate piers.
    for(const s of sides) {
      box(s*3.72,.94,.183,1.02,1.26,.055,accent);
      box(s*3.72,2.29,-1.89,.25,1.47,.27,bronze);
      box(s*3.72,3.04,-1.33,.27,.23,2.62,accent);
      for(let j=0;j<6;j++) box(s*(4.52+j*.24),1.02,-.58,.11,2.04,.35,accent);
      box(s*5.19,.27,-.57,1.97,.54,.54,sill);
      solid(s*5.19,-.57,1.97,.54,2.04);
      label(name,0,3.1,-.41+s*.436,2.24,.43,s<0);
      label('深圳大学',s*3.72,.94,.23,.38,1.18,false,true);
    }
    box(0,3.3,-1.53,8.2,.15,1.39,accent);
    booth(4.78,-2.5,2.14,2.21);
    return;
  }
  // Smaller entries pair a sheltered lodge with a separate stone name wall.
  const walk=form==='walk', east=form==='east', library=form==='library';
  const u=walk?3.62:5.98, w=walk?1.97:2.64;
  booth(-u,-.3,w,walk?2.22:2.86);
  const reach=walk?1.36:2;
  box(-u,2.97,-.15,w+reach,.26,3.36,accent);
  box(-u,3.15,-.15,w+reach+.18,.1,3.48,cap);
  const height=library?3.76:east?2.78:walk?2.52:2.14;
  const width=walk?2.36:3.28;
  box(u,.23,.12,width,.46,1.28,sill);
  box(u,(height+.46)*.5,.12,width-.1,height-.46,1.1,pale);
  box(u,height+.09,.12,width+.06,.18,1.3,accent);
  solid(u,.12,width,1.28,height+.18);
  for(const s of sides) {
    label(name,u,1.37,.12+s*.575,width*.86,.89,s<0);
    label('深圳大学',-u,1.54,-.3+s*(walk?1.13:1.45),w*.88,.73,s<0);
    const center=s*(u+w*.5+1.21);
    box(center,.38,0,2.39,.76,.58,sill);
    solid(center,0,2.39,.58,1.73);
    for(let i=-3;i<=3;i++) box(center+i*.29,1.23,0,.115,1.08,.23,accent);
  }
  if(east||library) {
    for(let i=0;i<6;i++) box(u-.96+i*.38,height-.37,.698,.12,.67,.105,accent);
    if(library) {
      box(-u,3.35,-.11,.64,.3,.82,bronze);
      box(0,3.61,-.11,12.62,.22,1.11,accent);
    }
  }
  if (form==='south') {
    box(u,2.41,0,4.06,.18,2.1,cap);
    for(const s of sides) box(u+s*1.4,2.32,0,.14,.22,.91,bronze);
  }
  planting(u,1.28,width);
}
