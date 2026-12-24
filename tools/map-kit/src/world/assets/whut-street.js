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
  const paints=['#2c8eaa','#f7b400','#da6044','#405d79','#dadbd2','#1e9a77'];
  mesh.box([0,.04,0],[6.4,.08,2.48],'#aba596');
  for(const side of [-1,1])mesh.box([0,.091,1.18*side],[6.39,.022,.09],paper);
  for(let i=0;i<6;i++) {
    const x=(i-2.5)*1.02,z=Math.cos((i+index)*4)*.16,paint=paints[(i+index*2)%6];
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
    for(let i=-2;i<=2;i++){
      m.box([i,1.32,-.8],[.34,.4,.2],paper);
      m.box([i,1.37,-.69],[.21,.1,.03],'#18a768');
    }
    m.box([0,2.52,1.47],[6.5,.19,.06],'#1c837f');
  }
  else if(mode==='parterre') {
    emitLowHedgeBorder({x:0,z:0,length:6.75},{scenery:m});
    for(let k=-1;k<=1;k++)emitAzaleaBed({x:k*2.21,y:.20,z:0,size:1+.16*Math.sin(k),yaw:.04,flowering:k===0},{foliage:m});
  } else if(mode==='notice'){
    for(const x of [-1.65,1.65])m.box([x,1.22,0],[.11,2.44,.13],slate);
    m.box([0,1.65,0],[3.7,1.42,.21],'#135e61');
    m.box([0,2.49,.07],[4.02,.17,.75],slate);
    for(let i=-2;i<=2;i++) {
      m.box([i*.67,1.61,.118],[.56,1,.024],paper);
      m.box([i*.67,1.88,.14],[.5,.23,.024],i%2?'#c45f41':'#2a8496');
      for(let j=0;j<3;j++)m.box([i*.67,1.3+j*.14,.14],[.41,.055,.024],slate);
    }
  } else if(mode==='locker'){
    m.box([0,1.1,0],[4.71,2.2,.7],'#185963');
    m.box([0,2.32,0],[5,.26,1.28],paper);
    for(let i=-5;i<=5;i++)for(let j=0;j<5;j++)m.box([i*.42,.25+j*.42,.361],[.403,.392,.069],
      i===0?coal:j===4?'#edb249':'#8ebec0');
    m.box([0,1.46,.41],[.28,.42,.045],'#74e4dd');
  }else if(mode==='seat')emitParkBench({x:0,z:0,yaw:0},{scenery:m,groundAt:()=>0});
  else throw Error('Unknown campus prop '+mode);
}
