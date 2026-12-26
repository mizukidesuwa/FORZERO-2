import { ROAD_Y, UP } from '../../../core/math.js';
import { campusGeometry as style } from '../../../data/campus-survey.js';
import { whutTurnarounds } from '../../../data/whut.js';
import { emitAcademicWing, emitRailFence, emitBarrier, emitCycleShelter } from '../../assets/index.js';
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
  // One height-limited footprint per rail. Both wings meet the same deck
  // surface, and the full lower carriageway remains passable beneath it.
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
    const [cx,cz]=at(0);
    put(cx,cz,2*span,.24,site.yaw,1.2,0);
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

// Use a single outward face for panes, mullions and shop shutters. Only the
// parts with a visible return (cornice, canopy, stair core) need closed boxes.
function shopGlass(site,span,count,kind) {
  const {p,direction}=model(site),n=direction(0,0,1);
  function pane(u,y,w,h,v,color) {
    const l=u-w/2,r=u+w/2,t=y+h;
    masonry.quad(p(l,y,v),p(r,y,v),p(r,t,v),p(l,t,v),color,n);
  }
  const pitch=span/count;
  for(let i=0;i<count;i++) {
    const u=(i-(count-1)/2)*pitch,w=pitch-.42;
    const dark=kind==='rear'?'#505c60':'#294449';
    pane(u,.1,w,2.94,.05,dark);
    if(kind==='rear'&&i%3===0) {
      pane(u,.14,w-.22,2.66,.08,'#7a8784');
      for(let k=1;k<=4;k++)pane(u,k*.56,w-.25,.068,.11,'#536363');
      continue;
    }
    const door=(kind==='side'||i%2?1:-1)*(w-1.82)/2;
    const tint=kind==='rear'?'#658083':i%3?'#55767d':'#967157';
    pane(u-Math.sign(door)*.87,.56,w-2.08,1.89,.08,tint);
    pane(u+door,.12,1.49,2.33,.08,'#41646c');
    pane(u+door,.12,.068,2.33,.11,'#cccebd');
    pane(u+door,.89,.19,.46,.13,'#d6ae72');
    pane(u,2.56,w-.22,.32,.08,'#729196');
    pane(u,2.46,w,.083,.11,'#b6b4a3');
    pane(u,3.06,w+.18,.48,.08,kind==='side'?'#385d61':'#53676c');
  }
}

function offset(site,u,v,turn=0) {
  const [x,,z]=model(site).p(u,0,v);
  return {x,z,yaw:site.yaw+turn};
}

