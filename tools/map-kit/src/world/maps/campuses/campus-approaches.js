import { emitParkBench } from '../../assets/index.js';
import { UP } from '../../../core/math.js';
import { engineeringJunction, flowerHead } from './campus-crossings.js';
import { namedSign, pavement, plate, scenery, treeSites, water } from '../../geometry.js';

const teal='#165859', cream='#f9ebc8', aluminium='#b7b8ad', frame='#374649';
const half=Math.PI/2;

// Local coordinates along, above and out of the facade. Sign faces sit clear of
// their backing, including on the slightly rotated commercial street.
function facade(site,{box,p},turn,recess) {
  const c=Math.cos(turn),s=Math.sin(turn);
  const at=(u,y,v)=>[c*u+s*(recess+v),y,c*(recess+v)-s*u];
  function panel(u,y,v,w,h,d,color) { box(at(u,y,v),[w,h,d],color,turn); }
  function name(title,sub,u,y,v,w,color=teal) {
    panel(u,y,v,w+.18,w/5.12+.14,.14,frame);
    plate(namedSign(title,sub,color,cream),p(...at(u,y,v+.09)),w,w/5.12,turn+(site.yaw||0));
  }
  function doors(u,v,width) {
    for(const side of [-1,1]) {
      panel(u+side*width/4,1.4,v,width/2-.08,2.72,.1,'#476266');
      panel(u+side*width/4,.18,v+.065,width/2,.24,.05,aluminium);
      panel(u+side*.16,1.34,v+.1,.055,.77,.09,cream);
      panel(u+side*(width/2-.04),1.4,v+.08,.085,2.76,.07,aluminium);
    }
    panel(u,2.78,v+.07,width,.1,.09,aluminium);
  }
  return {panel,name,doors};
}

const shops=[
  ['麦田烘焙','BAKERY','#934235'],['拾页书屋','BOOKS','#244c51'],['青柚茶社','TEA','#57714d'],
  ['荷园文印','PRINT','#344e78'],['一碗面','NOODLES','#a44d30'],['日用小铺','MARKET','#30675c'],
  ['光影照相','PHOTO','#544555'],['四季鲜果','FRUIT','#59723f'],['晨光食堂','KITCHEN','#904735']
];
function heyuan(site,a) {
  const {panel,name,doors}=facade(site,a,half,site.w*.435);
  const span=site.depth*.86/9;
  for(let i=0;i<9;i++) {
    const u=(i-4)*span, [title,sub,color]=shops[(i+(site.name.includes('南')?0:4))%9];
    panel(u,1.48,.09,span-.06,2.94,.19,frame);
    panel(u,1.56,.21,span-.43,2.31,.11,i%3?'#4c7074':'#475760');
    doors(u-span*.26,.31,2.12);
    for(let k=0;k<3;k++) panel(u+k*span*.155,1.52,.34,.083,2.72,.095,aluminium);
    panel(u,.3,.32,span-.12,.49,.13,color);
    panel(u,3.32,.48,span-.09,1.06,1.09,color);
    name(title,sub,u,3.31,1.05,4.7,color);
    panel(u,2.83,.84,span-.06,.105,1.77,cream);
    panel(u,2.71,1.67,span-.06,.22,.09,color);
    panel(u-span/2+.09,1.44,.26,.18,2.86,.63,cream);
    for(let k=0;k<4;k++) {
      const x=u+span*(.052+k*.097);
      panel(x,.91,.4,span*.081,.66+.12*(k%2),.08,[cream,'#c49562','#b55642','#8d9d71'][(i+k)%4]);
    }
    panel(u+span*.19,.61,.44,span*.43,.095,.25,aluminium);
    if(i%4===0) {
      panel(u+span*.42,3.94,1.35,.09,.09,2.02,frame);
      panel(u+span*.42,3.38,1.92,.18,1.07,.86,color);
      panel(u+span*.42,3.45,1.92,.21,.28,.52,cream);
    }
  }
}

