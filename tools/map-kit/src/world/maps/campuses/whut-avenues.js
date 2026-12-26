import { ROAD_Y, UP } from '../../../core/math.js';
import { campusGeometry as style } from '../../../data/campus-survey.js';
import { whutTurnarounds } from '../../../data/whut.js';
import { emitAcademicWing, emitRailFence, emitBarrier } from '../../assets/index.js';
import { localModel } from '../../assets/local-model.js';
import { addLampSite, courseFrame, masonry, namedSign, pavement, plate, scenery, transitSites } from '../../geometry.js';

const white=style.roadPaint, steel='#45575e', blue='#185985', cream='#f6eedc';
const paint=ROAD_Y+.014;
const model=site=>localModel(site,{scenery});

// The forward axis of a street is local X, its right shoulder is positive Z.
function street(path,d) {
  const {p:[x,,z],f}=courseFrame(path,d);
  return {x,z,yaw:-Math.atan2(f[2],f[0])};
}

function board(site,y,width,title,subtitle,color=blue) {
  const h=width/5, {box,p}=model(site);
  box([0,y,0],[width+.18,h+.17,.16],steel);
  box([0,y,.085],[width+.10,h+.09,.035],cream);
  plate(namedSign(title,subtitle,color,'#fffbe8'),p(0,y,.115),width,h,site.yaw);
}

function strip(p,a,b,v,w,color=white) {
  if(b<a)[a,b]=[b,a];
  pavement.quad(p(a,paint,v-w/2),p(a,paint,v+w/2),p(b,paint,v+w/2),p(b,paint,v-w/2),color,UP);
}

function arrow(p,d,v,sign) {
  strip(p,d-1.8*sign,d+.5*sign,v,.29);
  pavement.triangle(p(d+.5*sign,paint,v-.72*sign),p(d+.5*sign,paint,v+.72*sign),p(d+2.1*sign,paint,v),white,UP);
}

// Keep a single through lane clear of the bus envelope. The outside lane is
// for cycles. Stop the painted separator before every junction and crossing.
function avenuePaint(path) {
  for(let i=1;i<path.rows.length;i++) {
    const lo=path.rows[i-1].distance,hi=path.rows[i].distance;
    const {p}=model(street(path,lo+1));
    const end=hi-lo-14;
    for(const side of [-1,1]) {
      const v=side*6.75;
      for(let d=13;d+3<end;d+=9)strip(p,d,d+3,v,.16);
      for(let d=24;d+6<end;d+=110)arrow(p,d,side*3.45,side);
    }
  }
}

function turningApron(site,put) {
  const {radius,yaw,end}=site, {p}=model(site);
  const r=radius*.835, steps=48;
  const polar=(a,s,h)=>p(Math.cos(a)*s,h,Math.sin(a)*s);
  // Inset the asphalt within the paved court. Keep the stone outer walk
  // and leave the centre completely traversable, including the race runout.
  for(let i=0;i<steps;i++) {
    const a=i*2*Math.PI/steps,b=(i+1)*2*Math.PI/steps;
    const y=ROAD_Y+.004;
    pavement.triangle(p(0,y,0),polar(b,r,y),polar(a,r,y),style.asphalt,UP);
    if(Math.cos((a+b)/2)>-.76) {
      pavement.quad(polar(a,r-.4,paint),polar(b,r-.4,paint),polar(b,r-.23,paint),polar(a,r-.23,paint),white,UP);
    }
  }
  // A curved arrow leads back to the same street, beyond its original gate.
  const bend=r*.54;
  for(let i=0;i<24;i++) {
    const a=(.5-i/24)*Math.PI,b=a-Math.PI/24;
    pavement.quad(polar(a,bend-.16,paint),polar(a,bend+.16,paint),polar(b,bend+.16,paint),polar(b,bend-.16,paint),white,UP);
  }
  pavement.triangle(p(0,paint,-bend-.85),p(-2,paint,-bend),p(0,paint,-bend+.85),white,UP);
  for(const side of [-1,1]) {
    const [x,,z]=p(radius+.6,0,side*4);
    emitBarrier({x,z,yaw:yaw-Math.PI/2,width:4.8,kind:'clearance'},{scenery,footprint:put});
  }
  const [x,,z]=p(radius+.7,0,0);
  const facing=yaw-Math.PI/2;
  board({x,z,yaw:facing},2.6,5.2,end==='xWest'?'掉头回雄楚门':'掉头回佰港城','U-TURN');
  for(const side of [-1,1]) {
    const post=p(radius+.7,1.29,side*1.25);
    scenery.box(post,[.13,2.58,.13],steel,yaw);
    put(post[0],post[2],.13,.13,yaw,2.58);
  }
}

