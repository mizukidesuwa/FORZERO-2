// @ts-check
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitFrontageCourse, faceNormal } from '../assets/index.js';
import { masonry } from '../geometry.js';
import { nightGlass } from '../night-glass.js';
import { bookEntrance, shelving } from './bloomsbury-shops.js';
import { elevation } from './bloomsbury-terrain.js';

/** @typedef {import('./bloomsbury-facades.js').Wall} Wall */

const iron='#29383a', paper='#f0dfb9', brass='#d4a361', pillarRed='#ac392e';

// These are fictional tenants. The shop wraps the corner at Jubilee Walk,
// so the two fascias and the threshold share the height at the common vertex.
/** @param {number} id @param {Wall} face */
export function goughUnit(id,{street,width,x,z,point}) {
  if(id===665626753 && street==='Gough Street')
    return {cafe:true,side:false,count:4,ground:elevation(x,z)};
  if(id!==1393105567)return null;
  const side=street==='Jubilee Walk';
  if(!side && street!=='Gough Street')return null;
  const [a,,b]=point(side?width:0,0);
  if(Math.hypot(a-1332.5,b-12.9)>.05)return null;
  return {cafe:false,side,count:side?2:3,ground:elevation(a,b)};
}

/** A shallow planted sill. Signature House is very close to the kerb.
 * @param {Wall} face @param {number} u @param {number} y @param {number} index */
function flowerBox({point,yaw},u,y,index) {
  masonry.box(point(u,y-.14,.125),[1.34,.23,.25],'#385454',yaw);
  masonry.box(point(u,y-.04,.133),[1.4,.064,.276],'#597269',yaw);
  for(let i=0;i<5;i++) {
    const k=(i+index)%5, mid=u+(i-2)*.278, h=y+.028+(k%3)*.055;
    masonry.ellipsoid(point(mid,h,.157),[.231,.156,.135],k%2?'#4b713d':'#769246',5,2,.16*(k-2),yaw);
    if(k===1) {
      masonry.ellipsoid(point(mid,y-.115,.254),[.14,.22,.073],'#5c823c',5,2,-.18,yaw);
    } else {
      const blossom=k===3?paper:k===2?'#de796a':'#c83e4b';
      masonry.ellipsoid(point(mid+.02,h+.083,.222),[.1,.094,.087],blossom,5,2,.31,yaw);
    }
  }
}

/** @param {Wall} face @param {number} floor @param {number} first @param {number} bays @param {boolean} main */
export function signatureWindows(face,floor,first,bays,main) {
  const {point,yaw,width}=face, pitch=width/bays;
  const sill=floor+(first-floor)*.18;
  for(const i of main?[1,2,5,7]:[3,5]) flowerBox(face,(i+.5)*pitch,sill,i);
  if(!main)return;
  // Short coach lights on the stone piers flanking the fanlight.
  for(const u of [.13,pitch-.13]) {
    const y=floor+2.26;
    masonry.box(point(u,y,.085),[.128,.24,.185],iron,yaw);
    nightGlass(masonry,.93,()=>masonry.tube(point(u,y-.16,.176),point(u,y+.16,.176),.108,.147,'#ecc68b',6,false));
    masonry.tube(point(u,y+.16,.176),point(u,y+.31,.176),.186,.04,iron,6,false);
    masonry.tube(point(u,y-.24,.176),point(u,y-.16,.176),.04,.139,iron,6,false);
  }
}

/** Twin canvas shades with sewn drops and solid end panels.
 * @param {Wall} face @param {number} l @param {number} r @param {number} h @param {boolean} cafe */
function blind({point,panel,normal},l,r,h,cafe) {
  const end=h-.28, reach=cafe?1.38:1.1, count=cafe?9:7;
  const fabric=cafe?'#a34033':'#40726b';
  for(let i=0;i<count;i++) {
    const a=l+(r-l)*i/count,b=l+(r-l)*(i+1)/count;
    const color=i%2?(cafe?'#e8c292':'#70968a'):fabric;
    const p=point(a,h,.105),q=point(a,end,reach),s=point(b,end,reach),t=point(b,h,.105);
    masonry.quad(p,q,s,t,color,faceNormal(p,q,s));
    panel(end-.126,end,color,a,b,reach);
    if(i===0 || i===count-1) {
      const x=i?b:a, sign=i?1:-1;
      const left=point(x,end-.126,.105),right=point(x,end-.126,reach);
      masonry.triangle(i?right:left,i?left:right,point(x,h,.105),fabric,[sign*normal[2],0,-sign*normal[0]]);
    }
  }
}

