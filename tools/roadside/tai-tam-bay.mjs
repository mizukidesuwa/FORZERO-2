// A waterworks silhouette inside the dam and an open-water view beyond
// the headland. Only mesh sinks are used here, after the world is frozen.
import { TAU, mix, tint, subtract, normalize, cross } from '../map-kit/src/core/math.js';
import { emitMasonryArch } from '../map-kit/src/world/assets/masonry-arch.js';
import { nightGlass } from '../map-kit/src/world/night-glass.js';
import { emitValveTower, emitCliffOutcrop } from '../map-kit/src/world/assets/mountain-scenery.js';

function frame(x, z, yaw, scale=1) {
  const c=Math.cos(yaw)*scale, s=Math.sin(yaw)*scale;
  return (u,y,v=0)=>[x+c*u+s*v, y*scale, z-s*u+c*v];
}

export function intakeGallery(mesh) {
  // The arcade runs from the existing stone apron into the flooded cove.
  const x=-23.2, z=88.8, radius=3.25, height=18.8;
  const trim='#e1d4b9', iron='#315655', shadow='#203c42', brass='#d49b47';
  const shaft=height*.78;
  const pillar=(y1,y2,r1,r2,col)=>mesh.tube([x,y1,z],[x,y2,z],r1,r2,col,8);
  emitValveTower({x,z,height,radius},{scenery:mesh});
  pillar(7.47,7.95,3.34,4.02,'#94816b');
  pillar(7.95,8.19,4.10,4.10,trim);
  pillar(8.2,8.53,3.32,3.24,'#856f5a');
  pillar(13.87,14.09,3.12,3.24,trim);
  pillar(14.45,14.73,3.3,3.73,shadow);
  // A shallow copper skirt, eight folded roof seams and a ball finial.
  pillar(shaft+.28,shaft+.67,3.94,3.43,'#38736d');
  pillar(height-.29,height+.15,.52,.34,iron);
  pillar(height+.15,height+1.36,.12,.052,brass);
  mesh.ellipsoid([x,height+.46,z],[.28,.28,.28],brass,7,4);
  for(let i=0;i<8;++i) {
    const a=i*TAU/8, pt=frame(x,z,a), face=a+TAU/16, at=frame(x,z,face);
    mesh.tube(pt(3.72,shaft+.46),pt(.42,height-.18),.065,.049,'#7d9f8f',5,false);
    // Tall dark louvres across the drum, divided by a narrow granite mullion.
    nightGlass(mesh,.18,()=>mesh.box(at(2.84,11.58),[.16,3.5,1.62],shadow,face));
    mesh.box(at(2.95,11.55),[.14,3.55,.105],trim,face);
    for (const y of [10.45,11.13,11.81,12.49])
      mesh.box(at(2.94,y),[.1,.10,1.59],iron,face);
    for (const y of [9.77,13.37])
      mesh.box(at(2.93,y),[.31,.19,1.91],trim,face);
    if(i!==5) {
      for (const y of [8.62,9.19])
        mesh.tube(pt(3.96,y),pt(2.8,y,-2.8),.052,.052,iron,5,false);
    }
    mesh.tube(pt(3.96,8.18),pt(3.96,9.26),.066,.066,iron,6);
  }
  const bx=-38.5,bz=111.7;
  const yaw=-Math.atan2(z-bz,x-bx), width=Math.hypot(x-bx,z-bz)-2.78;
  const pt=frame(bx,bz,yaw), mid=pt(width/2,0);
  emitMasonryArch({x:mid[0],z:mid[2],yaw,width,depth:2.15,height:8.14,bays:3},{scenery:mesh});
  for (const side of [-1,1]) {
    const edge=.94*side;
    for (const y of [8.56,9.17])
      mesh.tube(pt(0,y,edge),pt(width-1,y,edge),.052,.052,iron,6);
    for (let i=0;i<=12;++i) {
      const u=(width-1)*i/12;
      if(i%4===0) {
        mesh.box(pt(u,8.72,edge),[.38,1.24,.36],'#ae9b7d',yaw);
        mesh.box(pt(u,9.36,edge),[.48,.15,.46],trim,yaw);
      } else mesh.tube(pt(u,8.12,edge),pt(u,9.22,edge),.056,.056,iron,5);
    }
  }
}