function frontage(site,bays,floors,ctx,layout,sign) {
  const {box,p}=model(site);
  const w=bays*6.6,depth=12;
  if(!fits({p},w,depth+2,ctx,layout))return;
  const wall=['#c4b39c','#bf927c','#c2c6bd'][floors%3];
  const top=emitAcademicWing({...site,w,depth,base:4.2,floors,wall,trim:'#e5ddc8',bay:3.3,storey:3.2,
    residence:floors!==2,shade:floors===4?.39:0},{masonry,footprint:ctx.put});
  ctx.put(site.x,site.z,w,depth,site.yaw,top);
  const deck=(u,v)=>p(u,ROAD_Y-.008,depth/2+v);
  for(const [a,b,color] of [[0,3.3,'#bcbaa9'],[3.3,3.58,'#d8cfb7']]) {
    pavement.quad(deck(-w/2,a),deck(-w/2,b),deck(w/2,b),deck(w/2,a),color,UP);
  }
  box([0,2.1,0],[w,4.2,depth],'#a9a697');
  box([0,3.96,6.2],[w+.22,.35,.76],'#ded8c9');
  box([w*.21,top+.9,-1.1],[w*.3,1.65,5.7],'#a7a393');
  shopGlass(offset(site,0,6),w,bays,'street');
  shopGlass(offset(site,0,-6,Math.PI),w,bays,'rear');
  for(const s of [-1,1]) {
    shopGlass(offset(site,s*w/2,0,s*Math.PI/2),depth,2,'side');
    box([s*(w/2+.32),3.77,0],[.91,.22,depth+.28],'#dbd4c2');
  }
  const bands=['#1b726e','#994935','#3c5265','#ab763f'];
  for(let j=0;j<bays;j++) {
    const u=(j-(bays-1)/2)*6.6;
    const band=bands[(floors+Math.floor(j/2))%4];
    box([u,3.42,6.78],[6.51,.66,1.58],band);
    box([u,3.1,7.56],[6.51,.074,.08],cream);
    if(floors>2&&j%3===1) {
      // Pair of recessed window bays with a shared projecting sill.
      for(let k=1;k<floors;k++)box([u,4.17+3.2*k,6.35],[6.32,.24,.86],'#e0d3bf');
      for(const s of [-1,1])box([u+s*3.24,(top+4.2)/2,6.24],[.23,top-4.25,.62],'#e1d9c8');
    }
  }
  if(sign) {
    const u=(1-(bays-1)/2)*6.6;
    board(offset(site,u,7.69),3.68,5.64,...sign);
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

// A few separate volumes close the open view beyond each paved turnaround.
// Distant buildings use one procedural window plane per elevation.
function backStreet(site,w,depth,floors,ctx,layout) {
  const frame=model(site);
  if(!fits(frame,w,depth,ctx,layout))return;
  const wall=['#b1b7b5','#c9b5a2','#d1c5af'][floors%3];
  const top=emitAcademicWing({...site,w,depth,floors,wall,trim:'#e4ddce',bay:3.6,storey:3.22,
    residence:floors%2===0},{masonry,footprint:ctx.put});
  const core=w*(floors%2?.23:-.23);
  frame.box([core,top/2+.96,depth/2],[w*.14,top+1.92,.51],'#958577');
  frame.box([core,top+.92,depth/2-2.3],[w*.14,1.94,4.78],'#958577');
  frame.box([core,3.15,depth/2+.8],[w*.18,.24,1.94],'#d9d2bc');
  frame.box([core,1.41,depth/2+.27],[3.21,2.82,.1],'#345358');
}

function endStreets(ctx,layout) {
  const west=whutTurnarounds.find(s=>s.end==='xWest');
  const market=whutTurnarounds.find(s=>s.end==='market');
  const flank=(site,u,v,angle)=>offset(site,u,v,(v>0?Math.PI:0)+angle);
  frontage(offset(west,38,-3,-Math.PI/2),7,4,ctx,layout,['图文快印','PRINT    /    COPY','#156960']);
  frontage(flank(west,9,34,-.15),5,2,ctx,layout,['书店','BOOKS    /    STATIONERY','#864b32']);
  backStreet(flank(west,64,45,-.24),41,15,7,ctx,layout);
  backStreet(flank(west,85,-48,.16),39,17,12,ctx,layout);
  backStreet(offset(west,106,28,-1.38),38,14,14,ctx,layout);

  // Preserve the original tower and give its west gable a recessed lobby,
  // a wide canopy and slender vertical stair glazing facing the street.
  const tower=transitSites.find(t=>t.mode==='tower'&&Math.hypot(t.x-market.x,t.z-market.z)<45);
  if(tower) {
    const door=offset(tower,-18.5,0,-Math.PI/2),{box}=model(door);
    box([0,1.55,.08],[18.94,3.1,.18],'#9f8874');
    shopGlass(offset(door,0,.17),18.8,3,'side');
    box([0,3.32,1.29],[19.4,.5,2.71],'#754431');
    box([0,3.61,1.39],[19.48,.13,2.72],'#e6d8b9');
    box([0,3.03,2.55],[19.39,.08,.21],'#d3b175');
    for(const s of [-1,1])box([s*1.72,10.05,.12],[.29,13,.45],'#ede5d4');
    box([0,10.05,.1],[3.21,13,.19],'#567478');
    for(let j=2;j<=5;j++)box([0,3.12*j,.24],[3.3,.25,.24],'#cebd9f');
    board(offset(door,5.9,2.79),3.6,5.16,'社区服务','COMMUNITY','#38565b');
  }
  frontage(flank(market,2,-27,.14),5,3,ctx,layout,['生鲜市集','FRESH MARKET','#365d47']);
  frontage(flank(market,-24,32,.03),6,2,ctx,layout,['早点铺','BREAKFAST','#93472b']);
  backStreet(flank(market,26,28,-.08),34,14,5,ctx,layout);
  backStreet(flank(market,64,38,-.12),31,14,9,ctx,layout);
  backStreet(flank(market,53,-43,.1),47,17,7,ctx,layout);
  backStreet(flank(market,-44,-55,-.1),44,14,10,ctx,layout);
  // Short entrance landings from the outside of the turn to the shop wall.
  for(const [site,u,width] of [[west,31.9,14],[market,21.7,9]]) {
    const {p}=model(site);
    const at=(d,v)=>p(d,ROAD_Y-.016,v);
    for(const s of [-1,1]) {
      const a=site.radius-1;
      pavement.quad(at(a,0),at(a,s*width),at(u,s*width),at(u,0),'#c6b9a3',UP);
    }
  }
}

// Keep the footways below the road skin. The shallow planted runs sit well
// outside the open ramps, with breaks at the cross paths and both gates.
function campusEdges(bore,layout,ctx) {
  const [x,z]=bore.plan(0,0),site={x,z,yaw:bore.yaw};
  const {p}=model(site);
  for(const s of [-1,1]) {
    const walk=(d,v)=>p(d,ROAD_Y-.012,v*s);
    for(const [l,r,c] of [[5.22,7.63,'#bfbaa8'],[7.63,7.93,'#ebd9b7']]){
      pavement.quad(walk(12,l),walk(12,r),walk(95,r),walk(95,l),c,UP);
    }
    for(const [d,w] of [[24,15],[48,21],[77,18]]) {
      const verge=offset(site,d,s*8.68),frame=model(verge);
      if(!fits(frame,w,1.23,ctx,layout))continue;
      const {box}=frame;
      box([0,.21,0],[w,.42,1.19],'#a89780');
      box([0,.46,0],[w+.14,.09,1.32],'#e6d7bb');
      box([0,.7,0],[w-.18,.44,1.08],'#5c7845');
      for(const k of [-1,0,1])box([w*k*.32,.97,0],[w*.30,.18,.9],k?'#718e4f':'#8d9d57');
      ctx.put(verge.x,verge.z,w,1.2,verge.yaw,1.06);
    }
  }
  // Match the existing gate wings, keeping the full opening and guard kiosk.
  for(const gate of layout.survey.lots.filter(l=>l.name==='雄楚门'||l.name==='鉴湖大门')) {
    const {p,box}=model(gate);
    const pad=(u,v)=>p(u,ROAD_Y-.014,v);
    const south=gate.name==='雄楚门';
    const bank=offset(gate,south?38:-32,south?22:-5,south?0:Math.PI);
    if(fits(model(bank),7,3,ctx,layout)) {
      emitCycleShelter({...bank,collides:true},{scenery,footprint:ctx.put});
      const frame=model(bank);
      const landing=(u,v)=>frame.p(u,ROAD_Y-.018,v);
      pavement.quad(landing(-5,-2),landing(-5,4),landing(5,4),landing(5,-2),'#adab9b',UP);
    }
    if(south) {
      // Short, open-sided gallery along the outer edge of the courtyard.
      // Only the rear notice case and two columns occupy the ground.
      const gallery=offset(gate,38,11);
      if(fits(model(gallery),18,4,ctx,layout)) {
        const {box,solid}=localModel({...gallery,collides:true},{scenery,footprint:ctx.put});
        box([0,3.22,0],[18.6,.29,4.41],'#e2d9c3');
        box([0,3.38,0],[18.76,.15,4.56],'#2d736d');
        box([0,3.03,0],[18.28,.14,4.1],'#91654b');
        for(const s of [-1,1]) {
          box([8*s,1.51,0],[.47,3.02,1.44],'#b56749');
          solid(s*8,0,.47,1.44,3.06);
        }
        box([0,1.51,-1.44],[11.9,3.02,.38],'#b59a7b');
        solid(0,-1.44,11.9,.38,3.02);
        for(const u of [-3.8,0,3.8]) {
          box([u,1.64,-1.22],[3.56,1.94,.16],steel);
          box([u,1.64,-1.11],[3.29,1.67,.09],u?'#d0c09c':'#477375');
          for(const x of [-1,0,1])box([u+x,1.64,-1.04],[.79,1.15,.06],x===0?'#e3b168':cream);
        }
        pavement.quad(pad(28,8),pad(28,27),pad(48,27),pad(48,8),'#bcb49e',UP);
      }
    }
    for(const s of [-1,1]) {
      for(const [l,r,c] of [[9,24,'#c6b9a3'],[24,25,'#9b8372'],[25,27,'#d9cdb6']]) {
        pavement.quad(pad(s*l,-6),pad(s*l,7),pad(s*r,7),pad(s*r,-6),c,UP);
      }
      // Dark bronze window returns and cut-stone courses on the existing
      // security booths. They share the original solid volumes.
      box([s*12,1.01,-3.2],[3.85,2.02,3.55],'#b69679');
      for(const h of [1.96,2.95])box([s*12,h,-3.2],[3.95,.12,3.69],steel);
      for(const u of [-1.87,0,1.87])box([s*12+u,2.47,-3.2],[.11,.95,3.66],steel);
      box([s*18,3.11,0],[16.3,.15,1.99],'#b19d84');
    }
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
  for(const [d,v,index] of [[-85,0,1],[-45,58,0],[60,71,2],[120,-83,1],[203,69,0],
    [307,-76,2],[381,-86,0],[501,-78,1],[631,81,2],[787,77,1],[851,79,0]]) {
    const site=street(path,Math.max(0,d)),[x,,z]=model(site).p(Math.min(0,d),0,v);
    const yaw=d<0?site.yaw+Math.PI/2:site.yaw;
    if(!fits(model({x,z,yaw}),37,19,ctx,layout))continue;
    transitSites.push({mode:'tower',index,x,z,yaw,accent:'#13747e'});
    ctx.put(x,z,37,19,yaw,3.12*(11+index*6));
    // The two blocks opposite Jianhu present their long faces to the avenue.
    // Anchor their entrance screens to the instanced facades, without adding
    // structures inside the forecourt or duplicating any upper storeys.
    if(d>750) {
      const lobby=offset({x,z,yaw},index?6:-6,-9.5,Math.PI);
      const {box}=model(lobby);
      box([0,1.51,.13],[12.8,3.02,.28],'#736657');
      shopGlass(offset(lobby,0,.28),12.4,2,'side');
      box([0,3.48,1.68],[13.2,.39,3.62],index?'#965641':'#386b6d');
      box([0,3.73,1.72],[13.52,.13,3.77],'#eee2c8');
      for(const s of [-1,1])box([s*6.32,4.59,.19],[.32,9.18,.52],'#a0917c');
    }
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
  endStreets(ctx,layout);
  campusEdges(nanhu,layout,ctx);
  const [old,hong]=['oldGate','hong'].map(id=>gongda.path.rows[gongda.nodes.indexOf(id)].distance);
  boundary(gongda.path,hong+32,old-14,1,ctx,layout);
}