// Posts sit on the existing ramp walls. The portal signs and the lower
// roadway are untouched. Both directions have the same overhead clearance.
function rampSigns(bore,west) {
  const titles=west?['西院南门停车场','孵化楼地库']:['下穿雄楚大道 · 鉴湖','下穿雄楚大道 · 南湖'];
  const labels=west?['P    WEST CAMPUS','P    NANHU NORTH']:['JIANHU    /    UNDERPASS','NANHU    /    UNDERPASS'];
  for(const sign of [-1,1]) {
    const k=sign<0?0:1,d=k?bore.length-18:18;
    const [x,z]=bore.plan(d,0);
    const y=5.3, width=bore.width+style.tunnel.wall/2;
    for(const s of [-1,1]) {
      const [a,b]=bore.plan(d,width*s);
      scenery.box([a,(y+.72)/2,b],[.19,y-.72,.19],steel,bore.yaw);
      scenery.box([a,.88,b],[.34,.32,.3],'#adada3',bore.yaw);
    }
    scenery.box([x,y,z],[.19,.24,width*2+.25],steel,bore.yaw);
    const [a,b]=bore.plan(d+sign*.22,0);
    board({x:a,z:b,yaw:bore.yaw+sign*Math.PI/2},y,west?6.25:7.25,titles[k],labels[k],west?blue:'#13665f');
  }
}

function crossing(path,d,bore,west,{clear,put}) {
  const site=street(path,d), {p,box}=model(site);
  const edge=path.width+1.02;
  const span=west?24:32;
  // Footprints have no lower Y bound. Only register the solid wings outside
  // the bore, so a railing on the deck can never block the lower lane.
  for(const s of [-1,1]) {
    const at=u=>{const [x,,z]=p(u,0,s*edge);return [x,z];};
    emitRailFence({from:at(-span),to:at(span)},{scenery});
    box([0,.16,s*edge],[span*2,.28,.24],'#b5b6ae');
    box([0,1.14,s*edge],[span*2,.09,.11],'#d1d5cb');
    for(let i=-span+2;i<span;i+=4)box([i,.74,s*edge],[.19,.31,.13],'#edb456');
    if(!west) {
      const [x,,z]=p(0,0,s*(edge+.22));
      for(const u of [-1.8,1.8])box([u,1.02,s*(edge+.1)],[.08,.11,.26],steel);
      board({x,z,yaw:site.yaw+(s<0?Math.PI:0)},.94,5.4,'雄楚大道','XIONGCHU AVE');
    }
    for(const dir of [-1,1]) {
      const [x,z]=at(dir*span);
      const [a,b]=at(0);
      const offset=bore.offset(a,b), slope=(bore.offset(x,z)-offset)/span;
      const limit=Math.sign(slope)*(bore.width+1.7);
      const run=Math.max(0,(limit-offset)/slope);
      if(run>=span)continue;
      const [u,v]=at(dir*(span+run)/2);
      put(u,v,span-run,.24,site.yaw,1.2);
    }
    // Tall paired outreach lamps identify the surface road above the cut.
    const spacing=west?19:10;
    for(const u of [-spacing,spacing]) {
      const v=s*(edge+.59);
      const [x,,z]=p(u,0,v);
      if(!clear(x,z,.35))continue;
      box([u,3.88,v],[.16,7.76,.16],steel);
      box([u,.57,v],[.31,1.14,.31],'#889493');
      box([u,7.69,v-s*1.21],[.13,.14,2.53],steel);
      box([u,7.63,v-s*2.54],[.46,.19,1.04],steel);
      box([u,7.51,v-s*2.54],[.39,.065,.93],'#ffedc4');
      addLampSite(p(u,7.45,v-s*2.54));
      put(x,z,.31,.31,site.yaw,7.76);
    }
  }
  if(west) {
    for(const s of [-1,1]) {
      const [x,,z]=p(6*s,0,edge*s);
      const yaw=site.yaw-s*Math.PI/2;
      board({x,z,yaw},4.95,5.7,'工大路 · 洪达巷','GONGDA RD    /    HONGDA LN');
      board({x,z,yaw},3.69,4.4,s>0?'↑ 西院南门':'↑ 鉴湖大门',s>0?'WEST CAMPUS':'JIANHU','#176954');
      box([6*s,2.45,edge*s],[.16,4.9,.16],steel);
      arrow(p,-s*19,s*3.55,s);
      strip(p,-s*12,-s*11.62,s*3.5,6.38);
    }
  }
  rampSigns(bore,west);
}

