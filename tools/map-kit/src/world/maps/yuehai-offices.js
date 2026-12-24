// @ts-check
import { frontageMaterial } from '../../data/map-assets.js';
import { lobbies } from '../../data/yuehai-city.js';
import { emitFrontageCourse, localModel } from '../assets/index.js';
import { addLampSite, inOutline, namedSign, plate, scenery, urban } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */
/** @typedef {Layout['lots'][number]} Lot */
/** @typedef {{title:string,sub:string,color:string}} Landmark */
/** @type {Map<number,Landmark>} */
const landmarks=new Map([
  [533679787,{title:'深圳虚拟大学园',sub:'R4   创新大楼',color:'#2c6876'}],
  [557836184,{title:'重点实验室平台大楼',sub:'深圳虚拟大学园',color:'#435b76'}],
  [533466839,{title:'院校产业化综合大楼',sub:'深圳虚拟大学园',color:'#83533f'}],
  [533466823,{title:'软件产业基地',sub:'SOFTWARE INDUSTRIAL BASE   1',color:'#316f77'}],
  [533466824,{title:'软件产业基地',sub:'SOFTWARE INDUSTRIAL BASE   2',color:'#316f77'}],
]);
const towers=new Set([522138040,522138041,522138042,522138048,533466808,533466809,533466810,
  533466814,533466815,533466817,533466818,533466823,533466824,533466825,533466826]);
const podiums=new Set([533466821,533466822,7662981,7662982]);
const institutes=new Set([215919467,215919957,215920326,220879203,220879204,220879205,220880942,
  533466838,237757420,237757422,3332993]);
const pearl='#e0ded0',steel='#6e8286',slate='#364f5f',aqua='#639a9a';

/** A separate entry, shading rhythm and roof screen on each of the
 * three research parcels and the two taller software blocks.
 * @param {Lot} lot @param {Landmark} sign */
function lobby({block,roof},sign) {
  const apron=lobbies.find(f=>f.id===block.id);
  if(!apron) throw Error('Missing forecourt '+block.id);
  const {x,z,yaw,width}=apron,y=elevation(x,z);
  const {box,p}=localModel({x,y,z,yaw},{scenery});
  const r4=block.id===533679787;
  box([0,1.96,.13],[width*.66,5.63,.32],slate);
  for(let j=-2;j<=2;j++) {
    const u=j*2.06;
    box([u,1.97,.304],[1.96,4.81,.047],j===0?'#2e5357':'#517885');
    box([u-.964,1.94,.35],[.081,4.83,.091],steel);
  }
  for(const u of [-.86,.86]) {
    box([u,1.16,.38],[.043,.78,.08],pearl);
    box([u,1.41,.365],[1.61,.095,.026],aqua);
  }
  box([0,3.36,.37],[10.26,.122,.072],pearl);
  box([0,4.66,1.83],[width,.48,3.72],pearl);
  box([0,4.49,1.91],[width-.41,.22,3.71],steel);
  box([0,5.82,.31],[13.6,2.35,.73],sign.color);
  plate(namedSign(sign.title,sign.sub,sign.color,'#fff6dc'),p(0,5.84,.693),13.14,2.19,yaw);
  for(const side of [-1,1]) {
    const u=side*(width*.49-.64), cap=p(u,4.43,2.94), foot=p(u,0,2.94);
    foot[1]=elevation(foot[0],foot[2])-.19;
    scenery.tube(foot,cap,.227,.203,pearl,8,false);
    box([side*3.4,4.361,2.68],[4.57,.045,.17],'#fff2c2');
    addLampSite(p(side*3.4,4.25,2.68));
    box([side*7.28,(roof-y+4.8)/2,.36],[.51,roof-y-4.8,.79],pearl);
  }
  if(r4) {
    for(let i=-3;i<=3;i++) box([i*2.03,roof-y+1.68,-.24],[1.2,3.92,.88],pearl);
    box([0,roof-y+3.72,-.24],[15,.53,1.18],steel);
  }
}