/** A projecting envelope nods to the Mount Pleasant sorting office.
 * Use solid colour on both faces so the emblem also survives mesh export.
 * @param {Wall} face @param {number} u @param {number} top */
function hangingLetter({point,yaw},u,top) {
  masonry.box(point(u,top+.48,.81),[.079,.083,1.66],iron,yaw);
  for(const v of [.51,1.34])masonry.box(point(u,top+.35,v),[.046,.226,.046],brass,yaw);
  masonry.box(point(u,top-.18,.925),[.116,.85,1.24],pillarRed,yaw);
  for(const s of [-1,1]) {
    /** @param {number} x @param {number} y */
    const p=(x,y,d=.074)=>point(u+s*d,top-.18+y,.925-s*x);
    const a=p(-.47,-.277), b=p(.47,-.277), c=p(.47,.277), d=p(-.47,.277);
    const n=faceNormal(a,b,c);
    masonry.quad(a,b,c,d,paper,n);
    masonry.triangle(p(-.47,.277,.09),p(0,-.111,.09),p(.47,.277,.09),pillarRed,n);
    masonry.triangle(p(-.47,.277,.103),p(0,-.012,.103),p(.47,.277,.103),'#ffedc9',n);
  }
}

/** Cut lettering on the two narrow friezes. Strokes are local to the sign,
 * with short overhangs at the joints so the corners close up at a distance.
 * @param {Wall} face @param {number} u @param {number} top @param {boolean} cafe */
function fascia({point,panel,normal},u,top,cafe) {
  const oval=[[1,0],[5,0],[6,1],[6,7],[5,8],[1,8],[0,7],[0,1],[1,0]];
  const paths=cafe?[
    [[6,1],[5,0],[1,0],[0,1],[0,7],[1,8],[5,8],[6,7]],
    [[0,0],[3,8],[6,0]],[[1.5,3],[4.5,3]],
    [[6,8],[0,8],[0,0]],[[0,4],[5,4]],
    [[6,8],[0,8],[0,0],[6,0]],[[0,4],[5,4]],
  ]:[
    [[0,0],[0,8],[5,8],[6,7],[6,5],[5,4],[0,4]],[[5,4],[6,3],[6,1],[5,0],[0,0]],
    oval,oval,[[0,0],[0,8]],[[6,8],[0,3]],[[2,4.7],[6,0]],
    [[6,7],[5,8],[1,8],[0,7],[0,5],[1,4],[5,4],[6,3],[6,1],[5,0],[1,0],[0,1]],
  ];
  const letters=cafe?[0,1,1,2,2,3,3]:[0,0,1,2,3,3,3,4];
  const centre=top-.387;
  for(const s of [-1,1]) panel(centre-.022,centre+.022,brass,u+s*2-.42,u+s*2+.42,.051);
  for(const [i,line] of paths.entries())for(let j=1;j<line.length;j++){
    const [x,y]=line[j-1],[a,b]=line[j], length=Math.hypot(a-x,b-y);
    const m=u+(letters[i]-(cafe?1.5:2))*.54, dx=(a-x)/length, dy=(b-y)/length;
    /** @param {number} t @param {number} side */
    const p=(t,side)=>point(m+(x-3)*.048+t*dx-side*dy,centre+(y-4)*.048+t*dy+side*dx,.059);
    const end=length*.048+.018;
    masonry.quad(p(-.018,-.03),p(end,-.03),p(end,.03),p(-.018,.03),paper,normal);
  }
}

/** @param {Wall} face @param {NonNullable<ReturnType<typeof goughUnit>>} unit
 * @param {number} floor @param {number} top @param {number} bays
 * @param {{base:string,lower:number}} style */
