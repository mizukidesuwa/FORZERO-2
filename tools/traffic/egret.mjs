// Scale is in metres. +X points from the tail towards the bill. Fold the
// neck back over the keel and let the legs trail behind the short tail.
import { Shape } from '../map-kit/src/core/shape.js';
import { cross, normalize, subtract, placement, transform } from '../map-kit/src/core/math.js';

function egret() {
  const body=new Shape();
  const white='#fff9e8', warm='#eadaba', underside='#cbd6d3', ink='#333034';
  body.ellipsoid([-.02,0,0],[.205,.074,.076],white,8,4);
  body.ellipsoid([-.18,.02,0],[.128,.033,.086],underside,6,3,.06);
  body.ellipsoid([.122,.003,0],[.087,.071,.069],warm,6,3);
  body.tube([.18,-.008,0],[.144,.087,0],.041,.029,white,6,false);
  body.tube([.143,.081,0],[.233,.086,0],.031,.036,white,6,false);
  body.ellipsoid([.251,.093,0],[.061,.042,.042],white,6,4);
  body.tube([.284,.089,0],[.436,.072,0],.021,.003,'#f0a233',5);
  for(const sign of [-1,1]) {
    body.ellipsoid([.274,.103,.035*sign],[.009,.009,.006],ink,5,3);
    body.tube([-.135,-.023,sign*.023],[-.51,-.046,sign*.028],.012,.007,ink,4,false);
    body.tube([-.506,-.046,sign*.028],[-.574,-.054,sign*.04],.011,.002,ink,4,false);
  }
  return body;
}

const wrist=.335;
function wing(sign, hand) {
  const mesh=new Shape();
  const at=(x,y,z)=>[x,y,sign*z];
  const upper='#fffaeb', lower='#cad8df', edge='#e2e7dd';
  const face=(a,b,c,paint)=>{
    const n=normalize(cross(subtract(b,a),subtract(c,a)));
    mesh.triangle(a,b,c,paint,n);
    mesh.triangle(c,b,a,lower,n.map(v=>-v));
  };
  function panel(a,b,c,d,paint) {
    if(sign>0) [a,b,c,d]=[b,a,d,c];
    face(a,b,c,paint);
    face(a,c,d,paint);
  }
  // Each section runs from the leading edge to the trailing edge over
  // a raised ridge. The two segments overlap very slightly at the wrist.
  const sections=hand ?
    [[-.014,.145,.03,-.128,.016],[.155,.116,.046,-.156,.005],[.271,.044,.019,-.14,-.017]] :
    [[-.009,.083,-.012,-.119,-.012],[.162,.102,.017,-.184,.002],[wrist+.008,.145,.03,-.128,.016]];
  const rows=sections.map(([z,lead,top,back,y])=>[
    at(lead,y,z),at(.66*lead+.34*back,top,z),at(back,y-.022,z)]);
  for(let j=1;j<rows.length;j++) for(let i=0;i<2;i++)
    panel(rows[j-1][i],rows[j][i],rows[j][i+1],rows[j-1][i+1],i?edge:upper);
  if(hand) {
    const root=rows.at(-1);
    // Offset individual primaries. Vary the tips and sweep them back.
    const reach=[.072,.105,.115,.102,.079,.056];
    const feather=t=>at(.046-.181*t,.002-.018*t,.248);
    for(let j=0;j<reach.length;j++) {
      const t=j/reach.length, next=(j+1)/reach.length;
      const x=.027-.25*t, z=.262+reach[j];
      panel(feather(t),at(x,-.042-.029*t,z),at(x-.029,-.045-.029*t,z-.006),
            feather(next),j%2?edge:upper);
    }
    panel(root[0],at(.019,-.028,.31),at(-.113,-.038,.324),root[2],edge);
  }
  return mesh;
}

function place(mesh,part,pose) {
  const base=mesh.vertices.length/11, v=part.vertices;
  for(let i=0;i<v.length;i+=11)
    mesh.vertex(transform(pose,v.slice(i,i+3)),transform(pose,v.slice(i+3,i+6),0),v.slice(i+6,i+9));
  for(const id of part.indices) mesh.indices.push(base+id);
}

// The glide is the exact resting pose of the same five pieces. One draw
// covers the whole bird between wingbeats, independent of camera distance.
export function egretModels(mesh) {
  const body=egret(), arms=[wing(-1,false),wing(1,false)], hands=[wing(-1,true),wing(1,true)];
  const shoulder=.09,tip=-.12;
  const glide=egret();
  for(const [i,side] of [-1,1].entries()) {
    const arm=placement([0,.018,side*.043],-side*shoulder);
    const pivot=transform(arm,[0,0,side*wrist]);
    place(glide,arms[i],arm);
    place(glide,hands[i],placement(pivot,-side*(shoulder+tip)));
  }
  return {wrist,shoulder,tip,body:mesh(body),arms:arms.map(mesh),hands:hands.map(mesh),glide:mesh(glide)};
}