/** @param {Lot} lot */
function facades({block,low,roof,x,z}) {
  const {id,walls}=block;
  const software=towers.has(id),base=podiums.has(id),accent=lobbies.find(f=>f.id===id);
  const warm=id===533466839||id===215919957,lab=id===557836184;
  const trim=warm?'#d1ab85':lab?'#afbfc5':pearl;
  for(const [k,ring] of walls.entries()) for(let i=0;i<ring.length;i++) {
    const [a,b]=ring[i],[c,d]=ring[(i+1)%ring.length];
    const len=Math.hypot(a-c,b-d);
    if(len<9) continue;
    const yaw=Math.atan2(d-b,a-c),dx=(c-a)/len,dz=(d-b)/len,normal=[dz,0,-dx];
    /** @param {number} u @param {number} y @param {number} v */
    const point=(u,y,v)=>[c-u*dx+v*dz,y,d-u*dz-v*dx];
    /** A slab's back is within the wall. Return only the three exposed faces.
     * @param {number} y @param {number} depth @param {number} height @param {string} color */
    function fascia(y,depth,height,color) {
      const a=point(0,y,depth),b=point(len,y,depth),c=point(len,y+height,depth),d=point(0,y+height,depth);
      urban.quad(a,b,c,d,color,normal);
      urban.quad(point(0,y,0),point(len,y,0),b,a,steel,[0,-1,0]);
      urban.quad(d,c,point(len,y+height,0),point(0,y+height,0),pearl);
    }
    const bottom=Math.max(elevation(a,b),elevation(c,d))+4.75;
    const end=base?Math.min(roof-1,bottom+6.4):roof-.93;
    if(end<=bottom+1) continue;
    if(base) {
      // A continuous glass retail course wraps the street and inner courts.
      emitFrontageCourse({face:{point,normal},left:.25,right:len-.25,base:low,top:end,
        bays:Math.min(85,Math.ceil(len/2.76)),floors:3,family:frontageMaterial.curtainWall,
        color:'#4c808b',offset:.11},{masonry:urban});
      for(const y of [bottom,end]) fascia(y,1.47,.37,y===end?pearl:steel);
      if(!k&&len>18) for(let u=4;u<len;u+=8.2)
        urban.box(point(u,(low+end)*.5,.31),[.42,end-low,.66],pearl,yaw);
      continue;
    }
    fascia(roof-.67,.54,.57,trim);
    if(software||lab) {
      const pitch=software?7.04:3.57;
      for(let y=end-.39;y>bottom+3;y-=pitch) {
        fascia(y,software?.73:.51,.33,trim);
      }
    }
    const spacing=software?10.5:lab?7.7:warm?4.6:5.53;
    const n=Math.max(1,Math.round(len/spacing));
    for(let j=0;j<=n;j++) {
      const u=.48+(len-.96)*j/n, edge=j===0||j===n;
      const width=edge?.68:software?.28:.41;
      const offset=edge?.83:.62,l=u-width/2,r=u+width/2;
      const a0=point(l,bottom,offset),a1=point(r,bottom,offset);
      const b0=point(l,end,offset),b1=point(r,end,offset);
      urban.quad(a0,a1,b1,b0,edge?trim:lab?steel:pearl,normal);
      urban.quad(point(l,bottom,0),a0,b0,point(l,end,0),steel,[dx,0,dz]);
      urban.quad(a1,point(r,bottom,0),point(r,end,0),b1,steel,[-dx,0,-dz]);
    }
    if(!k&&len>19&&i!==accent?.i) {
      fascia(bottom,1.48,.28,trim);
    }
  }
  if(![-4,4].every(dx=>[-3,3].every(dz=>inOutline(x+dx,z+dz,walls[0])))) return;
  urban.box([x,roof+1.54,z],[7.8,3.1,5.98],steel);
  urban.box([x,roof+3.19,z],[8.2,.27,6.4],trim);
  for(const side of [-1,1]) for(let j=0;j<4;j++)
    urban.box([x,roof+.78+.46*j,z+side*3],[6.82,.173,.19],slate);
}

/** Enclosed links span the streets between podiums. No columns touch
 * the carriageway. Both ends extend inside the neighbouring buildings.
 * @param {number[]} from @param {number[]} to */
function arcade([a,b],[c,d]) {
  const length=Math.hypot(c-a,d-b),yaw=Math.atan2(b-d,c-a);
  const x=(a+c)/2,z=(b+d)/2,y=Math.max(elevation(a,b),elevation(c,d),elevation(x,z))+8.2;
  const {box,p}=localModel({x,z,y,yaw},{scenery});
  box([0,1.7,0],[length,3.42,4.84],aqua);
  box([0,-.25,0],[length,.56,5.3],steel);
  box([0,3.68,0],[length,.57,5.59],pearl);
  box([0,.27,0],[length,.52,5.11],pearl);
  const n=Math.ceil(length/2.14);
  for(const side of [-1,1]) {
    for(let j=0;j<=n;j++) box([length*(j/n-.5),1.94,side*2.49],[.116,2.97,.17],pearl);
    box([0,1.12,side*2.49],[length,.076,.16],slate);
    box([0,-.547,side*2.1],[length,.065,.134],'#fff2cf');
    addLampSite(p(length*.23*side,-.69,0));
  }
}

/** @param {Layout} layout */
export function emitBusinessDistrict(layout) {
  for(const lot of layout.lots) {
    const {id}=lot.block,sign=landmarks.get(id);
    if(sign||institutes.has(id)||towers.has(id)||podiums.has(id)) facades(lot);
    if(sign) lobby(lot,sign);
  }
  arcade([204,854],[205,894]);
  arcade([447,855],[446,898]);
  arcade([265,923],[321,923]);
}