export function frontDetails(site,a) {
  const {form,zone,w,depth}=site;
  if(zone==='Z08' && form==='shops') return heyuan(site,a);
  if(form==='clock') return towerCourt(site,a);
  if(!zone.startsWith('G')) return;
  if(form==='cube') for(let i=0;i<4;i++) {
    const edge=i%2?w:depth;
    const {panel,name,doors}=facade(site,a,i*half,edge*.29);
    for(let k=-9;k<=9;k++) {
      panel(2.28*k,3.62,.095,2.23,6.97,.19,k%3?'#3c595e':'#536b6b');
      panel(2.28*k-1.12,3.6,.24,.087,7.16,.19,aluminium);
    }
    for(const y of [.22,2.94,5.34]) panel(0,y,.27,43.4,.15,.16,aluminium);
    for(let k=-2;k<=2;k++) doors(k*2.28,.36,2.2);
    panel(0,4.12,2.25,17,.35,4.56,frame);
    panel(0,3.94,4.31,16,.09,.18,cream);
    name('图书馆','UNIVERSITY LIBRARY',0,5.05,4.45,8.6);
    for(const sign of [-1,1]) {
      panel(sign*6.51,4.64,4.45,4.22,1.04,.15,frame);
      for(const y of [.257,.507,.757])
        panel(sign*(i%2?depth:w)*.24,y,edge*.21+8.1-(y-.257)*1.464,5.98,.037,.14,'#e4bd6e');
    }
  }
  if(zone==='G08' && form==='dorm' && /^东区(?:[45679]|10|11)栋$/.test(site.name)) {
    const {name,panel,doors}=facade(site,a,Math.PI,depth/2-.65);
    panel(0,1.54,.24,8.2,3.07,.54,frame);
    doors(0,.58,3.8);
    panel(0,3.23,1.05,9.4,.36,2.67,teal);
    panel(0,3.06,2.3,9.4,.07,.12,cream);
    name(site.name,'EAST RESIDENCES',0,3.79,2.39,5.35);
    for(const s of [-1,1]) facade(site,a,s*half,w/2).name(site.name,'EAST RESIDENCES',0,6.4,.12,7.9);
  }
  if(site.name==='第二饭堂') {
    const {name,panel,doors}=facade(site,a,-half,w*.493);
    doors(0,.36,3.8);
    panel(0,3.57,2.46,depth*.41,.62,.22,'#874733');
    name(site.name,'DINING HALL  02',0,4.52,2.61,10.8,'#874733');
    for(const s of [-1,1])panel(s*9.3,3.23,2.26,7.1,.12,.15,cream);
  }
  if(form==='engineering') {
    const {name,panel,doors}=facade(site,a,half,w/2-2);
    panel(0,1.54,.04,5.8,3.08,.26,frame);
    doors(0,.29,3.6);
    panel(0,3.18,.84,8.2,.31,1.96,aluminium);
    name(site.name,'ENGINEERING',0,3.93,1.83,7.5);
  }
}

