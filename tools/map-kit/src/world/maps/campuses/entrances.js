import { campusGeometry as c } from '../../../data/campus-survey.js';
import { addLampSite, campusFootprint, masonry } from '../../geometry.js';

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
  for(let i=0;i<11;i++) box([24,.16+i*.28,16-i*.76],[59,.32,.8],stone);
  solid(24,12.2,59,8.4,3.14);
  volume(24,1.6,59,3.05,13.5,'#b4a68a');
  for(let i=-3;i<=3;i++) {
    const x=24+i*6;
    masonry.tube(p(x,3,3),p(x,14.4,3),.105,.058,metal,6);
    box([x+1.04,13.45,3],[2.15,1.35,.08],['#cd4b32','#eaa43e','#e6ede9','#c64730'][Math.abs(i)]);
  }
  // Slender ochre name stone with a tapered, faceted crown.
  const root=p(13,0,21);
  masonry.tube(root,p(13.6,4.4,21),2.44,1.65,'#c3996b',7);
  masonry.tube(p(13.6,4.4,21),p(13.1,7.55,21),1.65,.37,'#ddb27d',7);
  solid(13,21,4.1,4.1,7.55);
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
