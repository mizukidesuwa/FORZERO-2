// Short, staggered patches of sulphur cosmos at the edge of the grove.
// Leave the open lawn and the sightline through the bend uninterrupted.
import { TAU, UP, normalize, rgb } from '../../core/math.js';

const amber=['#b84c25','#e67525','#fab952'];
const gold=['#cc6a20','#efac38','#ffdb77'];
const cream=['#cc903e','#eac171','#ffe6a4'];
// Plan coordinates, spread and bloom colour. Tuck the taller clumps
// against the existing azaleas, fading out into smaller, detached ones.
const clumps=[
  [-20.85,-20.24,.49,gold],
  [-21.93,-19.73,.70,amber],
  [-22.82,-20.04,.83,amber],
  [-22.53,-19.16,.51,gold],
  [-23.61,-20.78,.62,amber],
  [-23.84,-19.85,.73,gold],
  [-24.62,-20.26,.50,amber],
  [-25.21,-19.35,.39,amber],

  [-28.47,-6.48,.48,cream],
  [-29.39,-7.26,.71,gold],
  [-29.73,-8.08,.54,cream],
  [-30.52,-7.87,.79,cream],
  [-31.35,-8.29,.58,gold],
  [-32.85,-7.27,.47,cream],
];

// Lift a loose spray of flowers over the leaves. The lower facets converge
// at the root of the spray, and the folded top catches the direct light.
function spray(mesh,point,yaw,u,v,h,r,a,paint) {
  const centre=mesh.vertex(point(u,h+.045,v),UP,rgb(paint[1]));
  const root=mesh.vertex(point(u*.87,-.03,v*.87),[0,-1,0],rgb('#446c35'));
  const sides=5;
  for(let j=0;j<sides;j++) {
    const angle=a+j*TAU/sides, c=Math.cos(angle),s=Math.sin(angle);
    const radius=r*(.86+.17*Math.sin(a+j*2.31));
    const y=h+.077*Math.sin(angle*2.34)+.042*Math.cos(angle);
    const color=paint[Math.cos(2*a+j*1.77)>.15?2:0];
    mesh.vertex(point(u+radius*c,y,v+radius*s),normalize([Math.cos(angle+yaw),.51,Math.sin(angle+yaw)]),rgb(color));
    const left=centre+2+j,right=centre+2+(j+1)%sides;
    mesh.indices.push(centre,right,left,root,left,right);
  }
}

// Split a few of the nearer sprays into separate ray florets. Seat the
// petals on a narrow taper of dark leaves around the central disk.
function flower(mesh,point,yaw,u,v,h,r,a,paint) {
  const centre=mesh.vertex(point(u,h+.022,v),UP,rgb('#b9561c'));
  const root=mesh.vertex(point(u*.77,-.04,v*.77),[0,-1,0],rgb('#356443'));
  for(let j=0;j<6;j++) {
    const angle=a+j*TAU/6;
    const q=angle+yaw;
    mesh.vertex(point(u+.29*r*Math.cos(angle),h,v+.29*r*Math.sin(angle)),
      normalize([Math.cos(q),.53,Math.sin(q)]),rgb('#c66f21'));
    const radius=r*(.91+.13*Math.sin(a+2.3*j));
    for(const b of [angle+.13,angle+.88]) {
      const y=h+.023+.034*Math.sin(b-a*.45);
      mesh.vertex(point(u+radius*Math.cos(b),y,v+radius*Math.sin(b)),
        UP,rgb(paint[j%2?1:2]));
    }
    const p=centre+2+j*3,next=centre+2+(j+1)%6*3;
    mesh.indices.push(root,p,next, centre,next,p, p,next,p+1, p+1,next,p+2);
  }
}

// Small, pointed green leaves break up the skirt. Each blossom has a
// separate axis and the outer sprays sit lower than the middle of a clump.
function tuft(mesh,groundAt,x,z,angle,size,phase,paint) {
  const c=Math.cos(angle),s=Math.sin(angle);
  const point=(u,h,v)=>{
    const px=x+(c*u-s*v)*size, pz=z+(s*u+c*v)*size;
    return [px,groundAt(px,pz)+h,pz];
  };
  const height=.34+.065*Math.sin(phase);
  const top=mesh.vertex(point(0,height*.77,0),UP,rgb('#6f9a3b'));
  const root=mesh.vertex(point(0,-.075,0),[0,-1,0],rgb('#325b35'));
  for(let i=0;i<10;i++) {
    const a=TAU*i/10, b=a+angle, l=Math.cos(a), w=.80*Math.sin(a);
    const crest=Math.sin(phase+i*2.48), radius=(i%2?.66:1.02)+.12*crest;
    const h=i%2?-.067:height*(.70+.33*crest);
    mesh.vertex(point(l*radius,h,w*radius),normalize([Math.cos(b),.44,Math.sin(b)]),
      rgb(i%2?'#315d37':'#658c36'));
    const left=top+2+i,right=top+2+(i+1)%10;
    mesh.indices.push(top,right,left,root,left,right);
  }
  spray(mesh,point,angle,.06,-.08,height,.40,phase,paint);
  for(let j=0;j<3;j++) {
    const a=phase+j*TAU/3;
    const h=height*(.85+.24*Math.sin(a*3.6));
    const r=.31+.07*Math.cos(a*2.76);
    const u=.46*Math.cos(a),v=.39*Math.sin(a);
    if(j===0)
      flower(mesh,point,angle,u,v,h+.066,.29,a,paint);
    else
      spray(mesh,point,angle,u,v,h,r,a,j===2?gold:paint);
  }
}

export function gateMeadow({groundAt,clear},mesh) {
  for(const [x,z,size,paint] of clumps) {
    if(!clear(x,z,size*1.12)) continue;
    tuft(mesh,groundAt,x,z,x+z,size,x*2.4-z,paint);
  }
}