// Keep the original avenue tree in a planted island. The two flush walks
// meet at the doors, and signs can be read before turning in from either end.
function diningCourt({survey},clear,put) {
  const hall=survey.lots.find(lot=>lot.name==='第二饭堂');
  const [north,,centre]=survey.courts.filter(c=>c.form==='hallWalk');
  const x0=north.x-north.rx,x1=north.x+north.rx;
  const z=hall.z,mid=north.x,len=2*north.rx,rust='#893d2d';
  const split=centre.z,tree=treeSites.find(t=>t.x>x0&&t.x<x1&&Math.abs(t.z-split)<1);
  const pad=(x,y,t,a,b,paint)=>pavement.quad([x-a/2,y,t-b/2],[x-a/2,y,t+b/2],
    [x+a/2,y,t+b/2],[x+a/2,y,t-b/2],paint,UP);
  // A two-slab interval in the middle leaves the root plate uncovered.
  for(const s of [-1,1]) {
    const edge=z+s*12.6, inner=split+s*2.3, width=Math.abs(edge-inner);
    pad(mid,.032,(inner+edge)/2,len,width,'#c9b99e');
    pad(mid,.035,edge-s*.32,len,.61,rust);
    for(let i=1;i<=6;i++) pad(x0+i*len/7,.036,(edge+inner)/2,.044,width-.64,'#938778');
    for(const d of [3.4,3.78]) pad(mid,.038,split+s*d,len,.19,'#f4dd9e');
    for(let i=0;i<6;i++) pad(x0+.46+i*.32,.039,split+s*3.6,.16,.95,'#d6a049');
    // Read from the carriageway before reaching the opening.
    const x=x0+1.41, v=z+s*9.6;
    if(!clear(x,v,.74)) continue;
    const panel=(u,y,t,w,h,d,color)=>scenery.box([x+u,y,v+t],[w,h,d],color);
    // Seat the post in the bottom rail, below both printed faces.
    panel(0,1.22,0,.29,2.44,.29,frame);
    panel(0,.24,0,.53,.48,.53,'#aaa08d');
    panel(0,1.33,0,.31,.18,.31,cream);
    put(x,v,.35,.35,0,3.61);
    panel(-.36,3.04,0,4.28,1.14,.21,rust);
    panel(-.36,3.65,0,4.49,.095,.34,cream);
    panel(-.36,2.44,0,4.39,.11,.32,frame);
    const title=s<0?'←  第二饭堂':'第二饭堂  →';
    plate(namedSign(title,'DINING HALL  02',rust,cream),[x-.36,3.04,v+s*.126],4.13,1,s>0?0:Math.PI);
    panel(-.36,3.04,-s*.123,4.21,1.09,.03,'#765b4c');
    for(const d of [-1,1]) panel(-.36,3.04+d*.34,-s*.175,4.23,.062,.1,aluminium);
    if(s<0) {
      // Lower stone nameplate inside the planting line, facing the walk.
      const u=5.47, t=.36;
      panel(u,.68,t,.53,1.36,4.64,'#845041');
      panel(u,1.36,t,.64,.12,4.78,cream);
      panel(u,.14,t,.64,.28,4.78,'#70645a');
      plate(namedSign(hall.name,'DINING HALL  02',rust,cream),[x+u-.29,.8,v+t],4.5,.94,-half);
      put(x+u,v+t,.58,4.68,0,1.42);
    }
    // The low border remains rideable.
    for(let j=0;j<6;j++) {
      const t=x0+1.42+2.46*j;
      scenery.box([t,.146,edge+s*.53],[2.43,.29,.92],'#a19176');
      scenery.box([t,.37,edge+s*.53],[2.32,.29,.82],j%2?'#64834d':'#476d46');
    }
    scenery.box([x1-2.48,.116,z+s*10.5],[.2,.21,4.03],rust);
    for(let j=0;j<5;j++) {
      const v=z+s*(5.9+1.28*j);
      scenery.box([x1-.15,1.55,v],[.17,2.74,1.18],j%2?'#4c6266':'#614f43');
      scenery.box([x1-.28,1.22,v],[.12,.094,1.18],cream);
    }
  }
  const a=centre.x-centre.rx;
  pad((a+x1)/2,.034,split,x1-a,4.61,'#b9aa95');
  if(tree) {
    const u=tree.x;
    scenery.box([u,.05,split],[2.97,.15,4.54],'#797951');
    for(const s of [-1,1]) {
      scenery.box([u+s*1.4,.16,split],[.18,.31,4.56],'#b49c7b');
      scenery.box([u,.16,split+s*2.19],[2.68,.31,.18],'#b49c7b');
      scenery.box([u,.24,split+s*1.51],[2.48,.31,1.03],'#64804b');
      for(let j=-2;j<=2;j++) scenery.box([u+.46*j,.438,split+s*(1.36+Math.abs(j)*.14)],
        [.32,.13,.45],j%2?'#ddad44':'#f7da95');
    }
  }
  pad(x1-1.64,.04,z,3.31,8.72,'#75675b');
  for(let j=0;j<5;j++) pad(x1-.48-.56*j,.044,z,.075,8.54,'#cebda0');
}

function lakeWalk({survey},clear,put) {
  const {x,z,rx,rz}=survey.courts.find(c=>c.form==='lakeWalk');
  const box=(u,h,v,a,b,c,paint)=>scenery.box([x+u,h,z+v],[a,b,c],paint);
  for(const s of [-1,1]) {
    for(const [offset,width,paint] of [[.16,.29,'#997859'],[.36,.09,cream]]) {
      const p=(u,v)=>[x+u,.038,z+s*(rz-offset)+v*width*.5];
      pavement.quad(p(-rx,-1),p(-rx,1),p(rx,1),p(rx,-1),paint,UP);
    }
    for(const i of [-1,1]) {
      const u=i*5.6;
      // Leave a break between the beds for the shaded rest area.
      for(let j=-2;j<=2;j++) {
        const a=u+j*1.68,b=s*(rz+.77);
        if(!clear(x+a,z+b,1.22)) continue;
        box(a,.13,b,1.67,.26,1.15,'#99917f');
        box(a,.39,b,1.59,.35,1.08,j%2?'#517349':'#64904c');
        box(a,.58,b,1.22,.19,.73,(i*s+j)%2?'#879f55':'#71934a');
        for(let k=-1;k<=1;k++)
          flowerHead([x+a+k*.37,.668,z+b+(j%2?.14:-.11)*k],.154,.166,(j+k)%2?'#e2b16e':'#bf7459');
      }
    }
  }
  const u=-11.4,v=-3.2;
  if(clear(x+u,z+v,2.1)) {
    box(u,.017,v,5.82,.036,3.49,'#b89e7a');
    emitParkBench({x:x+u,z:z+v,yaw:0},{scenery});
    put(x+u,z+v,1.89,.66,0,.86);
  }
  const px=x+rx-8,pz=z-5.32;
  if(clear(px,pz,1.92)) {
    const yaw=half;
    for(const side of [-1,1]) {
      const tz=pz+side*1.43;
      scenery.box([px,1.22,tz],[.16,2.44,.16],frame);
      put(px,tz,.16,.16,0,2.44);
    }
    scenery.box([px,1.86,pz],[.18,1.18,3.66],frame);
    scenery.box([px,2.49,pz],[.44,.09,3.85],cream);
    plate(namedSign('团结湖','TUANJIE LAKE',teal,cream),[px+.118,1.86,pz],3.52,.95,yaw);
  }
}

