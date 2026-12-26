// @ts-check
import { emitCycleShelter,emitParkBench } from './street-furniture.js';
import { emitAcademicWing } from './campus-architecture.js';
import { emitAzaleaBed } from './trees.js';
import { emitLowHedgeBorder } from './rail-fence.js';

/** @typedef {import('../../core/shape.js').Shape} Mesh */
const coal='#263335',slate='#56706b',rim='#b8c3be',paper='#fff5df';
/** A six-place open rack. Two larger electric frames break up the pedals.
 * @param {number} index @param {Mesh} mesh */
function rack(index,mesh) {
  const paints=['#2c8eaa','#e0a629','#da6044','#405d79','#dadbd2','#1e9a77'];
  const steel='#4f5d60';
  mesh.box([0,.04,0],[6.4,.08,2.48],'#aba596');
  for(const side of [-1,1])mesh.box([0,.091,1.18*side],[6.39,.022,.09],paper);
  // Continuous steel rear wheel-stop bar (replaces 15 tubular lock hoops to keep prototype triangles lean)
  mesh.box([0,.15,-.96],[6.12,.09,.10],steel);
  mesh.box([0,.42,-.96],[6.12,.06,.07],steel);
  for(const px of [-2.95,0,2.95])mesh.box([px,.26,-.96],[.08,.36,.08],steel);
  for(let i=0;i<6;i++) {
    const x=(i-2.5)*1.02,z=Math.cos((i+index)*4)*.14,paint=paints[(i+index*2)%6];
    const electric=(i+index)%3===1;
    const radius=electric?.247:.329;
    for(const s of [-1,1]){
      const v=z+s*(electric?.64:.565),y=radius+.083;
      const w=electric?.069:.033;
      mesh.tube([x-w,y,v],[x+w,y,v],radius,radius,coal,10,false);
      for(const sign of [-1,1]) {
        const xx=x+sign*w;
        for(let j=0;j<10;j++) {
          /** @param {number} u @param {number} r */
          const pt=(u,r)=>[xx,y+r*Math.cos(u*Math.PI/5),v+r*Math.sin(u*Math.PI/5)];
          mesh.quad(pt(j,radius),pt(j+1,radius),pt(j+1,radius-.055),pt(j,radius-.055),coal,[sign,0,0]);
        }
      }
      mesh.tube([x,y,v],[x,.82,z+s*.32],.038,.039,paint,4,false);
    }
    if(electric){
      mesh.box([x,.49,z],[.47,.18,1.06],slate);
      mesh.box([x,.69,z+.32],[.45,.29,.6],paint);
      mesh.box([x,.72,z-.41],[.38,.6,.21],paint,0,.14);
      mesh.box([x,.94,z+.36],[.4,.14,.65],coal);
      mesh.box([x,1.2,z-.58],[.31,.15,.16],paper);
      mesh.box([x,1.06,z+.73],[.48,.46,.42],paint);
      mesh.box([x,1.08,z+.95],[.30,.12,.04],paper);
    }else{
      mesh.tube([x,.83,z-.32],[x,.4,z+.02],.044,.044,paint,5,false);
      mesh.tube([x,.4,z+.02],[x,1.03,z+.23],.043,.035,paint,5,false);
      mesh.box([x,1.04,z+.25],[.24,.09,.32],coal);
      mesh.box([x,.88,z-.67],[.41,.24,.28],slate);
      mesh.box([x,.99,z-.68],[.44,.047,.31],rim);
    }
    mesh.tube([x,.77,z-.36],[x,1.22,z-.42],.032,.032,slate,4,false);
    mesh.box([x,1.22,z-.42],[.63,.062,.082],coal,.14*Math.cos(i));
  }
}

/** Forked plane tree, broad high crowns preserve views underneath.
 * @param {number} index @param {Mesh} mesh */
function planeTree(index,mesh) {
  const lean=.27*(index-1);
  const stem=[lean,3.5,0],wood=['#938e7d','#9e9684','#827b6d'][index];
  mesh.tube([0,-.14,0],stem,.41,.26,wood,7,false);
  mesh.tube([0,.1,0],[lean*.31,1.08,0],.415,.37,'#d4cfc1',7,false);
  const leaf=[['#3a6f52','#568450','#6c9650'],['#557841','#779045','#91a950'],['#3b6d57','#508557','#719653']][index];
  for(let k=0;k<4;k++){
    const a=k*1.57+index*.93,dx=Math.cos(a),dz=Math.sin(a);
    const fork=[lean+dx*1.6,5.15+Math.sin(a)*.6,dz*1.6],end=[dx*3.22,7.78+Math.cos(a),dz*3.22];
    mesh.tube(stem,fork,.215,.154,wood,5,false);
    mesh.tube(fork,end,.156,.055,wood,5,false);
    mesh.tube(fork,[dx,8.46,dz],.096,.049,wood,4,false);
    mesh.ellipsoid(end,[3.7,2.6,3.44],leaf[k%2],7,4,.25*dx,a);
    mesh.ellipsoid([dx*5.15,7.05+Math.sin(a),dz*5.15],[2.38,1.79,2.36],leaf[1],6,3,0,a);
  }
  mesh.ellipsoid([lean,9.69,0],[4.55,3.37,4.51],leaf[2],8,4);
}

