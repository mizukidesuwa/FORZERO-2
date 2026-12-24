import { frontageMaterial as family } from '../../../data/map-assets.js';
import { emitCourtyardBench, emitLowTree, emitStreetTreeBed } from '../../assets/index.js';
import { campusFootprint, facadeName, facadeOf, lotBox, lotPart, foliage, masonry, pavement, scenery, uclFixtures } from '../../geometry.js';
import { lawnPatch } from '../../surfaces.js';
import { windowCourse } from './block-fronts.js';

const stock='#ae806b', pale='#d6cbb7', bronze='#46504a';
function portal(face,width,title,sub) {
  face.panel(0,2.12,width+1.22,4.24,pale,.11);
  face.panel(0,1.94,width,3.88,bronze,.16);
  for (const u of [-.32,0,.32]) {
    face.panel(u*width,1.65,width*.29,2.96,'#577072',.21);
    face.panel(u*width,2.93,width*.29,.10,bronze,.24);
  }
  masonry.box(face.point(0,4.32,.40),[width+1.56,.36,1.05],pale,face.yaw);
  for(let i=0;i<3;i++) masonry.box(face.point(0,.065+i*.09,1.04-i*.31),
    [width+1.05,.13+i*.18,.34],pale,face.yaw);
  facadeName(face,title,sub,4.98,width+1.42,.75,'#746a57','#fff1d2');
}

function academicWing(lot,wall,floors=4) {
  const h=lot.height;
  lotBox(lot,0,h/2,0,lot.w,h,lot.depth,wall);
  for(let side=0;side<4;side++) {
    const f=facadeOf(lot,side);
    windowCourse(f,-f.width/2,f.width/2,.64,h-.65,Math.max(1,Math.round(f.width/2.67)),floors,family.stone,wall);
  }
  for(const [y,width] of [[.33,.66],[4.15,.24],[h-.32,.44]]) lotBox(lot,0,y,0,lot.w+.23,width,lot.depth+.23,pale);
}

// The east end facing Thornhaugh is semicircular. Lay each radial bay on its
// own tangent so the stone courses and steel windows turn with the brickwork.
export function collegeBuilding(lot) {
  const r=lot.depth/2, cx=lot.x+lot.w/2-r, straight=lotPart(lot,-r/2,0,lot.w-r,lot.depth,lot.height);
  academicWing(straight,stock);
  const attic=lotPart(straight,-1,0,straight.w-3.2,straight.depth-4.6,2.9);
  lotBox(attic,0,lot.height+1.42,0,attic.w,2.9,attic.depth,stock);
  for(let side=0;side<4;side++) {
    const f=facadeOf(attic,side);
    windowCourse(f,-f.width/2,f.width/2,lot.height,lot.height+2.68,Math.max(1,Math.round(f.width/2.67)),1,family.stone,stock);
  }
  const h=lot.height,n=10;
  for(let i=0;i<n;i++) {
    const a=i*Math.PI/n,b=(i+1)*Math.PI/n,m=(a+b)/2;
    const at=(angle,y,radius)=>[cx+radius*Math.sin(angle),y,lot.z+radius*Math.cos(angle)];
    const width=2*r*Math.sin((b-a)/2), radius=r*Math.cos((b-a)/2), normal=[Math.sin(m),0,Math.cos(m)];
    const point=(u,y,v)=>[cx+normal[0]*(radius+v)+Math.cos(m)*u,y,lot.z+normal[2]*(radius+v)-Math.sin(m)*u];
    const face={width,normal,point};
    masonry.quad(at(a,0,r),at(b,0,r),at(b,h,r),at(a,h,r),stock,normal);
    windowCourse(face,-width/2,width/2,.64,h-.65,1,4,family.stone,stock,.012);
    masonry.triangle([cx,h,lot.z],at(a,h,r),at(b,h,r),'#817a6c',[0,1,0]);
    for(const [y,thick] of [[.33,.66],[4.15,.24],[h-.32,.44]]) masonry.quad(
      at(a,y-thick/2,r+.105),at(b,y-thick/2,r+.105),at(b,y+thick/2,r+.105),at(a,y+thick/2,r+.105),pale,normal);
  }
  portal(facadeOf(straight,0),5.2,'SOAS','COLLEGE BUILDINGS');
}

export function birkbeckBuilding(lot) {
  academicWing(lot,'#a67b69',6);
  const f=facadeOf(lot,1);
  const width=19;
  f.panel(0,6.65,width,13.3,'#455c60',.18);
  for(let i=-3;i<=3;i++) f.panel(i*2.58,6.74,.19,13.3,'#b6beb6',.28);
  for(let i=1;i<=4;i++) f.panel(0,i*2.67,width,.16,'#a6b7b1',.30);
  masonry.box(f.point(0,4.72,1.08),[13.4,.32,2.56],'#8f9e9d',f.yaw);
  f.panel(0,2.05,6.4,4.08,'#35494c',.34);
  for(const u of [-2.0,0,2.0]) f.panel(u,1.85,1.76,3.48,'#697f7d',.38);
  facadeName(f,'BIRKBECK','UNIVERSITY OF LONDON',14.28,12.4,1.35);
}

