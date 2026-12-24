// @ts-check
import { TAU, add, cross, lerpPoint, normalize, randomSource, rgb, scale, subtract, tint } from '../../core/math.js';
import { emitGatePalm } from '../assets/index.js';
import { finishSolidModels, foliage, scenery } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';

/** @typedef {'banyan'|'camphor'|'lychee'|'willow'|'flame'|'palm'|'bamboo'} Species */
/** @typedef {{x:number,z:number,h:number,kind:Species,seed:number,detail:boolean}} Tree */
/** @typedef {import('./yuehai-layout.js').Layout['paved']} Paved */

// Crown spread and the first side branches are fractions of tree height.
const evergreen=['#598653','#40775a','#829646','#6e984f','#528555'];
const broadleaf={
  banyan: {spread:.75,side:.60,greens:['#4d814d','#50784c','#708b44']},
  lychee: {spread:.69,side:.59,greens:['#47734d','#416b4b','#668748']},
  willow: {spread:.54,side:.60,greens:['#7c984b','#8caa4f','#95a94d']},
  flame: {spread:.74,side:.72,greens:evergreen},
  camphor: {spread:.48,side:.60,greens:evergreen},
};

/** @param {number[]} p @param {number} a @param {number} r @param {number} rise */
function offset(p,a,r,rise) {
  return [p[0]+r*Math.cos(a),p[1]+rise,p[2]+r*Math.sin(a)];
}

/** Share the elbow ring so a rider looking up cannot see through the
 * mitre between the two open ends of a bent limb.
 * @param {number[]} a @param {number[]} b @param {number[]} c
 * @param {number} radius @param {string} bark */
function limb(a,b,c,radius,bark) {
  const normal=normalize(cross(subtract(b,a),subtract(c,b)));
  const points=[a,b,c], color=rgb(bark);
  for(let i=0;i<3;i++) {
    const axis=subtract(points[Math.min(i+1,2)],points[Math.max(i-1,0)]);
    const side=normalize(cross(axis,normal)),r=radius*(.62-.22*i);
    for(let j=0;j<4;j++) {
      const n=scale(j%2?side:normal,j<2?1:-1);
      const l=scenery.vertex(add(points[i],scale(n,r)),n,color);
      const k=j===3?l-3:l+1;
      if(i) scenery.indices.push(l-4,k-4,l,l,k-4,k);
    }
  }
}

/** Two staggered, uneven skirts around each branch tip. A common light
 * direction keeps the canopy readable when the lobes overlap. Explicit
 * vertices preserve the silhouette through the foliage upload pass.
 * @param {number[]} p @param {number} w @param {number} h @param {number} a
 * @param {string} leaf @param {number} light @param {number} sides */
function crown(p,w,h,a,leaf,light,sides) {
  foliage.cluster(drawCrown,2+sides*2,sides*12,p,[w,h,0],leaf,a,light,sides);
}

/** @type {import('../foliage-layer.js').Cluster} */
function drawCrown(p,[w,h],leaf,a,light,sides) {
  const low=tint(leaf,light*.69), mid=tint(leaf,light), sun=tint(leaf,light*1.23);
  low[0]*=.85;low[2]*=1.19;sun[0]=Math.min(1,sun[0]*1.1);sun[2]*=.88;
  const b=foliage.vertex(offset(p,a,.09*w,-.79*h),[0,-1,0],low);
  foliage.vertex(offset(p,a+.8,.23*w,h),[0,1,0],sun);
  for(let i=0;i<sides;i++) {
    const t=a+i*TAU/sides, u=t+.35;
    const r=w*(.96+.18*Math.sin(3*t+a)+.1*Math.cos(p[0]+t));
    const sag=.23*Math.cos(p[2]+2*t);
    foliage.vertex(offset(p,t,r,h*(sag-.36)),[.94*Math.cos(t),-.34,.94*Math.sin(t)],low);
    foliage.vertex(offset(p,u,w*(.82+.14*Math.cos(3*u+a)),h*(.47+sag)),
      [.75*Math.cos(u),.66,.75*Math.sin(u)],i%3===0?sun:mid);
    const l=b+2+i*2, k=b+2+((i+1)%sides)*2;
    foliage.indices.push(b,l,k,l,l+1,k,k,l+1,k+1,b+1,k+1,l+1);
  }
}

/** June fruit hangs below the skirt. Each branch can ripen separately.
 * @param {number[]} p @param {number} a @param {number} maturity */
function lychees(p,a,maturity) {
  const stem=offset(p,a,.1,-.53);
  scenery.tube(p,stem,.021,.009,'#746237',3,false);
  const tones=maturity>.24 ? ['#b82824','#e64a29','#fb7740','#c8311f'] :
    ['#96a345','#c3b342','#d0952d','#a7b846'];
  for(let j=0;j<4;j++) {
    const q=offset(stem,a+j*2.4,j===3 ? .03 : .103,-j*.06);
    const b=foliage.vertex(offset(q,0,0,-.115),[0,-1,0],tint(tones[j],.7));
    foliage.vertex(offset(q,0,0,.12),[0,1,0],tint(tones[j],1.15));
    for(let i=0;i<3;i++) {
      const t=a+i*TAU/3;
      foliage.vertex(offset(q,t,.105,0),[Math.cos(t),0,Math.sin(t)],tint(tones[j],1));
      const k=b+2+i, l=b+2+(i+1)%3;
      foliage.indices.push(b,k,l,b+1,l,k);
    }
  }
}