/** @param {{mode:string,index:number}} spec @param {{scenery:Mesh}} sinks */
export function emitCampusStreetLife({mode,index},{scenery:m}) {
  if(mode==='plane')planeTree(index,m);
  else if(mode==='tower') {
    const floors=11+index*6;
    emitAcademicWing({x:0,z:0,w:37,depth:19,floors,storey:3.12,
      wall:['#bcb7a9','#d2cbbc','#a8b3bb'][index],trim:'#807f78',bay:3.3},{masonry:m,footprint:()=>{}});
    m.box([0,3.12*floors+1.44,0],[12,2.4,10],'#9b9e9c');
  }
  else if(mode==='rack')rack(index,m);
  else if(mode==='shelter') {
    emitCycleShelter({x:0,z:0},{scenery:m});
    // Rear charging rail & status lights
    m.box([0,1.02,-.84],[5.9,.08,.08],slate);
    for(let i=-2;i<=2;i++){
      m.box([i,1.32,-.8],[.34,.4,.2],paper);
      m.box([i,1.37,-.69],[.21,.1,.03],'#18a768');
    }
    // Warm timber soffit under roof + crisp WHUT teal front fascia + side corner rain guards
    m.box([0,2.43,0],[6.46,.04,2.52],'#9a6f47');
    m.box([0,2.52,1.47],[6.6,.22,.08],'#167874');
    m.box([0,2.63,1.48],[6.6,.04,.10],paper);
    for(const s of [-1,1])m.box([s*3.0,1.55,.28],[.08,1.82,.08],slate);
  }
  else if(mode==='parterre') {
    // Low granite planter curb with soil bed, compact sculpted shrubs & central flowering azalea (lean <=181 tris)
    m.box([0,.14,0],[6.75,.28,1.44],'#b6afa0');
    m.box([0,.31,0],[6.86,.06,1.52],'#d4cbb9');
    m.box([0,.26,0],[6.42,.08,1.12],'#4c3f31');
    for(const bx of [-2.05,2.05]){
      m.ellipsoid([bx,.50,0],[1.06,.34,.52],bx<0?'#578246':'#4e7a44',5,3,0,bx*.1);
    }
    emitAzaleaBed({x:0,y:.22,z:.02,size:.88,yaw:.06,flowering:true},{foliage:m});
    for(const bx of [-1.08,1.08]){
      m.ellipsoid([bx,.46,.16],[.30,.17,.26],'#d9a542',4,2);
    }
  } else if(mode==='notice'){
    // Granite base plinths, teal steel frame, rain hood, glass showcase & campus posters
    for(const x of [-1.65,1.65]){
      m.box([x,.16,0],[.28,.32,.30],'#b9b2a4');
      m.box([x,1.30,0],[.12,2.28,.14],slate);
    }
    m.box([0,1.68,0],[3.72,1.46,.22],'#135e61');
    m.box([0,2.52,.09],[4.12,.16,.84],slate);
    m.box([0,2.42,.42],[4.06,.05,.12],'#e8dfc9');
    m.box([0,1.68,.115],[3.48,1.24,.04],'#e7e1d1');
    for(let i=-2;i<=2;i++) {
      m.box([i*.67,1.65,.138],[.55,1.02,.02],paper);
      m.box([i*.67,1.93,.152],[.50,.22,.018],i%2?'#c45f41':i===0?'#d9a13b':'#2a8496');
      for(let j=0;j<3;j++)m.box([i*.67,1.34+j*.14,.152],[.40,.05,.018],slate);
    }
  } else if(mode==='locker'){
    // Raised concrete base, smart parcel kiosk with screen, roof overhang & color-coded doors
    m.box([0,.08,0],[4.86,.16,.92],'#aba596');
    m.box([0,1.18,0],[4.71,2.08,.7],'#185963');
    m.box([0,2.34,.08],[5.06,.24,1.36],paper);
    m.box([0,2.22,.70],[5.02,.06,.08],'#167874');
    for(let i=-5;i<=5;i++)for(let j=0;j<5;j++)m.box([i*.42,.36+j*.39,.361],[.40,.36,.065],
      i===0?coal:j===4?'#edb249':(i+j)%3===0?'#76b3b8':'#9bc7c9');
    m.box([0,1.46,.41],[.30,.46,.04],'#74e4dd');
    m.box([0,1.02,.41],[.24,.10,.05],paper);
  }else if(mode==='seat')emitParkBench({x:0,z:0,yaw:0},{scenery:m,groundAt:()=>0});
  else throw Error('Unknown campus prop '+mode);
}
