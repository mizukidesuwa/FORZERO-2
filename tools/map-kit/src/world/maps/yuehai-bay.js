// @ts-check
// Upper Wenshan Lake. The narrow causeway gives an unobstructed view on
// both approaches. Keep every part of this vignette on the water side.
import { TAU } from '../../core/math.js';
import { faceNormal, localFrame } from '../assets/local-model.js';
import { scenery } from '../geometry.js';
import { elevation, waterLift } from './yuehai-terrain.js';

/** @typedef {ReturnType<typeof localFrame>['p']} Point */

/** Sweep a section normal to the neck's centre line. The wider first
 * ring meets the breast, with the last ring tucked under the cheek.
 * @param {Point} p @param {number[][]} profile @param {string} color */
function neck(p,profile,color) {
  const rings=profile.map(([x,h,r],i)=>{
    const a=profile[Math.max(0,i-1)], b=profile[Math.min(i+1,profile.length-1)];
    const angle=Math.atan2(b[1]-a[1],b[0]-a[0]);
    return Array.from({length:8},(_,k)=>{
      const t=k*TAU/8;
      return p(x-r*Math.sin(angle)*Math.cos(t),h+r*Math.cos(angle)*Math.cos(t),r*Math.sin(t));
    });
  });
  for(let i=1;i<rings.length;i++) for(let j=0;j<8;j++) {
    const k=(j+1)%8, a=rings[i-1][j], b=rings[i-1][k], c=rings[i][k], d=rings[i][j];
    scenery.quad(a,b,c,d,color,faceNormal(a,b,c));
  }
}

/** Broad, low-contrast glints stay visible at a grazing angle. The smaller
 * birds only use their reflections, as finer rings break up in motion.
 * @param {Point} p */
function ripples(p) {
  for(const [start,span,size] of [[.42,1.62,1],[3.74,1.83,1.07],[1.85,.78,1.4]]) {
    /** @param {number} i @param {number} side */
    function at(i,side) {
      const a=start+i*span/7, r=size+side*(.038+.122*Math.sin(i*Math.PI/7));
      return p(.71*r*Math.cos(a)-.09,.012,.386*r*Math.sin(a));
    }
    for(let i=0;i<7;i++) scenery.quad(at(i,0),at(i+1,0),at(i+1,1),at(i,1),'#7fadb4');
  }
}

/** @param {number[]} origin @param {number} yaw @param {number} scale
 * @param {'upright'|'resting'|'young'} pose @param {number} phase */
