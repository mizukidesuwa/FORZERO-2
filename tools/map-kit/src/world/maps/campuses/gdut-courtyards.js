import { TAU, UP, cross, normalize, subtract } from '../../../core/math.js';
import { campusGeometry as style } from '../../../data/campus-survey.js';
import { addLampSite, masonry, pavement, terrain } from '../../geometry.js';

const { limestone, concrete } = style;

// Flush ground markings use the existing grass datum. Keep small gaps
// between stone treads so they read as garden steps, not a new street.
function rect(x,z,w,d,y,tint,mesh=pavement) {
  const at=(a,b)=>[x+a*w/2,y,z+b*d/2];
  mesh.quad(at(-1,-1),at(-1,1),at(1,1),at(1,-1),tint,UP);
}

function downlight(x,y,z) {
  masonry.box([x,y,z],[1.35,.13,.38],'#f5e7c9');
  addLampSite([x,y-.12,z]);
}

// The seven west terrace wells reuse the irregular engineering terrace profile. One
// sixteen-edge loop fits the square corners and the two flat guard rails.
// Both sides are visible through the opening, including from below.
export function engineeringWell(x,z,span,level,phase) {
  const rim=Array.from({length:16},(_,i)=>{
    const angle=i*TAU/16,c=Math.cos(angle),s=Math.sin(angle);
    const inner=span*(.265+.059*Math.sin(angle*3+phase)+.037*Math.sin(angle*2-phase));
    const outer=span*.5/Math.max(Math.abs(c),Math.abs(s));
    const point=(r,h)=>[x+c*r,level+h,z+s*r];
    return {inside:h=>point(inner,h),outside:h=>point(outer,h)};
  });
  for(const [i,a] of rim.entries()) {
    const b=rim[(i+1)%rim.length];
    masonry.quad(a.inside(0),b.inside(0),b.outside(0),a.outside(0),'#b3aca2',UP);
    masonry.quad(a.inside(-.44),a.outside(-.44),b.outside(-.44),b.inside(-.44),'#837f75',[0,-1,0]);
    masonry.quad(a.inside(0),a.inside(-.44),b.inside(-.44),b.inside(0),'#e1d5c2');
    masonry.quad(a.outside(0),b.outside(0),b.outside(-.44),a.outside(-.44),'#c9c6b9');
    if(i%2===0)masonry.tube(a.inside(0),a.inside(1.05),.058,.058,'#8c8277',3,false);
    const n=normalize(cross(subtract(b.inside(0),a.inside(0)),UP));
    for(const h of [.44,1.03]) {
      const bottom=h-.085,top=h+.085;
      masonry.quad(a.inside(bottom),b.inside(bottom),b.inside(top),a.inside(top),'#f5e8d9',n);
      masonry.quad(b.inside(bottom),a.inside(bottom),a.inside(top),b.inside(top),'#e3d8c8',n.map(v=>-v));
    }
  }
}