export function goughShop(face,{cafe,side,count},floor,top,bays,style) {
  const {point,panel,yaw,width}=face;
  const span=width*count/bays, start=side?width-span:0, end=start+span;
  const head=top-.69, n=side?2:3, pitch=span/n, paint=cafe?'#773c32':'#1e4947';
  emitFrontageCourse({face,left:side?0:end,right:side?start:width,base:floor,top,bays:bays-count,
    floors:1,family:style.lower,color:style.base,offset:0},{masonry});
  panel(head,top,paint,start,end);
  masonry.box(point(start+span/2,head,.077),[span,.081,.18],brass,yaw);
  for(let i=0;i<n;i++) {
    const left=start+pitch*i, right=left+pitch, mid=left+pitch/2;
    if(i===1 && !side) {
      bookEntrance(face,mid,pitch,floor,head,{paint,accent:brass});
      continue;
    }
    emitFrontageCourse({face,left,right,base:floor,top:head,bays:1,floors:1,
      family:finish.shop,color:paint,offset:0},{masonry});
    panel(floor,floor+.4,paint,left,right,.046);
    masonry.box(point(mid,floor+.398,.065),[pitch-.08,.086,.171],brass,yaw);
    if(cafe) {
      flowerBox(face,mid,floor+.51,i);
      for(const u of [mid-.5,mid+.5]){
        panel(head-.683,head-.094,iron,u-.024,u+.024,.056);
        masonry.tube(point(u,head-.81,.092),point(u,head-.63,.092),.226,.072,brass,7,false);
        nightGlass(masonry,.94,()=>masonry.ellipsoid(point(u,head-.805,.094),[.112,.095,.099],'#f4cd89',6,2));
      }
    } else if(!side || i===1)shelving(face,left,pitch,floor,i);
    if(!side)blind(face,left+.146,right-.146,head,cafe);
  }
  for(const u of [start+.088,end-.088])
    masonry.box(point(u,(floor+top)/2,.071),[.176,top-floor,.182],paint,yaw);
  if(!side) {
    fascia(face,start+span/2,top,cafe);
    if(!cafe)hangingLetter(face,start+.094,top);
  }
}

/** Folded brass swift on a single slate pier. A forked tail and raised
 * wing distinguish the silhouette from a turn marker on the corner.
 * @param {Wall} face @param {number} u @param {number} y */
function swift({point},u,y) {
  /** @param {number} x @param {number} h @param {number} v */
  const p=(x,h,v)=>point(u+x,y+h,v);
  const beak=p(1.74,.34,.094), head=p(1.22,.576,.18), neck=p(.69,.33,.19);
  const chest=p(.51,-.19,.252), back=p(-.45,.09,.16), wing=p(-.84,1.39,.09);
  const keel=p(-.66,-.22,.23), tip=p(-.32,-1.16,.087), fork=p(-1.09,-.074,.156);
  /** @param {number[]} a @param {number[]} b @param {number[]} c @param {string} color */
  function fold(a,b,c,color) {
    masonry.triangle(a,b,c,color,faceNormal(a,b,c));
  }
  fold(chest,beak,head,paper);
  fold(chest,head,neck,'#e4b86e');
  fold(keel,chest,neck,'#d8a352');
  fold(keel,neck,back,'#eec478');
  fold(back,neck,wing,'#f2d79a');
  fold(fork,keel,back,'#bc8041');
  fold(p(-1.93,.18,.096),fork,back,'#deb670');
  fold(p(-1.76,-.83,.096),keel,fork,'#c48146');
  fold(tip,chest,keel,'#ad633b');
}

/** Downhill from the shops, the two long blocks fall by about a metre.
 * Step the window bases between piers, keeping the cornice continuous.
 * @param {Wall} face @param {import('./bloomsbury-facades.js').Lot} lot
 * @param {number} bays @param {number} floors @param {string} brick */