function swan([x,y,z],yaw,scale,pose,phase) {
  const start=scenery.vertices.length;
  const {p}=localFrame({x,y,z,yaw,scale});
  const young=pose==='young', tall=pose==='upright';
  const dark=young?'#c3baad':'#202333', wing=young?'#e8ddd1':'#2c3040';
  /** @param {number[]} at @param {number[]} radii @param {string} color @param {number} [roll] */
  const oval=(at,radii,color,roll=0)=>scenery.ellipsoid(at,radii.map(r=>r*scale),color,10,5,roll,yaw);
  oval(p(0,.103,0),[.513,.244,.275],dark);
  for(const s of [-1,1]) {
    oval(p(-.077,.21,.166*s),[.394,.166,.123],wing,-.17);
    if(young) continue;
    // Turned-up secondaries above a narrow sliver of white flight feathers.
    oval(p(-.363,.196,.135*s),[.219,.047,.081],'#e7e2d6',-.27);
    oval(p(-.392,.285,.166*s),[.163,.066,.075],'#323646',-.48);
    oval(p(-.302,.315,.19*s),[.18,.074,.084],'#3a3f51',-.52);
    oval(p(-.212,.338,.183*s),[.154,.061,.076],'#333849',-.64);
  }
  const u=young?.465:tall?.443:.555, h=young?.533:tall?1.005:.803;
  const curve=young?[[.293,.194,.16],[.375,.379,.115],[u,h,.083]]:
    tall?[[.266,.177,.161],[.405,.309,.119],[.429,.438,.083],[.38,.585,.065],
      [.311,.741,.058],[.295,.88,.055],[.325,.961,.06],[.388,1.004,.068],[u,h,.073]]:
    [[.271,.161,.146],[.421,.288,.113],[.459,.417,.084],[.437,.546,.067],
      [.393,.662,.061],[.394,.744,.056],[.439,.802,.063],[u,h,.068]];
  neck(p,curve,dark);
  const f=young?1.53:1;
  oval(p(u,h,0),[.128*f,.094*f,.087*f],young?'#dcd4c5':'#1b1b24');
  for(const s of [-1,1]) {
    const r=.019*f*scale;
    scenery.ellipsoid(p(u+.044*f,h+.012*f,s*.08*f),[r,r,.6*r],young?'#28282b':'#c0834b',6,3,0,yaw);
  }
  /** @param {number} length */
  const bill=length=>p(u+f*length,h-length*.36*f,0);
  const red=young?'#6b6263':'#ec4439';
  scenery.tube(bill(.071),bill(.192),.053*f*scale,.038*f*scale,red,7,false);
  scenery.tube(bill(.192),bill(.222),.038*f*scale,.033*f*scale,young?red:'#fff1db',7,false);
  scenery.tube(bill(.222),bill(.255),.033*f*scale,.017*f*scale,red,7);
  const waterline=scenery.vertices.length;
  if(!young) ripples(p);
  // Keep one floating body and its surface glints together in world.vert.
  // Use only 16 bending weights per neck so the UV table stays compact.
  const v=scenery.vertices;
  for(let i=start;i<v.length;i+=11) {
    const height=(v[i+1]-y)/scale;
    const weight=Math.round(15*Math.min(1,Math.max(0,(height-.37)/(h-.37))));
    v[i+9]=-25;
    v[i+10]=phase+(i>=waterline?0:.25+weight/32);
  }
}

/** Narrow, folded blades with a few spent rushes along the waterline.
 * @param {number[]} base @param {number} yaw @param {number} scale */
function rushes([x,y,z],yaw,scale) {
  const {p}=localFrame({x,y,z,yaw,scale});
  for(let i=0;i<18;i++) {
    const a=i*2.4, c=Math.cos(a), s=Math.sin(a), r=.14+.091*(i%4);
    const u=r*c, v=r*s, h=.48+.095*(i%5);
    const root=p(u,-.034,v), tip=p(1.94*u,h,1.94*v);
    const mid=p(1.21*u,.68*h,1.21*v);
    for(const end of [-1,1]) {
      const edge=p(1.42*u+.059*s*end,.54*h,1.42*v-.059*c*end);
      const a=end<0?mid:edge,b=end<0?edge:mid;
      scenery.triangle(root,a,b,'#688246',faceNormal(root,a,b));
      scenery.triangle(b,a,tip,i%2?'#95ab4d':'#86a054',faceNormal(b,a,tip));
    }
    if(i%6===0) {
      const head=p(1.41*u,h+.28,1.41*v);
      scenery.tube(root,head,.016*scale,.013*scale,'#8d944b',5,false);
      scenery.tube(head,p(1.51*u,h+.49,1.51*v),.038*scale,.028*scale,'#9e653b',6);
    }
  }
}

export function emitWenshanBay() {
  const x=-177.9,z=158.4,yaw=Math.atan2(16,24.6);
  const {p}=localFrame({x,z,y:elevation(x,z)+waterLift,yaw});
  // The path follows +X. Negative local Z is open water.
  swan(p(11.2,0,-5.23),yaw-1.89,1.05,'upright',0);
  swan(p(12.81,0,-4.63),yaw-1.64,.51,'young',1);
  swan(p(13.74,0,-5.29),yaw-1.98,.45,'young',3);
  swan(p(14.13,0,-4.09),yaw-2.84,.49,'young',2);
  swan(p(16.31,0,-3.74),yaw+1.13,1,'resting',4);
  rushes(p(7.37,0,-2.84),yaw,.93);
  rushes(p(8.35,0,-2.68),yaw+.91,.59);
  rushes(p(19.83,0,-2.56),yaw-.73,.71);
}