// GS2, GS3 and GS7. Continue the west gallery from the north edge of
// Engineering I's openwork terrace. The spans run between the two existing
// rows of trees. All new loads return to the end frames of the wings.
function westGallery(survey) {
  const [first,...wings]=survey.lots.filter(lot=>lot.form==='engineering').sort((a,b)=>b.z-a.z);
  const axis=first.x-first.w/2-12.65;
  const level=5.64, roof=5.6+(first.floors-1)*3.85;
  const south=first.z-71, north=wings.at(-1).z-8;
  const half=3.65;
  const beam=(x,y,a,b,w,h,color)=>masonry.box([x,y,(a+b)/2],[w,h,b-a],color);

  // Recesses at each entrance leave the hall end open to the crosswalk.
  let end=south;
  for (const [i,wing] of wings.entries()) {
    const z=Math.min(wing.z,end-8), face=wing.x-wing.w/2;
    if (end>z+8) {
      const length=end-z-8;
      for(let j=1;j<=4;j++) {
        const v=z+8+length*j/5;
        masonry.box([axis,level-.56,v],[half*2,.26,.52],concrete);
        downlight(axis,level-.76,v);
      }
      beam(axis,level-.22,z+8,end,half*2,.44,limestone);
      for(const side of [-1,1]) {
        const x=axis+side*(half-.18);
        beam(x,level-.31,z+8,end,.44,.91,concrete);
        beam(x,level+.44,z+8,end,.21,.64,'#bab6a8');
        beam(x,level+1.06,z+8,end,.15,.14,limestone);
      }
    }
    engineeringWell(axis,z,16,level,.57+i*1.31);
    const reach=face-axis+2;
    masonry.box([axis+8+(reach-8)/2,level-.22,z],[reach-8,.44,16],limestone);
    for(const side of [-1,1]) {
      const edge=z+side*7.7;
      masonry.box([axis+3,level-.58,edge],[23,.66,.51],concrete);
      masonry.box([axis+3,roof,edge],[23,.68,.64],limestone);
      masonry.tube([axis-7.6,level,edge],[axis-7.6,roof,edge],.37,.32,limestone,8,false);
      // Knee braces spring from the two existing full-height columns.
      const base=[face+2,2.9,wing.z+side*(wing.depth/2-1.2)];
      masonry.tube(base,[axis-7.6,level-.55,edge],.62,.36,concrete,6,false);
      masonry.tube(base,[axis+4,level-.55,edge],.53,.33,concrete,6,false);
      for(const u of [-7.8,-3.5,3.5,7.8,reach-.5])
        masonry.tube([axis+u,level,edge],[axis+u,level+1.1,edge],.087,.087,concrete,3,false);
      for(const y of [level+.48,level+1.04]) {
        if(side<0 && i===wings.length-1)
          masonry.box([axis+3,y,edge],[22,.18,.17],limestone);
        else {
          masonry.box([axis-5.65,y,edge],[4.65,.18,.17],limestone);
          masonry.box([axis+9,y,edge],[11,.18,.17],limestone);
        }
      }
    }
    downlight(axis+10,level-.53,z);
    masonry.box([face+2,3.69,z],[4.4,.35,11.7],limestone);
    masonry.box([face+2,3.49,z],[4.04,.12,11.34],'#677f7b');
    for(const side of [-1,1]) {
      masonry.box([face+1.96,1.72,z+side*4.8],[.39,3.44,1.12],concrete);
      masonry.box([face+1.84,1.67,z+side*1.84],[.16,3.3,3.61],'#365863');
      masonry.box([face+1.69,1.67,z+side*.21],[.09,1.13,.1],limestone);
    }
    for(const y of [level+.48,level+1.04])beam(axis-7.84,y,z-8,z+8,.16,.17,limestone);
    for(let j=-4;j<=4;j++)
      masonry.box([axis+3.5,roof+.45,z+j*1.82],[23,.34,.29],limestone);
    end=z-8;
  }

  // A continuous open crown and paired hangers allow long views through
  // the frame. Keep the underside over both cross streets above 4.8 m.
  const bays=Math.ceil((south-north)/8);
  for(const side of [-1,1]) {
    const x=axis+side*(half-.18);
    beam(x,roof,north,south,.63,.83,limestone);
    for(let i=0;i<bays;i++) {
      const z=north+(south-north)*(i+.5)/bays;
      if(wings.some(wing=>Math.abs(z-wing.z)<8.6))continue;
      masonry.tube([x,level,z],[x,roof,z],.17,.17,limestone,4,false);
      if(side>0) masonry.box([axis,roof+.46,z],[9.3,.37,.31],limestone);
    }
  }
}

// GS2 and the civil engineering Youth League's 2020 campus plan both
// show an east-west oval between North Road and the dormitory footpath.
// Use the corrected centre but measure the oval in metres, not map pixels.
function eastField(survey) {
  const [x,z]=survey.point(540,148.5);
  const chalk='#f3e5bd', run=28, radius=28;
  const mark=(u,v,w,d,y,tint)=>rect(x+u,z+v,w,d,y,tint);
  function oval(half,[inner,outer],y,tint) {
    const point=(j,r)=>{
      const angle=TAU*(j-.5)/32;
      return [x+Math.cos(angle)*r+half*Math.sign(Math.cos(angle)),y,z+Math.sin(angle)*r];
    };
    for(let i=0;i<32;i++)
      masonry.quad(point(i,inner),point(i+1,inner),point(i+1,outer),point(i,outer),tint,UP);
  }
  for(let i=0;i<4;i++) {
    const r=radius-1.22*i;
    oval(run,[r-1.22,r-.11],.025,i%2?'#b76552':'#b85944');
    oval(run,[r-.11,r],.025,chalk);
  }
  oval(run,[radius-5,radius-4.88],.025,chalk);
  for(let i=0;i<10;i++)rect(x+(i-4.5)*7.2,z,7.2,36,.018,i%2?'#729850':'#629056',terrain);
  for (const side of [-1,1]) {
    mark(0,side*18,72,.16,.031,chalk);
    mark(side*36,0,.16,36,.031,chalk);
    mark(side*26,0,.16,19,.031,chalk);
    for (const end of [-1,1])mark(side*31,end*9.5,10,.16,.031,chalk);
    mark(side*run,side*(radius-2.5),.17,5,.037,chalk);
  }
  mark(0,0,.16,36,.031,chalk);
  oval(0,[6,6.16],.032,chalk);
}