// Reject the entire frontage when any bay overlaps a road, tree, water or an
// existing building. The street index is padded for small probes only.
function fits({p},w,depth,{clear},layout) {
  const nu=Math.ceil(w/2),nv=Math.ceil(depth/2);
  for(let i=0;i<=nu;i++)for(let j=0;j<=nv;j++){
    const [x,,z]=p(w*(i/nu-.5),0,depth*(j/nv-.5));
    if(!clear(x,z,1.6)||layout.plaza(x,z)||layout.elevation(x,z))return false;
  }
  return true;
}

function frontage(site,bays,floors,ctx,layout) {
  const {box,p}=model(site);
  const w=bays*6.6,depth=12;
  if(!fits({p},w,depth+2,ctx,layout))return;
  const wall=['#c4b39c','#bf927c','#c2c6bd'][floors%3];
  const top=emitAcademicWing({...site,w,depth,base:4.2,floors,wall,trim:'#e5ddc8',bay:3.3,storey:3.2,residence:true},
    {masonry,footprint:ctx.put});
  ctx.put(site.x,site.z,w,depth,site.yaw,top);
  const deck=(u,v)=>p(u,ROAD_Y-.008,depth/2+v);
  for(const [a,b,color] of [[0,3.3,'#bcbaa9'],[3.3,3.58,'#d8cfb7']]) {
    pavement.quad(deck(-w/2,a),deck(-w/2,b),deck(w/2,b),deck(w/2,a),color,UP);
  }
  box([0,2.1,0],[w,4.2,depth],'#a9a697');
  box([0,3.96,6.2],[w+.22,.35,.76],'#ded8c9');
  box([w*.21,top+.9,-1.1],[w*.3,1.65,5.7],'#a7a393');
  for(let j=0;j<bays;j++) {
    const u=(j-(bays-1)/2)*6.6;
    const band=['#1c7474','#aa503b','#475d74','#a87541'][(floors+j)%4];
    box([u,1.58,6.06],[6,2.94,.14],'#32474c');
    box([u-.94,1.72,6.16],[3.72,2.05,.08],'#648489');
    box([u+1.99,1.39,6.16],[1.6,2.72,.08],'#476568');
    box([u+1.98,1.39,6.22],[.09,2.72,.06],cream);
    box([u,3.37,6.58],[6.31,.55,1.32],band);
    box([u,3.08,7.18],[6.31,.085,.12],cream);
  }
}