export function warburgBuilding(lot) {
  academicWing(lot,'#b59673',5);
  portal(facadeOf(lot,1),3.8,'WARBURG INSTITUTE','WOBURN SQUARE');
}

export function galleryBuilding(lot) {
  // Nicholas Hare's gallery has a low windowless exhibition hall with a
  // drum above the entrance and a taller teaching range facing the street.
  const buff='#ab8362', brick='#b58662', h=lot.height;
  const hall=lotPart(lot,-lot.w*.18,0,lot.w*.64,lot.depth,h);
  lotBox(hall,0,h/2,0,hall.w,h,hall.depth,buff);
  for(let side=0;side<4;side++) {
    const f=facadeOf(hall,side);
    windowCourse(f,-f.width/2,f.width/2,.08,h-.14,Math.max(1,Math.round(f.width/2.4)),3,family.brickwork,buff);
  }
  const drumX=hall.x-hall.w*.09;
  masonry.tube([drumX,h-.14,hall.z],[drumX,h+2.0,hall.z],4.35,4.35,'#dad1bd',24,true);
  const range=lotPart(lot,lot.w*.32,0,lot.w*.36,lot.depth,15.4);
  lotBox(range,0,range.height/2,0,range.w,range.height,range.depth,brick);
  for(let side=0;side<4;side++) {
    const f=facadeOf(range,side),count=Math.max(2,Math.round(f.width/3.5));
    windowCourse(f,-f.width/2,f.width/2,.65,range.height-.49,count,4,family.gallery,brick);
  }
  lotBox(range,0,range.height-.15,0,range.w+.34,.26,range.depth+.34,'#c5b7a2');
  const f=facadeOf(hall,2);
  f.panel(0,3.65,8.9,7.3,'#695c50',.18);
  for(const u of [-2.6,0,2.6]) {
    f.panel(u,3.45,2.43,6.60,'#516063',.22);
    for(const y of [2.6,4.2,5.5]) f.panel(u,y,2.43,.10,'#bfb08d',.26);
  }
  for(const u of [-5.0,5.0]) masonry.box(f.point(u,3.8,.49),[.78,7.6,1.16],pale,f.yaw);
  masonry.box(f.point(0,7.72,.49),[10.8,.57,1.23],pale,f.yaw);
  facadeName(f,'BRUNEI GALLERY','SOAS',8.8,7.6,.70,'#a58261','#302d28');
  for(const x of [-4.8,4.8]) {
    lotBox(hall,x,h+.22,4.2,6.0,.45,1.8,'#c3b9a8');
    lotBox(hall,x,h+.49,4.2,5.64,.21,1.45,'#6e7a5c');
  }
}

export function northBlockEntrance(north) {
  portal(facadeOf(lotPart(north,-10,0,15,north.depth,north.height),2),6.8,'SOAS','PAUL WEBLEY WING');
}

function courtPaving(x,z,w,d,tint,y=.033) {
  pavement.quad([x-w/2,y,z-d/2],[x-w/2,y,z+d/2],[x+w/2,y,z+d/2],[x+w/2,y,z-d/2],tint);
}
function precinctTree(x,z,yaw,size) {
  emitStreetTreeBed({x,z,yaw,includeTree:false},{scenery,
    footprint:(px,pz,w,d,angle,h)=>uclFixtures.push(campusFootprint(px,pz,w,d,angle,h))});
  emitLowTree({x,z,size,crown:'#697e50'},{scenery,foliage});
}
export function universityWalk() {
  // North Quad opens east of Holden's north range. The two lawns frame the
  // pedestrian approach around the gallery and keep the tower visible.
  courtPaving(178,368,34,34,'#b8ac98');
  for(const [x,z,w,d] of [[179,360,23,12],[176.5,377.5,25,12],[115,337,13,17]]) {
    lawnPatch(pavement,()=>courtPaving(x,z,w,d,'#85946b',.05));
    for(const sign of [-1,1]) {
      const px=x+sign*(w/2-2.7),pz=z+sign*(d/2-2.4);
      precinctTree(px,pz,0,2.22);
    }
  }
  courtPaving(124.5,284,17.4,96,'#b3a48f');
  courtPaving(157.5,330,75,9.1,'#c4b8a4');
  courtPaving(119.6,336.2,23,28,'#b6a691');
  for(const x of [119.4,131.5]) for(const z of [273,287,302,317]) {
    precinctTree(x,z,Math.PI/2,1.85);
  }
  for(const z of [282,298,312]) {
    emitCourtyardBench({reverse:true,x:120.4,z,yaw:Math.PI/2},{scenery});
    uclFixtures.push(campusFootprint(120.4,z,2.1,.65,Math.PI/2,.9));
  }
  for(const x of [138,149,160,171,182]) {
    pavement.quad([x-.09,.038,325.5],[x-.09,.038,334.4],[x+.09,.038,334.4],[x+.09,.038,325.5],'#9a9082');
  }
}