export function goughGallery(face,{block,low,roof},bays,floors,brick) {
  const {width,street,point,panel,yaw}=face, side=street==='Coley Street';
  const studio=block.id===4237383 && width>60 && (street==='Gough Street' || side);
  if(!studio && !(block.id===1393105567 && street==='Gough Street'))return false;
  const pitch=width/bays, trim=studio?'#abbaa9':'#d6a277';
  /** @param {number} u */
  function ground(u) {
    const [x,,z]=point(u,0);
    return elevation(x,z);
  }
  const first=studio?ground(side?0:width)+3.95:ground(width/2)+3.81;
  emitFrontageCourse({face,left:0,right:width,base:first,top:roof-.39,bays,floors:floors-1,
    family:studio?finish.sash:finish.roundHead,color:brick,offset:0},{masonry});
  panel(roof-.39,roof,trim);
  masonry.box(point(width/2,first,.096),[width,.25,.317],trim,yaw);
  panel(first-.36,first-.12,studio?iron:'#824531',0,width,.041);
  // A glazed lobby turns the corner. Leave the masonry over the upper floors.
  const step=studio?3:4;
  for(let i=0;i<bays;i+=step) {
    const j=Math.min(i+step,bays), left=i*pitch,right=j*pitch,mid=(left+right)*.5;
    const sill=ground(mid)+(studio?.22:.42);
    panel(low,sill,studio?'#606768':'#886554',left,right);
    if(studio && !side && j===bays) {
      panel(sill,first,iron,left,right);
      swift(face,mid,sill+(first-sill)*.48);
    } else {
      emitFrontageCourse({face,left,right,base:sill,top:first,bays:j-i,floors:1,
        family:studio?finish.steel:finish.arcade,color:studio?'#405458':'#a65038',offset:0},{masonry});
    }
    if(!i)continue;
    const bottom=ground(left)-.045, top=studio?first:roof-.17;
    masonry.box(point(left,(bottom+top)*.5,.066),[.275,top-bottom,.232],studio?'#536463':'#954530',yaw);
    if(!studio)masonry.box(point(left,first,.136),[.416,.39,.36],trim,yaw);
  }
  if(studio && !side) {
    const u=width-4.5*pitch, y=ground(u)+.11, h=first-.63;
    masonry.box(point(u,h,.73),[3*pitch+.19,.21,1.54],iron,yaw);
    masonry.box(point(u,h+.061,1.521),[3*pitch+.23,.092,.086],brass,yaw);
    panel(y,h,iron,u-1.37,u+1.37,.094);
    for(const s of [-1,1]) {
      const c=u+s*.648;
      panel(y+.13,h-.183,'#567079',c-.59,c+.59,.121);
      panel(y+.82,y+1.49,brass,u+s*.19-.052,u+s*.19+.052,.158);
    }
  }
  return true;
}

// Festival bunting, inspired by Lamb's Conduit Street. The two anchors
// sit on the brick piers on either side of the junction, clear of the glass.
export function goughBunting() {
  const cloth=['#bc4a3c','#e7c788','#498580','#e7d6ac','#a0323b','#42627c'];
  const x=1320.338,z=2.9,a=1308.275,b=11.058,count=15,rise=7.52,sag=1.06;
  const y=elevation(x,z)+rise, h=elevation(a,b)+rise;
  /** @param {number} i */
  function at(i,d=0) {
    const t=i/count;
    return [x+(a-x)*t,y+(h-y)*t-sag*4*t*(1-t)-d,z+(b-z)*t];
  }
  for(let i=0;i<count;i++) {
    const l=at(i),r=at(i+1),p=at(i+.16,.027),q=at(i+.84,.027);
    const tip=at(i+.5+Math.sin(i)*.089,.735+(i%3)*.036);
    const color=cloth[(i+count)%cloth.length];
    for(const s of [1,-1]) {
      const [c,d,e,f]=s===1?[l,r,p,q]:[r,l,q,p];
      const bottom=[d[0],d[1]-.034,d[2]];
      const n=faceNormal(c,d,bottom);
      masonry.quad(c,d,bottom,[c[0],c[1]-.034,c[2]],iron,n);
      masonry.triangle(e,f,tip,color,n);
    }
  }
}