/** @param {number[]} p @param {number} yaw @param {number} size @param {string} leaf */
function shoots(p,yaw,size,leaf) {
  foliage.cluster(drawShoots,30,30,p,[size,0,0],leaf,yaw);
}

/** @type {import('../foliage-layer.js').Cluster} */
function drawShoots(p,[size],leaf,yaw) {
  for(let i=0;i<5;i++) {
    const a=yaw+i*1.27;
    const fan=offset(p,a,size*.76,size*(.24+.38*Math.sin(a)));
    const tip=offset(fan,a,size*.67,-size*(.39+.24*Math.cos(i*2)));
    const side=offset(fan,a+1.57,size*.25,0);
    const n=[Math.sin(a)*.6,.8,-Math.cos(a)*.6];
    foliage.triangle(p,fan,side,tint(leaf,.9),n);
    foliage.triangle(side,fan,tip,tint(leaf,1.22),n);
  }
}

/** Prune the branches over the paths and leave longer sprays on the
 * grass side, out of the path of a low chase camera.
 * @param {number[]} p @param {number} a @param {number} span @param {number} reach
 * @param {Paved} paved */
function willowSpray(p,a,span,reach,paved) {
  const shoulder=offset(p,a,span,.16*Math.cos(a*7));
  const tip=offset(shoulder,a+.41,.29,-reach);
  const [x,,z]=tip;
  if(paved(x,z,1.5)) tip[1]=Math.max(tip[1],elevation(x,z)+4.15);
  const drop=shoulder[1]-tip[1];
  const left=offset(shoulder,a-1.57,.28,-drop*.26);
  const right=offset(shoulder,a+1.57,.36,-drop*.31);
  const n=[.97*Math.cos(a),.23,.97*Math.sin(a)];
  foliage.triangle(p,left,shoulder,'#a2b556',n);
  foliage.triangle(p,shoulder,right,'#8ea952',n);
  const bend=offset(lerpPoint(shoulder,tip,.58),a,.24,0);
  const fold=offset(bend,a-1.57,.16,-.11);
  foliage.triangle(left,fold,shoulder,'#86a947',n);
  foliage.triangle(shoulder,fold,bend,'#749541',n);
  foliage.triangle(fold,tip,bend,'#668d43',n);
  foliage.triangle(right,shoulder,offset(tip,a+1.9,.33,drop*.31),'#789444',n);
}

/** Clumps have a few tall arching culms and pairs of drooping leaf fans.
 * @param {number[]} root @param {number} h @param {()=>number} rand */
function bamboo(root,h,rand) {
  for(let i=0;i<6;i++) {
    const a=i*2.4, base=offset(root,a,rand()*.39,0);
    const tip=offset(base,a,.45+rand()*1.15,h*(.76+.35*rand()));
    scenery.tube(base,tip,.069,.026,i%2?'#73793c':'#8a9054',4,false);
    for(let j=0;j<4;j++) {
      const branch=lerpPoint(base,tip,.51+j*.16), yaw=a+2.4*j;
      const fan=offset(branch,yaw,1.4,.27+rand()*.44);
      const side=offset(fan,yaw-1.57,.35,-.18);
      foliage.triangle(branch,side,fan,'#5c8045',[.2,.9,-.4]);
      if(j===2) shoots(branch,yaw,.97,'#709340');
      for(let k=-2;k<=2;k++) {
        const q=offset(fan,yaw+k*.46,.72+rand()*.55,-.4-rand()*.64);
        foliage.triangle(fan,offset(fan,yaw+1.57,k*.15+.08,-.18),q,
          k%2?'#92a84f':'#748e40',[.4,.8,.44]);
      }
    }
  }
}

/** Low interlocking layers of shade plants leave clear air beneath the
 * tree canopy. These have no woody stems or collision.
 * @param {number} x @param {number} z @param {number} seed */
export function emitShrubs(x,z,seed) {
  const rand=randomSource(seed), a=rand()*TAU;
  const root=[x,elevation(x,z),z];
  const green=rand()>.42?'#456e4e':'#658740';
  for(let i=0;i<3;i++) {
    const p=offset(root,a+i*2.4,i===0 ? .23 : 1.31,0);
    const r=i===0?1.48+rand()*.54:.87+rand()*.51;
    const rise=r*(.61+rand()*.46);
    p[1]=elevation(p[0],p[2])+rise*.3;
    crown(p,r,rise,a+i,i===1?'#7d974c':green,1,i===0?5:4);
    if(i===0) shoots(offset(p,a,r*.48,rise*.62),a,.73,'#86a657');
  }
}

