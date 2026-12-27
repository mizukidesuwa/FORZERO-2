import { WATER_Y, cross, dot, normalize, subtract } from '../../../core/math.js';
import { scenery } from '../../geometry.js';

const pine='#145552', jade='#218279', red='#bd4234', lacquer='#832e28';
const amber='#d88b34', gold='#f4be5f', ivory='#ffedbb', ink='#21343a';

const normal=(a,b,c)=>normalize(cross(subtract(b,a),subtract(c,a)));

function panel(a,b,c,d,color) {
  scenery.quad(a,b,c,d,color,normal(a,b,c));
}

// Carved pieces with a raised ridge. Orient the facets from the two
// ridges so the same pattern can be mirrored on the opposite side.
function carve(rim,front,back,light,shade) {
  for(const tip of [front,back]) {
    const outward=subtract(tip,tip===front?back:front);
    for(let i=0;i<rim.length;i++) {
      let a=rim[i],b=rim[(i+1)%rim.length];
      if(dot(normal(tip,a,b),outward)<0) [a,b]=[b,a];
      scenery.triangle(tip,a,b,tip===front&&i<2?light:shade,normal(tip,a,b));
    }
  }
}

function hull(p) {
  // Stem to stem, measured from the waterline. The central run carries
  // the painted scales, the rails rise and narrow towards both carvings.
  const frames=[[-6.96,.14,.94],[-5.71,.54,.67],[-4.4,.75,.58],
    [4.4,.75,.58],[5.77,.54,.69],[6.91,.16,.92]];
  for(const side of [-1,1]) {
    const rows=frames.map(([x,w,h])=>[
      p(x,-.08,side*w*.70),p(x,h-.17,side*w*.96),p(x,h-.07,side*w),
      p(x,h,side*w),p(x,h,side*(w-.09)),p(x,.18,side*w*.70),
    ]);
    for(let i=1;i<rows.length;i++) {
      const a=rows[i-1],b=rows[i];
      [pine,red,gold,amber,'#733c29'].forEach((color,j)=>{
        if(side>0) panel(a[j],b[j],b[j+1],a[j+1],color);
        else panel(b[j],a[j],a[j+1],b[j+1],color);
      });
    }
    const [x,w,h]=side<0?frames[0]:frames.at(-1);
    panel(p(x,-.08,-side*w*.7),p(x,h,-side*w),p(x,h,side*w),p(x,-.08,side*w*.7),lacquer);

    // The broad jade and gilt facets lie on one flat stretch of planking.
    const scale=(x,t)=>p(x,-.08+.49*t,side*(.54+.195*t));
    for(let i=0;i<10;i++) {
      const x=-3.96+i*.88;
      const a=scale(x-side*.43,1),b=scale(x,.26),c=scale(x+side*.43,1);
      const d=scale(x+side*.066,1);
      scenery.triangle(a,b,d,jade,normal(a,b,d));
      scenery.triangle(b,c,d,amber,normal(b,c,d));
    }
  }
  for(let i=1;i<frames.length;i++) {
    const [x,w]=frames[i-1],[u,v]=frames[i];
    panel(p(x,.18,-w*.7),p(x,.18,w*.7),p(u,.18,v*.7),p(u,.18,-v*.7),'#432f28');
  }
}

function paddles(p,yaw) {
  // Paddles rest over the rails in matched pairs, blades clear of the water.
  for(let i=-4;i<=4;i++) {
    const x=i*1.01;
    scenery.box(p(x,.47,0),[.27,.075,1.26],'#b87140',-yaw);
    for(const side of [-1,1]) {
      const at=(t,dx=0,lift=0)=>p(x+t*.37+dx,.80-t*.24+lift,side*t);
      scenery.tube(at(.035),at(1.1),.032,.043,'#dba962',5,true);
      carve([at(.99),at(1.16,.135),at(1.57,.12),at(1.57,-.12),at(1.16,-.135)],
        at(1.32,0,.047),at(1.32,0,-.034),red,lacquer);
    }
  }

  // Small barrel drum and its wooden cradle at the bow.
  scenery.box(p(5.24,.48,0),[.72,.23,1.07],'#69342a',-yaw);
  scenery.tube(p(5.24,.59,0),p(5.24,.87,0),.39,.48,lacquer,10,false);
  scenery.tube(p(5.24,.87,0),p(5.24,1.11,0),.48,.43,red,10,false);
  scenery.tube(p(5.24,1.1,0),p(5.24,1.17,0),.46,.46,gold,10,false);
  scenery.tube(p(5.24,1.145,0),p(5.24,1.175,0),.45,.45,'#e9ca92',10);
}