// Group masonry piers in short runs. The unbuilt intervals retain side access
// through the tree rows, particularly at the two approaches to each gate.
function boundary(path,from,to,side,ctx,layout) {
  const offset=side*(path.width+5.55);
  for(let d=from+6;d<to-5;d+=12.5) {
    const site=street(path,d), {p,box}=model(site);
    const [x,,z]=p(0,0,offset);
    if(!fits(model({x,z,yaw:site.yaw}),12,.4,ctx,layout))continue;
    box([0,.32,offset],[12,.64,.34],'#a08c79');
    box([0,.68,offset],[12,.095,.42],'#e4d9bf');
    for(const u of [-5.86,0,5.86]) {
      box([u,.93,offset],[.38,1.86,.41],'#b47359');
      box([u,1.88,offset],[.51,.14,.54],'#e3d7ba');
    }
    for(const y of [.94,1.47])box([0,y,offset],[12,.085,.105],steel);
    for(let i=-7;i<=7;i++)if(i)box([i*.75,1.15,offset],[.055,.89,.055],steel);
    ctx.put(x,z,12,.41,site.yaw,1.94);
  }
}

function streetBlocks(path,ctx,layout) {
  // Illustrative shop houses and stepped residential blocks, not surveyed
  // tenant addresses. The civic side keeps views into the two campuses.
  for(const [d,v,bays,floors] of [
    [32,40,5,3],[76,38,6,2],[153,-36,5,4],[225,-37,5,2],[271,38,5,3],
    [363,-36,4,2],[408,-38,5,4],[418,38,4,2],[505,-37,5,3],[573,-38,6,2],
    [604,38,4,3],[699,38,5,2],[752,39,4,3],[840,37,5,2],[895,38,6,4],[1011,36,5,2],
  ]) {
    const site=street(path,d), [x,,z]=model(site).p(0,0,v);
    frontage({x,z,yaw:site.yaw+(v>0?Math.PI:0)},bays,floors,ctx,layout);
  }
  const west=whutTurnarounds.find(s=>s.end==='xWest');
  const {p}=model(west);
  const [x,,z]=p(38,0,-3);
  frontage({x,z,yaw:west.yaw-Math.PI/2},7,4,ctx,layout);
  for(const [d,v,index] of [[-85,0,1],[-45,58,0],[60,71,2],[120,-83,1],[203,69,0],
    [307,-76,2],[381,-86,0],[501,-78,1],[631,81,2],[787,77,1],[851,79,0]]) {
    const site=street(path,Math.max(0,d)),[x,,z]=model(site).p(Math.min(0,d),0,v);
    const yaw=d<0?site.yaw+Math.PI/2:site.yaw;
    if(!fits(model({x,z,yaw}),37,19,ctx,layout))continue;
    transitSites.push({mode:'tower',index,x,z,yaw,accent:'#13747e'});
    ctx.put(x,z,37,19,yaw,3.12*(11+index*6));
  }
  for(const [from,to,s] of [[270,366,1],[388,426,1],[568,632,1],[672,710,-1],
    [741,818,-1],[841,905,-1],[977,1030,-1]])boundary(path,from,to,s,ctx,layout);
}

export function whutAvenues(layout,ctx) {
  const avenue=layout.lines.find(l=>l.nodes[0]==='xWest');
  const gongda=layout.lines.find(l=>l.nodes.includes('hong'));
  const [nanhu,west]=layout.tunnels;
  for(const site of whutTurnarounds)turningApron(site,ctx.put);
  avenuePaint(avenue.path);
  const [x,z]=nanhu.plan(nanhu.length/2,0);
  const [a,b]=layout.survey.nodes.xWest;
  crossing(avenue.path,Math.hypot(x-a,z-b),nanhu,false,ctx);
  crossing(gongda.path,gongda.path.rows[gongda.nodes.indexOf('hong')].distance,west,true,ctx);
  streetBlocks(avenue.path,ctx,layout);
  const [old,hong]=['oldGate','hong'].map(id=>gongda.path.rows[gongda.nodes.indexOf(id)].distance);
  boundary(gongda.path,hong+32,old-14,1,ctx,layout);
}