// Four basins at the foot of the tower, recorded by the university in
// 2009. The rims fit inside the circular forecourt with four open axes.
function towerCourt(site,{pool,p,box}) {
  const halfWidth=site.w/2, trim='#bea17a', bronze='#684738', base='#9c8c7a';
  for(const i of [-1,1]) for(const j of [-1,1]) {
    const u=i*11.8,v=j*11.8;
    pool(u,v,11.6,10.8);
    // Inset stone coping and ripple shading. Use the same hard
    // footprint as every other ornamental basin, without a lake hazard.
    for(const s of [-1,1]) {
      box([u,.218,v+5.409*s],[11.51,.072,.05],trim);
      box([u+5.809*s,.218,v],[.05,.072,10.77],trim);
    }
    const tint=[.33,.58,.54];
    const point=(a,b,depth)=>water.vertex(p(u+a,.382,v+b),UP,tint,depth,0);
    const centre=point(0,0,.52);
    const rim=[[-5.56,-5.16],[-5.56,5.16],[5.56,5.16],[5.56,-5.16]].map(([x,z])=>point(x,z,.81));
    for(let k=0;k<4;k++) water.indices.push(centre,rim[k],rim[(k+1)%4]);
  }
  for(let side=0;side<4;side++) {
    const yaw=side*half;
    const {panel,name}=facade(site,{box,p},yaw,halfWidth);
    for(const i of [-1,1]) {
      panel(i*(halfWidth-.3),4.03,.278,.66,6.55,.17,'#c6ad8f');
      panel(i*(halfWidth-.3),3.97,.375,.23,6.19,.05,'#e8d6b8');
      panel(i*1.5,3.31,.386,.2,4.92,.22,base);
      panel(i*1.52,1.03,.423,.42,.54,.24,trim);
      for(let j=1;j<=6;j++) panel(i*3.02,1.12+j*.84,.21,2.53,.034,.04,'#bda78f');
    }
    panel(0,7.33,.295,site.w+.48,.19,.39,trim);
    panel(0,7.07,.275,site.w+.36,.23,.31,bronze);
    panel(0,6.88,.324,site.w+.41,.18,.31,'#e7cfaf');
    panel(0,5.87,.444,3.73,.18,.33,base);
    panel(0,5.72,.477,3.43,.16,.24,trim);
    panel(0,.96,.48,3.37,.24,.18,bronze);
    if(side%2) {
      // Inset bronze grille below the east/west dials.
      panel(0,2.88,.437,2.46,3.53,.07,bronze);
      for(let i=-4;i<=4;i++) panel(i*.255,2.9,.49,.052,3.48,.066,trim);
      for(const y of [1.45,2.9,4.33])panel(0,y,.512,2.41,.068,.067,trim);
      name('元和广场','YUANHE SQUARE',0,5.117,.454,3.72,bronze);
    } else {
      for(let i=0;i<8;i++)panel(0,2.13+i*.322,.46,i===0?1.74:1.12+((i*3)%4)*.19,.072,.065,trim);
    }
  }
}

