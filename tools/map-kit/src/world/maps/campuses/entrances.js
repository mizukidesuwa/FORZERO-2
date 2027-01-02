import { campusGeometry as c } from '../../../data/campus-survey.js';
import { signSource } from '../../../core/sign-source.js';
import { faceNormal } from '../../assets/local-model.js';
import { addLampSite, campusFootprint, masonry, plate } from '../../geometry.js';

// GS10. A flat, lettered south face with split shoulders and a deeper,
// uncut back. The rim and foot stay inside the original obstacle.
function nameStone(site,{p,box,solid}) {
  const point=(x,y,z)=>p(13+x,y,21+z);
  const outline=[
    [-1.45,-.08],[1.47,-.08],[1.58,1.24],[1.23,2.07],[1.38,3.82],
    [.87,5.48],[.71,6.71],[.28,7.16],[-.48,6.68],[-.79,5.73],
    [-.84,4.26],[-1.24,3.67],[-1.13,2.83],[-1.58,1.63],
  ];
  const face=outline.map(([x,y])=>point(x,y,1.34));
  const rim=outline.map(([x,y],i)=>point(x*1.26,y*1.05,.54+.28*Math.sin(i*2.1)));
  const back=outline.map(([x,y],i)=>point(x*1.03-.18,y*.94,-1.25+.38*Math.cos(i*2.4)));
  const facet=(a,b,d,color)=>masonry.triangle(a,b,d,color,faceNormal(a,b,d));
  const stone=['#b59572','#a98c6f','#97795c','#c1a68b'];
  for(let i=0;i<outline.length;i++) {
    const j=(i+1)%outline.length;
    facet(point(0,3.4,1.34),face[i],face[j],'#b59a7e');
    facet(face[i],rim[i],rim[j],stone[i%4]);
    facet(face[i],rim[j],face[j],stone[(i+1)%4]);
    facet(rim[i],back[i],back[j],stone[(i+2)%4]);
    facet(rim[i],back[j],rim[j],stone[i%4]);
    facet(point(0,3.4,-1.94),back[j],back[i],'#a28769');
  }
  box([13,.075,21],[4.1,.19,4.1],'#857b6c');
  for(let i=-4;i<=4;i++) {
    const h=.17+.07*Math.cos(i*2.8);
    masonry.ellipsoid(point(i*.44,.16,1.5+.1*Math.sin(i*2)),[.25,h,.31],
      i%2?'#ad9d86':'#938571',5,2,0,i);
  }
  const letters=signSource(96,576,(ctx,w,h)=>{
    ctx.textAlign='center';
    ctx.textBaseline='middle';
    ctx.fillStyle='#ad281e';
    ctx.font='700 88px "Microsoft YaHei","PingFang SC",sans-serif';
    const chars=Array.from(site.name);
    chars.forEach((char,i)=>ctx.fillText(char,w/2,h*(i+.5)/chars.length));
  });
  plate(letters,point(.04,3.65,1.353),.92,5.52,site.yaw);
  solid(13,21,4.1,4.1,7.55);
}