// Grass seams between the stones leave each informal crossing legible
// without suggesting a new paved connection in the street network.
function landing(x,z,steps) {
  for(let j=0;j<steps;j++) {
    const u=x-(j+.5)*1.42;
    rect(u,z,1.21,3.5,.023,j%3?'#b7b699':'#bfc2a7');
    rect(u,z-2.05,1.21,.37,.023,concrete);
    rect(u,z+2.05,1.21,.37,.023,concrete);
  }
}

// GS3, GS10. Keep the central doors, passage axes and marked bicycle
// shelters open. The soft beds sit on grass, never new kerbs or walls.
function plantedCourts({survey,paved,wet,plaza}) {
  const clear=(x,z)=>!paved(x,z,4.4)&&!wet(x,z)&&!plaza(x,z);
  function border(x,z,side) {
    if(!clear(x,z)||!clear(x-5,z)||!clear(x+5,z))return;
    // Flush turf edging, with clipped corners and a lighter centre.
    // No freestanding flowers or raised mounds in the riding line.
    const sections=[[-5,.39],[-4.3,1.08],[4.3,1.08],[5,.39]];
    const at=(i,v)=>[x+sections[i][0],.018,z+v*sections[i][1]];
    const edge='#709756';
    for(const i of [0,2])terrain.quad(at(i,-1),at(i,1),at(i+1,1),at(i+1,-1),edge,UP);
    for(const [lo,hi,tone] of [[-1,-.6,edge],[-.6,.6,side>0?'#809e5c':'#7aa065'],[.6,1,edge]])
      terrain.quad(at(1,lo),at(1,hi),at(2,hi),at(2,lo),tone,UP);
  }
  for(const lot of survey.lots) {
    const {form,x,z,w,depth}=lot;
    if(form==='engineering' && lot.zone==='G04') {
      const west=x-w/2;
      // The southern entrance already opens onto the paved plaza.
      if(!plaza(west,z))landing(west+2,z,10);
      for(const side of [-1,1]) {
        border(west-6.5,z+side*5.3,side);
        border(west-25,z+side*8.4,-side);
        for(const face of [-1,1]) {
          border(x+side*w*.34,z+face*(depth/2+3.4),side);
          border(x+side*w*.14,z+face*(depth/2+3.4),-side);
        }
      }
    }
    if(form!=='dorm')continue;
    for (const side of [-1,1]) border(x+side*w*.34,z-depth/2-2.65,side);
  }

  // Parallel pairs on the GS2 plan. Only the courts between the rows,
  // not North Road or the West Gate approach, receive the garden strips.
  for(const [u,v,width] of [[607,220.5,38],[607,201.5,38],[607,153,38],
      [536,220,49],[536,201,49],[467,155,47],[258,160,37],
      [202,202,41],[201,158.5,41],[127,158.5,41],[68,157.5,41]]) {
    const [x,z]=survey.point(u,v);
    for(const s of [-1,1]) {
      const span=width*survey.scale/2-7;
      const mid=x+s*(span+4)/2;
      const strip=span-4;
      // Each lawn comprises three adjoining strips. Keep them on one
      // plane and stop all three short of the central door crossing.
      rect(mid,z,strip,4.6,.017,'#7b9e5e',terrain);
      for(const k of [-1,1])rect(mid,z+2.6*k,strip,.6,.017,'#688d54',terrain);
      const slots=Math.floor(strip/3.5);
      for(let j=0;j<slots;j++) {
        const px=mid+strip*((j+.5)/slots-.5);
        rect(px,z+4*s,strip/slots-.35,1.12,.019,j%4?'#aab38b':'#bcc19d');
      }
    }
  }
}

/** @param {import('./layout.js').CampusLayout} layout */
export function gdutCourtyards(layout) {
  westGallery(layout.survey);
  eastField(layout.survey);
  plantedCourts(layout);
}