function underpass({lines}) {
  const {path}=lines.find(line=>line.kind==='deck');
  const [a,b]=path.rows.map(row=>row.p),x=(a[0]+b[0])/2,z=a[2];
  for(const side of [-1,1]) {
    const edge=z+path.width*side;
    scenery.box([x,5.39,edge+side*.11],[19.98,1.27,.28],frame);
    scenery.box([x,5.96,edge+side*.27],[20,.11,.09],aluminium);
    const title=side<0?'广工通道 · 教学区':'广工通道 · 生活区';
    plate(namedSign(title,side<0?'ACADEMIC AREA':'RESIDENCES',teal,cream),
      [x,5.4,edge+side*.29],7.3,1.04,side<0?Math.PI:0);
    for(const dir of [-1,1]) {
      const u=x+dir*8.4;
      scenery.box([u,2.37,edge+side*.063],[3.06,4.74,.14],'#959b92');
      scenery.box([u,1.04,edge+side*.15],[2.93,1.92,.09],frame);
      for(let k=-2;k<=2;k++) scenery.box([u+.55*k,1.05,edge+side*.202],[.24,1.83,.04],'#e4b44f');
      scenery.box([u,3.32,edge+side*.148],[3.07,.38,.09],teal);
      scenery.box([x+dir*6.81,1.73,z],[.095,.32,path.width*2],teal);
      scenery.box([x+dir*4.15,4.65,edge-side*.55],[4.1,.12,.36],cream);
    }
  }
}

// Short stretches of revetment follow the existing lake polygons. Breaks at
// roads are intentional. The stones are low edging, never a collision fence.
function banks(layout,south,clear,put) {
  const {survey,wet,paved,elevation}=layout;
  const seats=[];
  for(const [lake,ids] of (south?[[0,[2,3,4,5,6,7,8,9,10]]]:[[0,[6,7,8,13,14,15,5,9,12,16,17]],[2,[0,1,2,3,4]]])) {
    const ring=survey.lakes[lake];
    for(const i of ids) {
      const [ax,az]=ring[i], [bx,bz]=ring[i+1];
      const len=Math.hypot(bx-ax,bz-az), n=Math.ceil(len/2.75), c=(bx-ax)/len,s=(bz-az)/len;
      const yaw=-Math.atan2(s,c);
      const tiles=Array.from({length:n},(_,j)=>{
        const x=ax+(bx-ax)*(j+.5)/n,z=az+(bz-az)*(j+.5)/n;
        if(paved(x,z,2.1)||elevation(x,z)>.04) return null;
        return {x,z};
      });
      const dir=wet((ax+bx)/2-s,(az+bz)/2+c)?-1:1;
      for(const [j,tile] of tiles.entries()) {
        if(!tile) continue;
        const {x,z}=tile,h=len/(2*n);
        const at=(v,y,u=0)=>[x+dir*(c*u-s*v),y,z+dir*(s*u+c*v)];
        const normal=(u,v)=>[dir*(c*u-s*v),0,dir*(s*u+c*v)];
        // Only expose end faces at gaps. The coping and walk share a
        // continuous outer edge even on the long, oblique east bank.
        const surface=(a,b,y,color)=>scenery.quad(at(a,y,-h),at(b,y,-h),at(b,y,h),at(a,y,h),color,UP);
        surface(-.225,.445,.253,j%3?'#c8bda6':'#c1b29c');
        for(const sign of [-1,1]) {
          const v=sign>0?.445:-.225;
          const side=(a,b,color)=>scenery.quad(at(v,a,-h*sign),at(v,a,h*sign),at(v,b,h*sign),at(v,b,-h*sign),color,normal(0,sign));
          side(-.096,.163,j%3?'#918c7f':'#797971');
          side(.163,.253,'#c8bda6');
          if(!tiles[j+dir*sign]) {
            const u=h*sign,l=sign>0?-.225:.445,r=sign>0?.445:-.225;
            scenery.quad(at(l,0,u),at(l,.253,u),at(r,.253,u),at(r,0,u),'#a49b8b',normal(sign,0));
          }
        }
        const [u,,v]=at(2,0);
        if(!clear(u,v,1.6)||elevation(u,v)>.02||layout.plaza(u,v)) continue;
        surface(.445,2.97,.032,'#b7a691');
        if(j===Math.floor(n/2)&&seats.every(([a,b])=>Math.hypot(a-u,b-v)>38)) {
          const angle=yaw+(dir>0?Math.PI:0);
          emitParkBench({x:u,z:v,yaw:angle},{scenery});
          put(u,v,1.89,.66,angle,.86);
          seats.push([u,v]);
        } else if(j%3===0) {
          scenery.box(at(.72,.245),[1.81,.49,.44],'#577545',yaw);
          scenery.box(at(.72,.49),[1.31,.19,.34],'#789550',yaw);
        }
      }
    }
  }
}