// Use a separate face for the unlit side of sailcloth. Both faces get
// their own normals, as the coast can be ridden in either direction.
function panel(mesh, a,b,c,d, color, reverse=false) {
  const n=normalize(cross(subtract(b,a),subtract(c,a)));
  mesh.quad(a,b,c,d,color,n);
  if(reverse) mesh.quad(d,c,b,a,color,[-n[0],-n[1],-n[2]]);
}

// Low, sweeping sheer and a taller box stern. The painted belt follows
// each individual station so there are no floating gunwales at the bow.
function hull(mesh,pt,paint,trim) {
  const stations=[[-9.6,2.4,1.6],[-7,1.77,2.38],[-2,1.36,2.67],
    [3.8,1.32,2.45],[7.6,1.64,1.55],[10.4,2.16,.06]];
  const section=([u,top,beam],side)=>[
    pt(u*.82,-.42,side*beam*.57),pt(u*.94,top*.4,side*beam*.89),
    pt(u*.998,top-.19,side*beam),pt(u,top,side*beam),
  ];
  for(let i=1;i<stations.length;++i) {
    const a=stations[i-1], b=stations[i];
    for(const side of [1,-1]) {
      const s=section(a,side),t=section(b,side);
      for(let j=0;j<3;++j) {
        const q=[s[j],t[j],t[j+1],s[j+1]];
        if(side<0) q.reverse();
        panel(mesh,...q,[tint(paint,.67),paint,trim][j]);
      }
    }
    panel(mesh,pt(a[0],a[1],a[2]),pt(b[0],b[1],b[2]),pt(b[0],b[1],-b[2]),
          pt(a[0],a[1],-a[2]),'#9b704a');
  }
  for(const end of [stations[0],stations.at(-1)]) {
    const l=section(end,1),r=section(end,-1);
    for(let j=0;j<3;++j) panel(mesh,l[j],r[j],r[j+1],l[j+1],j===2?trim:paint,true);
  }
}

function junk(mesh,x,z,yaw,size) {
  const pt=frame(x,z,yaw,size);
  const pole=(a,b,r,color,sides=5)=>mesh.tube(pt(...a),pt(...b),size*r,size*r,color,sides,false);
  const box=(p,d,color)=>mesh.box(pt(...p),d.map(a=>a*size),color,yaw);
  const wood='#552c25', rope='#744938', brass='#d39d53';
  hull(mesh,pt,'#763e2c',brass);
  box([-3.1,2.28,0],[9.7,1.71,3.5],'#462d2b');
  for(const side of [-1,1]) {
    nightGlass(mesh,.88,()=>box([-3.05,2.47,side*1.77],[9,.84,.09],'#18323e'));
    for(let i=0;i<=7;++i) box([-7.54+1.28*i,2.47,side*1.83],[.14,.97,.12],brass);
    pole([-8.9,2.34,side*1.6],[-8.9,3.3,side*1.6],.08,wood);
  }
  box([-3.12,3.17,0],[10.34,.31,4.03],'#683c2d');
  box([-3.12,3.35,0],[9.91,.18,3.82],'#c38953');
  const colors=['#be3226','#db3b20','#ec4823','#fe5928','#fa7039','#fe6225','#ec4620'];
  function sail(u,foot,width,height,rake,twist,count) {
    const mastTop=foot+height+.81;
    const heel=[u,1.46,0], peak=[u+rake,mastTop,-.7];
    pole(heel,peak,.16,wood,7);
    pole([u+rake,mastTop-.45,peak[2]],[u+width*.63,1.94],.043,rope);
    const rows=[];
    for(let j=0;j<=count;++j) {
      const t=j/count;
      const luff=u+rake*t+.86*width*(1-.62*t*t);
      const leech=u+rake*t-width*(.15+.20*Math.sin(Math.PI*t));
      const y=foot+height*t;
      const back=y+height*(.06-.19*t);
      const at=v=>pt(mix(leech,luff,v),mix(back,y,v),twist*(.12-v)+Math.sin(Math.PI*v)*.4-.67*t);
      const row=[at(0),at(.48),at(1)];
      for(let k=0;k<2;k++) {
        mesh.tube(row[k],row[k+1],.078*size,.078*size,wood,5,false);
        if(j) panel(mesh,rows[j-1][k],rows[j-1][k+1],row[k+1],row[k],
                     tint(colors[j-1],k?.92:1.),true);
      }
      if(j) mesh.tube(rows[j-1][0],row[0],.051*size,.051*size,rope,5,false);
      rows.push(row);
    }
    const p=u+rake;
    panel(mesh,pt(...peak),pt(p,mastTop-.68,peak[2]),pt(p-2.15,mastTop-.32,-.48),
          pt(p-1.9,mastTop-.16,-.52),'#eeb04b',true);
  }
  sail(-7.55,4.06,5.05,8.2,-.85,.87,5);
  sail(-.39,4.48,7.1,12.34,-1.47,.93,7);
  sail(6.66,3.26,4.44,7.55,-.32,.68,5);
}