/** @param {Tree} tree @param {Paved} paved */
export function emitTree({x,z,h,kind,seed,detail},paved) {
  finishSolidModels();
  const rand=randomSource(seed), a=rand()*TAU;
  const y=elevation(x,z), root=[x,y-.16,z];
  if(kind==='bamboo') return bamboo(root,h,rand);
  if(kind==='palm') {
    const c=Math.cos(a),s=Math.sin(a);
    emitGatePalm({u:0,v:0,height:h,point:(u,t,v)=>[x+u*c-v*s,y+t-.08,z+u*s+v*c]}, {scenery,foliage});
    return;
  }

  const lychee=kind==='lychee', fig=kind==='banyan', flame=kind==='flame', willow=kind==='willow';
  const bark=lychee?'#695340':fig?'#7c7260':rand()>.5?'#776855':'#847867';
  const profile=broadleaf[kind], {greens}=profile;
  const leaf=greens[Math.floor(rand()*greens.length)];
  const radius=Math.min(.42,h*(fig||lychee ? .039 : .027));
  const flare=offset(root,a,.055,.79);
  const fork=offset(root,a,h*(.018+rand()*.039),h*(lychee ? .24 : .31+rand()*.11));
  const spread=h*profile.spread;
  const n=detail?6:4;
  if(detail) {
    scenery.tube(root,flare,radius*1.55,radius,tint(bark,.78),n,false);
    if(fig||lychee) for(let i=0;i<4;i++) {
      const foot=offset(root,a+i*1.57,.84+rand()*.57,0);
      foot[1]=elevation(foot[0],foot[2])-.12;
      scenery.tube(flare,foot,radius*.78,.083,tint(bark,.86),4,false);
    }
  }
  scenery.tube(detail?flare:root,fork,radius,radius*.77,bark,n,false);
  const leader=offset(fork,a+.4,spread*(.14+.23*rand()),y+(.79+.084*rand())*h-fork[1]);
  scenery.tube(fork,leader,radius*.68,radius*.24,bark,n-1,false);
  crown(leader,spread*.72,h*(flame ? .15 : .235),a,leaf,1.09,detail?7:5);

  const branches=detail?4+Math.floor(rand()*2):2;
  const fruiting=lychee&&rand()>.26;
  if(detail&&fig) shoots(fork,a-.42,.89,'#889d4f');
  for(let i=0;i<branches;i++) {
    const yaw=detail?a+(i+.13+rand()*.26)*TAU/branches:a+2.28+i*2.35;
    const reach=spread*(.48+.33*rand());
    const tip=offset(fork,yaw,reach,y+h*(profile.side+rand()*.19)-fork[1]);
    // Keep the characteristic low forks while training outward limbs
    // above the nearby paths, including room below for fruit clusters.
    const ground=elevation(tip[0],tip[2]);
    if(tip[1]-ground<5.85&&paved(tip[0],tip[2],spread*.8))
      tip[1]=Math.max(tip[1],ground+(lychee?5.74:5.35));
    const start=lerpPoint(fork,leader,i*.07);
    const elbow=offset(lerpPoint(start,tip,.55),yaw+1.3,.1*spread,h*(rand()*.108-.075));
    if(detail) limb(start,elbow,tip,radius,bark);
    else scenery.tube(start,tip,radius*.49,radius*.16,bark,3,false);
    const w=spread*((detail ? .37 : .52)+rand()*.18), rise=h*(flame ? .102 : .148+rand()*.07);
    crown(tip,w,rise,yaw,leaf,.84+rand()*.2,detail?6:4);
    if(detail&&i%2===0) {
      const split=offset(elbow,yaw-1.22,w*.81,rise*.82);
      scenery.tube(elbow,split,radius*.3,.057,bark,3,false);
      crown(split,w*.67,rise*.79,yaw,leaf,.93,5);
    }
    if(detail&&!willow&&i%2===1) shoots(offset(tip,yaw,w*.77,-rise*.39),yaw,w*.41,leaf);
    if(fig&&detail&&i%2===1) {
      for(let j=0;j<4;j++) {
        const q=lerpPoint(elbow,tip,.14+j*.115);
        const len=Math.min(q[1]-y-3.7,.64+rand()*2.22);
        if(len>.28) scenery.tube(q,offset(q,yaw,.055,-len),.043,.012,bark,3,false);
      }
    }
    if(fruiting) for(let j=0;j<3;j++) {
      const t=yaw+(j-1)*.69;
      lychees(offset(tip,t,w*.65,-rise*.29),t,rand());
    }
    if(willow) for(let j=0;j<8;j++) {
      const t=yaw+(j-3.5)*.39;
      willowSpray(offset(tip,t,w*.58,0),t,w*(.51+rand()*.2),1.65+rand()*2.94,paved);
    }
    if(flame) for(let j=0;j<3;j++) {
      const t=yaw+j*1.05-.75;
      crown(offset(tip,t,w*.81,rise*(j===1 ? .18 : .48)),w*.44,rise*.48,t,j===1?'#ef6129':'#d4421e',1,4);
    }
  }
}