function universityTown(site,{p,solid,box,volume,inscription,lintel}) {
  const stone=c.limestone, metal='#9baca7';
  // GS7. Two deep frames carry a full-width open pergola. The through
  // carriageway is west of the stone marker and the flight of steps.
  for(const x of [-83,-67,-51,-39,-11,6,23,40,65,74,83]) {
    for(const v of [-8,8]) {
      masonry.tube(p(x,0,v),p(x,24,v),.99,.87,stone,10);
      solid(x,v,1.98,1.98,24);
      for(const y of [.55,6.2,17.2,23.5]) box([x,y,v],[2.05,.33,2.05],metal);
    }
  }
  for(const v of [-8,8]) box([0,23.7,v],[173,1.12,1.24],stone);
  for(let i=-38;i<=38;i++) box([i*2.2,24.26,0],[.38,.69,19.6],stone);
  for(const v of [-3,3]) box([0,24.67,v],[172,.22,.28],metal);
  lintel([0,6.4,-8],[171,.64,4],stone);
  // Closed sides below the stair rails. Darker risers remain visible
  // at noon even when a low camera sees almost none of the treads.
  for(let i=0;i<11;i++) {
    const y=.32+i*.28, z=16.4-i*.76;
    box([24,(y-.07)/2,z-.38],[59,y-.07,.76],'#b3aa9b');
    box([24,y-.035,z-.38],[59,.07,.76],stone);
  }
  solid(24,12.2,59,8.4,3.14);
  volume(24,1.6,59,3.05,13.5,'#b4a68a');
  for(let i=-3;i<=3;i++) {
    const x=24+i*6;
    masonry.tube(p(x,3,3),p(x,14.4,3),.105,.058,metal,6);
    box([x+1.04,13.45,3],[2.15,1.35,.08],['#cd4b32','#eaa43e','#e6ede9','#c64730'][Math.abs(i)]);
  }
  nameStone(site,{p,box,solid});
  for(const x of [-4,5,24,43,52]) {
    const at=(t,h)=>p(x,.32+2.8*t+h,16-7.6*t);
    for(const h of [.45,1.04]) masonry.tube(at(0,h),at(1,h),.052,.052,stone,5);
    for(let i=0;i<=5;i++) masonry.tube(at(i/5,-.06),at(i/5,1.07),.061,.061,stone,5);
  }
  lintel([-25.5,6.28,0],[23,.86,11],metal);
  inscription(site.name,'GUANGDONG UNIVERSITY OF TECHNOLOGY',14,-25.5,6.6,5.55);
  addLampSite(p(-25.5,5.7,3));
}

function scienceAvenue(site,{box,volume,inscription,p,lintel}) {
  const red='#aa4837', deep='#63382e',trim='#e4b389';
  for(const sign of [-1,1]) {
    volume(sign*19,0,5.8,17,7,red);
    box([sign*19,11.5,3.54],[2,9,.19],'#345363');
    for(const v of [-1,1]) box([sign*19,15,v*3.68],[2.92,.58,.41],trim);
    for(let i=0;i<5;i++) {
      const u=sign*(39+i*18),v=i*1.7,h=11.4+i*.87;
      volume(u,v,17.5,h,5.7,red);
      box([u,h+.1,v],[18,.29,6],trim);
      for(let k=0;k<3;k++) for(let j=0;j<4;j++) {
        box([u+(k-1)*4,h*(.15+j*.233),v+2.91],[.95,1.14,.24],deep);
      }
      volume(u+sign*9.2,v,.97,h-1.1,5,deep);
    }
    box([sign*25,10.89,0],[15,1.5,3],red);
    addLampSite(p(sign*14,5.2,2));
  }
  lintel([0,10.75,0],[34,.9,4.9],c.limestone);
  box([0,11.5,0],[34,.7,4.7],red);
  inscription('郑州大学','ZHENGZHOU UNIVERSITY',11.8,0,11.5,2.54);
}

function sideGate(site,{box,volume,inscription,p,lintel}) {
  const span=site.w, wall=site.zone==='Z01'?'#d1b698':'#c2c7bd';
  const height=site.floors===3?10:5.8;
  const opening=site.zone==='Z01'?12:9;
  for (const side of [-1,1]) {
    const u=side*(opening+1.45);
    volume(u,0,2.9,height,5.4,wall);
    const extension=span/2-opening-2.9;
    volume(side*(span/2-extension/2),0,extension,2.67,2.31,wall);
    box([u,height*.55,2.79],[1.1,height*.71,.24],'#59727a');
    box([u,height,0],[3.27,.35,5.8],c.limestone);
    addLampSite(p(u-side*1.7,height-.82,0));
  }
  lintel([0,height-.65,0],[2*opening+3,1.3,4.26],wall);
  box([0,height+.15,0],[2*opening+3.4,.36,4.77],c.limestone);
  inscription(site.name,site.zone==='Z01'?'ZHENGZHOU UNIVERSITY':'GDUT',5.7,0,height-.6,2.19);
}

export function entrance(site,a,lintels) {
  // Keep the span open to riders. Only the planting pass needs its underside.
  function lintel(center,size,color) {
    a.box(center,size,color);
    const [x,y,z]=a.p(...center), [w,h,d]=size;
    lintels.push(campusFootprint(x,z,w,d,site.yaw,y-h/2));
  }
  const draw=site.form==='sideGate'?sideGate:site.zone==='G01'?universityTown:scienceAvenue;
  draw(site,{...a,lintel});
}