function cutter(mesh,x,z,yaw,size,trim) {
  const pt=frame(x,z,yaw,size);
  hull(mesh,pt,'#234054','#f7edcd');
  mesh.box(pt(-1,1.75),[7.5*size,1.18*size,3.28*size],'#ebdfbc',yaw);
  mesh.tube(pt(1,1.5),pt(.47,23),size*.16,size*.113,'#755e43',5,false);
  for(const [l,r,top] of [[.95,-9.3,22.2],[1.54,9.58,17.46]]) {
    const at=(t,v)=>pt(mix(mix(l,r,v),.6,t),mix(3.3-.78*v,top,t),.93*(1-t)*Math.sin(v*Math.PI));
    for(const [lo,hi,col] of [[0,.13,trim],[.13,.93,'#fff5d6']]) {
      panel(mesh,at(lo,0),at(lo,.5),at(hi,.5),at(hi,0),col,true);
      panel(mesh,at(lo,.5),at(lo,1),at(hi,1),at(hi,.5),tint(col,.93),true);
    }
  }
}

function headland(mesh,x,z) {
  // Separate overlapping shelves at the waterline keep the promontory
  // legible under low sun as well as from the high road.
  for(const [u,v,w,h,yaw] of [[-27,8,38,6,.12],[-9,6,32,11,-.18],[8,1,43,10,.22],
                              [31,0,29,6,-.58],[8,-12,21,4,.29],[-53,-4,11,2,-.38],
                              [-40,-14,14,2.7,-.58],[52,-9,13,2.3,.7]]) {
    emitCliffOutcrop({x:x+u,z:z+v,width:w,depth:w*.71,height:h,yaw},{scenery:mesh});
  }
  // A small masonry navigation light with a red gallery and a glazed lantern.
  const pt=frame(x-7,z+3,0);
  const course=(a,b,low,high,color)=>mesh.tube(pt(0,a),pt(0,b),low,high,color,10);
  course(-1,11.4,6.8,4.7,'#878379');
  course(11.4,12.1,5,5,'#beac8a');
  course(12.1,24,3.25,2.06,'#fff2cc');
  for(let i=0;i<4;i++) {
    const a=i*TAU/4;
    mesh.box(pt(2.76*Math.cos(a),17.4,-2.76*Math.sin(a)),[.51,1.87,.69],'#234453',a);
  }
  course(24,24.87,2.45,3.4,'#963c2c');
  course(24.87,25.4,3.4,3.4,'#de6040');
  course(25.4,27.6,1.84,1.84,'#294552');
  nightGlass(mesh,5,()=>course(25.91,27.23,1.95,1.95,'#ffe3a0'));
  course(27.6,29.55,2.35,.2,'#cf5032');
  course(29.55,31,.11,.085,'#73504a');
  for(let i=0;i<10;i++) {
    const a=i*TAU/10,b=(i+1)*TAU/10;
    const rail=(a,h)=>pt(Math.cos(a)*3.29,h,Math.sin(a)*3.29);
    mesh.tube(rail(a,25.23),rail(a,26.46),.071,.071,'#893e2e',4,false);
    mesh.tube(rail(a,26.46),rail(b,26.46),.093,.093,'#b03a2a',4,false);
  }
}

// Flight centres, horizontal radii and phases for this edition of the art.
// The first circuit passes over the dam. The second stays inside the sails.
export const egretFlights={
  map:'tai-tam-tuk', revision:'5',
  circuits:[
    {x:-20,y:16.5,z:118,rx:27,rz:17,phase:-2.52,rate:-.318},
    {x:80,y:16.8,z:239,rx:44,rz:29,phase:.97,rate:.22},
  ],
};

export function outerBay(mesh) {
  junk(mesh,73,291,-.22,1.22);
  cutter(mesh,-6,350,-.12,.59,'#b1895d');
  headland(mesh,225,329);
}