export function campusApproaches(layout,{south,clear,put}) {
  const {survey}=layout;
  if(south) {
    underpass(layout);
    diningCourt(layout,clear,put);
    lakeWalk(layout,clear,put);
  }
  banks(layout,south,clear,put);
  function guide(node,dx,dz,angle,title,sub) {
    const [a,b]=survey.nodes[node];
    for(const i of [0,1,-1,2,-2,3,-3]) {
      const x=a+dx+i*Math.cos(angle),z=b+dz-i*Math.sin(angle);
      if(!clear(x,z,1.85)||layout.elevation(x,z)>.02) continue;
      scenery.box([x,1.47,z],[.16,2.94,.16],frame);
      scenery.box([x,2.44,z],[3.49,1.14,.15],frame,angle);
      scenery.box([x,.34,z],[.34,.68,.34],aluminium);
      plate(namedSign(title,sub,teal,cream),[x+.094*Math.sin(angle),2.44,z+.094*Math.cos(angle)],3.36,.99,angle);
      put(x,z,.34,.34,0,2.97);
      return true;
    }
    return false;
  }
  if(south) {
    guide('dormSE',-7.5,-9,Math.PI,'广工通道  →','ACADEMIC AREA');
    if(!guide('dormSouth',8.6,8,half,'←  教学区','UNDERPASS'))
      guide('dormSouth',-9,9,half,'←  教学区','UNDERPASS');
    guide('eastDining',-9,9,half,'←  广工通道','UNDERPASS');
    guide('eastDining',27,9,half,'东区6栋','EAST RESIDENCES');
    guide('eastTwo',-28,-9,half,'东区7栋','EAST RESIDENCES');
    for(const lot of survey.lots.filter(s=>s.zone==='G08'&&/^东区(?:[45679]|10|11)栋$/.test(s.name))) {
      const d=lot.depth/2;
      for(let i=1;i<24;i+=2) {
        const z=lot.z-d-i;
        if(layout.paved(lot.x,z,.1)||layout.wet(lot.x,z)) break;
        scenery.box([lot.x,.011,z],[3.8,.034,2.01],'#b9ac97');
        for(const s of [-1,1])scenery.box([lot.x+s*1.99,.012,z],[.19,.035,2.01],cream);
      }
    }
  } else {
    guide('lingW',11,8.2,-half,'凌波桥','LINGBO BRIDGE');
    guide('lingE',-10,-8.6,half,'凌波桥','LINGBO BRIDGE');
    guide('hou',-9,10,0,'厚山  ·  林径','HILL TRAIL');
    engineeringJunction(layout,{clear,put});
    // Small planted groups follow the lawn grade. No trunks or colliders in
    // these beds, and no changes to the seeded avenue tree stream.
    for(const h of survey.hills) {
      if(h.h>2) continue;
      const t=Math.atan2(survey.nodes.tech[1]-h.z,survey.nodes.tech[0]-h.x);
      for(let i=-4;i<=4;i++) {
        const x=h.x+h.rx*.63*Math.cos(t+i*.11),z=h.z+h.rz*.63*Math.sin(t+i*.11);
        const y=layout.elevation(x,z);
        if(y<.09||!clear(x,z,1.4)||layout.plaza(x,z))continue;
        scenery.box([x,y+.21,z],[1.8,.75,1.98],i%3?'#637e4c':'#7e984f',-t-i*.11);
        scenery.box([x,y+.59,z],[1.56,.18,1.7],i%2?'#94a957':'#829f50',-t-i*.11);
      }
    }
  }
  // Border bands sit below the road surface. No collision on the plaza axis.
  const court=survey.courts[south?4:2];
  for(const s of [-1,1]) {
    const x=court.x+s*(court.rx-1);
    scenery.box([x,.035,court.z],[.83,.006,court.rz*2],'#92745e');
    for(const t of [-1,1])scenery.box([x+t*.48,.035,court.z],[.14,.007,court.rz*2],cream);
    for(let j=-2;j<=2;j++) {
      const z=court.z+j*court.rz*.32, u=x+s*2.6;
      if(!clear(u,z,2.3)||layout.elevation(u,z)>.01) continue;
      const yaw=-s*half;
      scenery.box([u,.011,z],[3.96,.032,4.5],'#bdab96');
      emitParkBench({x:u,z,yaw},{scenery});
      put(u,z,1.89,.66,yaw,.86);
      for(const t of [-1,1]) {
        scenery.box([u,.23,z+1.65*t],[1.82,.46,.88],'#9a8772');
        scenery.box([u,.58,z+1.65*t],[1.72,.37,.78],'#657f48');
      }
    }
  }
}
