// Garden and small details of the reservoir maintenance quarter. The beds,
// cottages and coping are already positioned and grounded by the map.
import { TAU, cross, normalize, subtract } from '../map-kit/src/core/math.js';
import { emitAzaleaBed, emitWoodlandFloor } from '../map-kit/src/world/assets/trees.js';
import { bankPlanting } from './reservoir.mjs';

function local({x,z,yaw},y) {
  const c=Math.cos(yaw), s=Math.sin(yaw);
  return (u,h,v=0)=>[x+c*u+s*v,y+h,z-s*u+c*v];
}

// Broad, spreading limbs, with the red flower sprays on the tips facing
// the light. Keep a green understorey around the small original crowns.
function flameTree(bed, y, phase, scale, {scenery,foliage}, flowering) {
  const at=local(bed,y);
  const branch=(a,b,base,tip)=>scenery.tube(a,b,base,tip,'#66503d',5,false);
  const leaf=['#63924d','#537f46','#80a448','#518148','#6c9341'];
  const bloom=['#af392d','#ce572f','#cb422a','#d74e2f','#e07445','#c14529'];
  const crown=(p,w,h,d,color,a,tilt)=>foliage.ellipsoid(p,[w,h,d],color,5,3,tilt,a);
  // Fold each cluster of blooms around a skew crest with an irregular
  // rim, so the sprays taper to the sides instead of forming flat tiers.
  function spray(p,w,h,d,color,a) {
    const pt=local({x:p[0],z:p[2],yaw:a},p[1]);
    const centre=pt(w*.12,h,-d*.19), lower=pt(-w*.13,-h*.83);
    const rim=[];
    for(let j=0;j<7;j++) {
      const b=TAU*j/7, r=.96+.18*Math.sin(j*4.35+a);
      rim.push(pt(w*r*Math.cos(b),h*.36*Math.cos(a-3.27*j),d*r*Math.sin(b)));
    }
    for(let j=0;j<rim.length;j++) {
      const a=rim[j], b=rim[(j+1)%rim.length];
      foliage.triangle(centre,b,a,color,normalize(cross(subtract(b,centre),subtract(a,centre))));
      foliage.triangle(lower,a,b,color,normalize(cross(subtract(a,lower),subtract(b,lower))));
    }
  }
  const fork=at(.07,2.55), leader=at(-.17,3.96*scale);
  branch(fork,leader,.108,.08);
  crown(at(.1,3.23),1.91,.72,1.84,'#497745',bed.yaw,.05);
  for(let i=0;i<7;i++) {
    const a=phase+i*TAU/7, c=Math.cos(a), s=Math.sin(a);
    const limb=(r,h,v=0)=>at((c*r-s*v)*scale,2.55+h*scale,(s*r+c*v)*scale);
    const h=1.9+.45*Math.sin(2*a)+.38*Math.cos(3*a);
    const span=2.07+.48*Math.sin(3*a+.77);
    const elbow=limb(1.22,h*.5,-.21),tip=limb(span,h);
    branch(fork,elbow,.085,.067);
    branch(elbow,tip,.067,.03);
    branch(elbow,limb(span-.3,h+.35,-.64),.049,.021);
    const yaw=bed.yaw-a;
    crown(tip,1.18,.66,1.35,leaf[i%5],yaw,.09);
    crown(limb(1.42,h+.19,-.54),1.23,.59,1.28,leaf[(i+1)%5],yaw+.51,-.22);
    if (!flowering || Math.sin(phase+i*2.4)<-.12) continue;
    spray(limb(span+.32,h+.4,.1),.83,.45,1.01,bloom[i%6],yaw);
    spray(limb(span-.12,h+.62,-.59),.91,.44,.83,bloom[(i+3)%6],yaw+.75);
    spray(limb(span+.65,h+.3,-.69),.47,.37,.58,bloom[(i+1)%6],yaw);
  }
  crown(at(-.16,2.55+scale*2.61),1.65,.76,1.59,leaf[1],phase,.11);
  if (!flowering) return;
  spray(at(.43,2.55+scale*3.16),1.26,.53,1.24,bloom[2],phase);
  spray(at(-.75,2.55+scale*3.11,.38),.88,.46,.92,bloom[3],phase-.8);
}