function tail(p) {
  // Three swept leaves share a red lacquered socket at the stern.
  scenery.tube(p(-6.45,.48,0),p(-7.15,1.06,0),.3,.2,red,7);
  for(const side of [-1,0,1]) {
    const at=(x,y,w=0)=>p(x,y,side*(-x-6.79)*.43+w);
    const top=side?1.35:1.95;
    carve([at(-6.88,.85),at(-7.11,1.39),at(-8.09,top),at(-7.69,1.03)],
      at(-7.34,1.24,.11),at(-7.34,1.24,-.11),side?jade:gold,side?pine:amber);
  }
}

function dragon(p,yaw) {
  const bead=(x,h,z,w,r,d,tint)=>scenery.ellipsoid(p(x,h,z),[w,r,d],tint,7,3,0,-yaw);
  scenery.tube(p(6.43,.56,0),p(7.04,1.48,0),.37,.33,red,8);
  scenery.tube(p(6.62,.83,0),p(6.73,1,0),.39,.39,gold,8,false);
  bead(7.12,1.46,0,.55,.48,.48,jade);
  bead(7.62,1.42,0,.54,.22,.38,red);
  bead(7.68,1.07,0,.46,.11,.32,lacquer);
  bead(7.96,1.51,0,.26,.24,.36,jade);
  for(const side of [-1,1]) {
    const at=(x,h,w)=>p(x,h,w*side);
    const eye=(x,h,w,r,color)=>bead(x,h,w*side,r,r,r*.66,color);
    eye(7.32,1.58,.387,.163,ivory);
    eye(7.378,1.574,.464,.089,ink);
    eye(8.095,1.58,.222,.059,ink);
    scenery.tube(at(7.86,1.35,.21),at(7.88,1.15,.21),.08,.013,ivory,5,false);
    scenery.tube(at(7.05,1.8,.25),at(6.79,2.06,.35),.124,.088,amber,6,false);
    scenery.tube(at(6.8,2.05,.35),at(6.44,2.23,.4),.091,.012,gold,6,false);
    scenery.tube(at(6.8,2.05,.35),at(6.83,2.32,.38),.069,.012,gold,5,false);
    carve([at(7.56,1.66,.33),at(7.31,1.82,.35),at(6.94,1.89,.41),at(7.18,1.72,.47)],
      at(7.29,1.76,.52),at(7.29,1.76,.25),gold,amber);
    carve([at(7.19,1.49,.39),at(6.4,1.86,.49),at(6.76,1.33,.54),at(7.11,1.2,.33)],
      at(6.95,1.44,.6),at(6.95,1.44,.2),red,lacquer);
    carve([at(7.17,1.36,.36),at(6.49,1.19,.46),at(6.91,1.06,.37)],
      at(6.93,1.21,.56),at(6.93,1.21,.19),gold,amber);
  }
}

/** @param {import('./layout.js').CampusLayout} layout */
export function gdutRegatta(layout) {
  // A festival carving moored inside the bend on the library walk.
  // The hull and all projecting blades remain inside the existing lake.
  const [x,z]=layout.survey.nodes.book;
  const yaw=1.43,c=Math.cos(yaw),s=Math.sin(yaw);
  const p=(along,height,across)=>[x+1.6+c*along-s*across,WATER_Y+height,z-15.75+s*along+c*across];
  hull(p);
  paddles(p,yaw);
  tail(p);
  dragon(p,yaw);
}
