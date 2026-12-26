import { emitParkBench } from '../../assets/index.js';
import { namedSign, plate, scenery } from '../../geometry.js';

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
  for(const [lake,ids] of (south?[[0,[2,3,4,5,6,7]]]:[[0,[6,7,8,13,14,15]],[2,[0,1,2,3,4]]])) {
    const ring=survey.lakes[lake];
    for(const i of ids) {
      const [ax,az]=ring[i], [bx,bz]=ring[i+1];
      const len=Math.hypot(bx-ax,bz-az), n=Math.ceil(len/2.75), c=(bx-ax)/len,s=(bz-az)/len;
      const yaw=-Math.atan2(s,c);
      for(let j=0;j<n;j++) {
        const x=ax+(bx-ax)*(j+.5)/n,z=az+(bz-az)*(j+.5)/n;
        if(paved(x,z,2.1)||elevation(x,z)>.04) continue;
        const dir=wet(x-s,z+c)?-1:1;
        const at=(v,y)=>[x-dir*s*v,y,z+dir*c*v];
        scenery.box(at(.09,.035),[len/n,.33,.58],j%3?'#918c7f':'#797971',yaw);
        scenery.box(at(.11,.208),[len/n-.04,.09,.67],'#c8bda6',yaw);
        const [u,,v]=at(2,0);
        if(!clear(u,v,1.6)||elevation(u,v)>.02||layout.plaza(u,v)) continue;
        scenery.box(at(1.7,.01),[len/n+.018,.034,2.54],'#b7a691',yaw);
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
  if(south) underpass(layout);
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
    guide('tech',-10,10,0,'工科园','ENGINEERING');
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