// A climbing bougainvillea wraps over a small timber sun hood. The
// climbing stems and window boxes stay within the original stone base.
function cottage(house, provider, {masonry,foliage}, plant) {
  const {width,depth,height,yaw,style}=house;
  const pt=local(house,provider.rideElevation(house.x,house.z));
  const door=width<8.3?(width-1.5)/4:0;
  const at=(u,h,v)=>pt(u+door,h,depth*.5+v);
  const box=(u,h,v,w,dy,d,color)=>masonry.box(at(u,h,v),[w,dy,d],color,yaw);
  const teal='#285852', light='#f3dda7', metal='#42726c';
  const eave=height-depth*.24;
  const flowers=style==='brick'?['#d04373','#ff8279','#f45874']:['#a74672','#ca5496','#e583ae'];
  box(0,2.66,.45,2.91,.115,1.08,teal);
  box(0,2.73,.45,2.98,.07,1.15,metal);
  box(0,2.56,.95,2.93,.12,.1,light);
  for(const side of [-1,1]) {
    const u=side*1.14;
    box(u,2.34,.094,.11,.64,.17,teal);
    masonry.tube(at(u,2.06,.09),at(u,2.6,.81),.056,.049,metal,5,false);
    box(side*.38,1.55,.074,.039,1.65,.027,metal);
    box(side*.075,1.36,.083,.043,.17,.049,'#eaa656');
  }
  if(width>=8.3) {
    const sill=.8+(eave-1)*.52-Math.min(.69,(eave-1)*.29);
    for(const side of [-1,1]) {
      const u=side*(width-1.5)/3;
      box(u,sill-.09,.17,1.18,.22,.25,metal);
      box(u,sill+.02,.17,1.28,.05,.28,light);
      for(let i=0;i<5;i++) {
        foliage.ellipsoid(at(u+i*.24-.47,sill+.09,.17),[.22,.16,.15],'#57884c',5,3);
        if(i%2===0) foliage.ellipsoid(at(u+i*.24-.47,sill+.19,.18),[.13,.11,.13],flowers[i%3],5,3);
      }
    }
  }
  const flower=(u,h,v,w,i)=>{
    const turn=yaw+.42*Math.cos(i);
    const d=h<2.7?.17:.3;
    foliage.ellipsoid(at(u,h,v),[w,.26,d],i%2?'#497c43':'#719847',6,3,.16*Math.sin(i),turn);
    foliage.ellipsoid(at(u+.14,h+.12,v+.031),[w*.74,.22,d*.9],flowers[i%3],6,3,.17*Math.cos(i),turn);
    if(i%3===0) foliage.ellipsoid(at(u-.08,h-.15,v+.045),[w*.36,.33,d*.72],flowers[1],5,3);
  };
  const post=width/2-door-.29;
  masonry.tube(at(post,.26,.09),at(post-.1,eave,.21),.063,.039,'#574432',6);
  for(let i=0;i<6;i++) flower(post+.11*Math.sin(i),.71+i*.39,.11,.26,i);
  for(let i=0;i<9;i++) flower(post-i*.45,eave-.1+.13*Math.sin(i),.37,.68,i);
  for(let i=0;i<5;i++) flower(1.16-i*.51,2.94+.04*Math.cos(i),.87,.53,i);

  // Narrow stepping stones let the lawn read as a garden. The door can
  // be offset from the ridge, so use the same bay centre as the hood.
  for(let i=0;i<10;i++) {
    const [x,,z]=at(.24*Math.sin(i*.51),0,.58+i*.61);
    masonry.box([x,provider.rideElevation(x,z)-.045,z],[1.14,.124,.52],
                ['#bda989','#b09c82','#c1ac91'][i%3],yaw+.043*Math.sin(4*i));
  }
  for(const s of [-1,1]) for(let i=0;i<4;i++) {
    const [x,,z]=at(s*(1.73+i*.58),0,1.52+.52*Math.sin(i));
    plant(i%3===1?emitWoodlandFloor:emitAzaleaBed,x,z,-yaw+.27*i,.55+.13*Math.cos(i),true);
  }
}

// Painted life rings on the water side of the parapet. Each flat band
// follows the same circle as the orange cork instead of floating above it.
function lifering(wall,y,mesh) {
  const pt=local(wall,y), h=wall.height;
  for(const d of [-.19,.19]) mesh.box(pt(d,h+.34),[.05,.76,.085],'#335652',wall.yaw);
  mesh.box(pt(0,h+.76),[.55,.069,.16],'#284c4e',wall.yaw);
  const ring=a=>pt(.339*Math.cos(a),h+.436+.339*Math.sin(a),.123);
  for(let i=0;i<24;i++) {
    const a=TAU*i/24, b=TAU*(i+1)/24;
    mesh.tube(ring(a-.014),ring(b+.014),.075,.075,i%6<2?'#ffedbe':'#eb481a',6,false);
  }
}

export function waterworksGarden({provider},assets,sinks) {
  const {plant}=bankPlanting(provider,sinks.foliage);
  let row=0;
  for(const asset of assets) {
    const {id,x,z}=asset;
    if(id==='tree-planter') {
      const i=row++;
      const y=provider.rideElevation(x,z);
      // Stagger the two rows so the cottage comes into view before the
      // orange crown behind it. The green trees keep their full canopy.
      flameTree(asset,y,.62+2.41*i,.91+.09*Math.sin(2.2*i),sinks,i%3!==1);
      const pt=local(asset,y);
      for(const sign of [-1,1]) {
        const [tx,,tz]=pt(2.8*sign,0,-.42);
        plant(emitAzaleaBed,tx,tz,-asset.yaw,.53,true);
        plant(emitWoodlandFloor,tx-.54,tz+.2,.79*i,.75);
      }
    }
    if(id==='colonial-house' && x>0 && z>0 && asset.depth===6 && asset.height<5)
      cottage(asset,provider,sinks,plant);
    if(id==='stone-parapet' && z>100 &&
       ((x>-50 && x<-46) || (x>0 && x<3))) lifering(asset,provider.rideElevation(x,z),sinks.masonry);
  }
}
