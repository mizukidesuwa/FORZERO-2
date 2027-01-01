import { TAU } from '../../../core/math.js';
import { campusGeometry as style, courtPlatform } from '../../../data/campus-survey.js';
import { emitRailFence } from '../../assets/index.js';
import { masonry, pavement, scenery } from '../../geometry.js';

function athletics(site,a) {
  const {w,depth,form}=site, {p,box,solid}=a;
  const stadium=form==='stadium', cricket=form==='cricket';
  const radius=cricket?w*.47:Math.min(w*.45,depth*.279)*(stadium ? .86:1);
  const straight=cricket?0:depth*.48-radius*(stadium?1.62:1);
  function oval(angle,rise,y) {
    return p(Math.cos(angle)*(radius+rise),y,Math.sin(angle)*(radius+rise)+(Math.sin(angle)>0?straight:-straight));
  }
  function strip(a1,a2,left,right,h1,h2,paint,mesh=pavement) {
    mesh.quad(oval(a1,left,h1),oval(a2,left,h1),oval(a2,right,h2),oval(a1,right,h2),paint);
  }
  for(let i=0;i<64;i++) {
    const a1=(i-.5)*TAU/64,a2=(i+.5)*TAU/64;
    if(cricket) {
      strip(a1,a2,-3.5,0,.054,.054,'#b49b70');
      strip(a1,a2,-3.72,-3.5,.056,.056,'#fff2d5');
    } else {
      for(let j=0;j<8;j++) {
        const offset=-j*1.22;
        strip(a1,a2,offset-1.22,offset-.095,.051,.051,j%2?'#b76552':'#b85944');
        strip(a1,a2,offset-.095,offset,.055,.055,'#ead8bd');
      }
      if (stadium) {
        const sector=i%8===0;
        for(let j=0;j<4;j++) strip(a1,a2,4+j*4,8+j*4,1+3*j,4+3*j,sector?'#aba6a1':
          ['#a24741','#d27857','#456d8a','#e7c85f'][(i>>2)%4],masonry);
        const l=oval(a1,20,0),r=oval(a2,20,0);
        const span=Math.hypot(l[0]-r[0],l[2]-r[2]),yaw=-Math.atan2(r[2]-l[2],r[0]-l[0]);
        const height=Math.abs(Math.cos(a1))>.78?16:13;
        const mid=[(l[0]+r[0])/2,height/2,(l[2]+r[2])/2];
        masonry.box(mid,[span+.23,height,3.8],i%3?'#ceb392':'#e2d5b9',yaw);
        const start=oval(a1,13,0),end=oval(a2,13,0);
        // The two straight stands run across the change in sign of sin(a).
        // Centre the collider on the same chord as the rendered wall.
        solid((start[0]+end[0])/2-site.x,(start[2]+end[2])/2-site.z,span+.24,18,height,yaw);
        if(height>13) {
          strip(a1,a2,-3,22,18,16,style.limestone,masonry);
          masonry.tube(oval(a1,21,16),oval(a1,-3,18.6),.23,.16,'#ede5d1',5);
        }
      }
    }
  }
  if(stadium) stadiumExterior(radius,straight,a);
  if(cricket) box([0,.032,0],[3,.06,21],'#c6b88a');
  else pitch(site,a);
}

// ZS3b, view from the west. Match the repeated white membrane bays, the
// glazed press box and the two scoreboards above the ends of the track.
function stadiumExterior(radius,straight,{box,p,solid}) {
  const stone='#dab895', glass='#425b66', edge=radius+22;
  for(const side of [-1,1]) {
    const at=(u,y,z)=>p(side*(radius+u),y,z);
    for(let bay=-4;bay<=4;bay++) {
      const centre=bay*9.4, curve=bay*bay*.56;
      const canopy=(r,t)=>at(r-curve,19.38-r*.079+1.75*Math.sin(t*Math.PI),centre+9.4*(t-.5));
      for(let i=0;i<6;i++) {
        const a=canopy(-6,i/6), b=canopy(-6,(i+1)/6);
        const d=canopy(22,i/6), c=canopy(22,(i+1)/6);
        masonry.quad(a,b,c,d,'#f2ede2',[0,1,0]);
        masonry.quad(d,c,b,a,'#d4cfc4',[0,-1,0]);
        masonry.tube(d,c,.1,.1,'#e1ddd0',4,false);
      }
      const post=at(20-curve,14.9,centre);
      for(const end of [0,1]) masonry.tube(post,canopy(22,end),.14,.12,style.limestone,5,false);
    }
    for(const end of [-1,1]){
      const z=end*(radius+straight+18);
      if(side===1)box([0,17,z],[20,7.8,.7],'#746c5b');
      if(side===1)box([0,17,z-end*.42],[19.4,7.2,.19],'#263336');
      box([side*7,13,z],[.56,4,.56],stone);
    }
    const x=-edge;
    box([x-.64,7.2,side*13.8],[2.45,13.8,4.2],stone);
    solid(x-.64,side*13.8,2.45,4.2,14);
    for(let i=0;i<20;i++)box([x-10.5+i*.48,.146+i*.29,side*10],[.54,.31,5.74],'#bca995');
    solid(x-5.78,side*10,10.1,5.74,5.8);
    box([x-1,3.35,side*3.44],[2,6.7,6.9],glass);
    solid(x-1,side*3.44,2,6.9,6.7);
  }
  box([-edge-1.45,10.33,0],[4.21,7.86,33],stone);
  for(let i=-6;i<=6;i++)box([-edge-3.62,11.12,i*2.11],[.21,3.33,1.82],glass);
  box([-edge-3.82,7.64,0],[.3,.3,34.4],style.limestone);
}

function pitch(site,{box}) {
  const w=Math.min(site.w*.65,65),d=Math.min(site.depth*.58,101);
  const chalk='#f3e5bd';
  for(let i=0;i<10;i++) box([0,.023,(i-4.5)*d/10],[w,.049,d/10],i%2?'#729850':'#629056');
  for(const s of [-1,1]) {
    box([s*w/2,.056,0],[.19,.015,d],chalk);
    box([0,.056,s*d/2],[w,.015,.19],chalk);
    for(const j of [-1,1]) box([3.6*j,1.2,s*d/2],[.11,2.4,.12],chalk);
    box([0,2.41,s*d/2],[7.31,.13,.13],chalk);
  }
  box([0,.056,0],[w,.015,.22],chalk);
}

// Court dimensions are local metres. The same transform places the markings,
// supports and collision footprints, including on rotated parcels.
const chalk='#f7efd9', steel='#266260', clay='#b35d4a', green='#478677';
function courtFrame(a,x,z,rotate) {
  const coord=(u,v)=>rotate?[x+v,z-u]:[x+u,z+v];
  const turn=rotate?TAU/4:0;
  function point(u,h,v) {
    const [px,pz]=coord(u,v);
    return a.p(px,h,pz);
  }
  function part(u,y,v,w,h,d,color,solid=false) {
    const [px,pz]=coord(u,v);
    a.box([px,y,pz],[w,h,d],color,turn);
    if(solid)a.solid(px,pz,w,d,y+h/2,turn);
  }
  // One upward-facing quad per stripe, with no hidden sides or undersides.
  function paint(u,v,w,d,color=chalk,y=.069) {
    const l=u-w/2,r=u+w/2,t=v-d/2,b=v+d/2;
    masonry.quad(point(l,y,t),point(l,y,b),point(r,y,b),point(r,y,t),color);
  }
  function outline(w,d) {
    for(const s of [-1,1]) {
      paint(s*w/2,0,.095,d);
      paint(0,s*d/2,w,.095);
    }
  }
  function arc(v,r,start,end,n) {
    const at=(t,width)=>point(Math.cos(t)*width,.069,v+Math.sin(t)*width);
    for(let i=0;i<n;i++) {
      const t=start+(end-start)*i/n,next=start+(end-start)*(i+1)/n;
      masonry.quad(at(t,r-.05),at(next,r-.05),at(next,r+.05),at(t,r+.05),chalk);
    }
  }
  return {point,part,paint,outline,arc};
}

function basketball({point,part,paint,outline,arc}) {
  paint(0,0,15,28,green,.053);
  outline(15,28);
  paint(0,0,15,.095);
  arc(0,1.8,0,TAU,20);
  for(const s of [-1,1]) {
    paint(0,s*11.1,4.9,5.8,clay,.06);
    for(const side of [-1,1]) {
      paint(side*2.45,s*11.1,.095,5.8);
      paint(side*6.6,s*12.55,.095,2.9);
    }
    paint(0,s*8.2,4.9,.095);
    const half=s<0?0:TAU/2;
    arc(s*8.2,1.8,half,half+TAU/2,10);
    arc(s*12.425,6.75,half+.2,half+TAU/2-.2,20);
    part(0,1.68,15.15*s,.32,3.36,.44,steel,true);
    part(0,.72,15.15*s,.39,1.44,.5,'#275458');
    masonry.tube(point(0,2.28,15.15*s),point(0,3.26,13.75*s),.11,.087,steel,4,false);
    part(0,3.27,14*s,.24,.22,2.42,steel);
    part(0,3.51,12.8*s,1.82,1.05,.12,'#c1d7d4');
    part(0,3,12.8*s,1.85,.09,.16,steel);
    for(const side of [-1,1])
      masonry.tube(point(0,3.28,14*s),point(.7*side,3.86,12.86*s),.047,.047,steel,4,false);
    part(0,3.34,12.72*s,.64,.5,.055,steel);
    part(0,3.34,12.68*s,.52,.38,.04,chalk);
    const rim=i=>point(.245*Math.cos(i*TAU/8),3.1,s*12.425+.245*Math.sin(i*TAU/8));
    for(let k=0;k<8;k++) {
      masonry.tube(rim(k),rim(k+1),.036,.036,'#d7532f',4,false);
      if(k%2===0)masonry.tube(rim(k),point(.14*Math.cos(k*TAU/8),2.72,
        s*12.425+.14*Math.sin(k*TAU/8)),.024,.016,chalk,3,false);
    }
  }
}

function netCourt({point,part,paint,outline},volley) {
  const d=volley?18:23.77,w=volley?9:10.97,span=w+1.8,top=volley?2.43:1.04;
  if(volley)paint(0,0,15,25,green,.05);
  paint(0,0,w,d,volley?'#ca8158':'#46799b',.053);
  outline(w,d);
  for(const s of [-1,1]) {
    if(!volley)paint(4.115*s,0,.095,d);
    paint(0,(volley?3:6.4)*s,volley?w:8.23,.095);
    part(s*span/2,top*.5,0,.14,top+.15,.14,steel);
  }
  if(!volley)paint(0,0,.095,12.8);
  // Keep the silhouette of the tape without a fine shimmering mesh.
  part(0,top,0,span,.09,.08,chalk,true);
  const left=-span/2,right=span/2;
  const [x,,z]=point(left,0,0),[u,,v]=point(right,0,0);
  for(let j=0;j<6;j++) {
    const y=top-.06-.15*j;
    masonry.quad(point(left,y,0),point(left,y-.086,0),point(right,y-.086,0),point(right,y,0),
      '#375c60',[(z-v)/span,0,(u-x)/span]);
  }
}

function courts(site,a,footprint) {
  const {p}=a, {w,depth}=site;
  const {pitchX,pitchZ,u:x,v:z,rx,rz}=courtPlatform(site);
  const {sport,across,rows,rotate=false}=site.play;
  courtFrame(a,x,z,false).paint(0,0,rx*2,rz*2,sport==='tennis'?green:clay,.046);
  for(let i=0;i<across;i++) for(let j=0;j<rows;j++) {
    const u=(i+.5-across/2)*pitchX,v=(j+.5-rows/2)*pitchZ;
    const frame=courtFrame(a,x+(rotate?v:u),z+(rotate?-u:v),rotate);
    if(sport==='tennis')netCourt(frame,false);
    else if(sport==='basketball-volleyball' && i>=across-2)netCourt(frame,true);
    else basketball(frame);
  }
  if(site.play.fenced===false)return;
  const corner=(u,v)=>{const [x,,z]=p(u,0,v);return [x,z];};
  for(const s of [-1,1]) {
    emitRailFence({from:corner(s*w/2,-depth/2),to:corner(s*w/2,depth/2),gap:6},{scenery,footprint});
    emitRailFence({from:corner(-w/2,s*depth/2),to:corner(w/2,s*depth/2),gap:6},{scenery,footprint});
  }
}

function arena({zone,w,depth},{p,wing,volume,box,solid}) {
  if(zone==='G07') {
    wing(0,0,w*.89,depth*.88,3,'#c9c6b2',{storey:5.5,shade:1.2});
    for(let k=0;k<5;k++) box([0,17+k*.6,0],[w+5-k*2,.71,depth+3-k*2],k===0?'#eee7d8':'#afc0c2');
    for(let i=0;i<7;i++) {
      const left=(i-3.5)*depth/7;
      const rim=(x,t)=>p(x,11.45+2.36*Math.sin(t*Math.PI),left+depth*t/7);
      for(let j=0;j<8;j++){
        const a=rim(w*.36,j/8),b=rim(w*.61,j/8),c=rim(w*.61,(j+1)/8),d=rim(w*.36,(j+1)/8);
        masonry.quad(a,d,c,b,'#ece9dd',[0,1,0]);
        masonry.quad(b,c,d,a,'#bbb9a9',[0,-1,0]);
        masonry.tube(b,c,.1,.1,'#ece6d7',4,false);
      }
      const z=left+depth/14;
      masonry.tube(p(w*.537,0,z),p(w*.537,11.77,z),.21,.19,'#dbd7c6',6,false);
      solid(w*.537,z,.43,.43,11.77);
      box([w*.48,11,(i-3)*depth/7],[18,.55,depth/7+1],style.limestone,0,-.16);
    }
  } else {
    const radius=Math.min(w,depth)*.45;
    masonry.tube(p(0,0,0),p(0,15,0),radius,radius+1,'#ccb394',36);
    masonry.tube(p(0,15,0),p(0,15.9,0),radius+2,radius+2,style.limestone,36);
    masonry.tube(p(0,15.9,0),p(0,19,0),radius,radius*.58,'#d8dcce',36);
    solid(0,0,radius*1.39,radius*1.39,15);
    for(let k=0;k<32;k++) {
      const t=TAU*k/32, u=Math.sin(t),v=Math.cos(t);
      box([u*radius,8,v*radius],[radius*.15,9,2],'#526875',t);
      solid(u*radius*.85,v*radius*.85,radius*.19,radius*.34,15,t);
    }
    volume(0,radius,18,7.2,6,'#ac855c');
  }
}

export function sports(site,a,footprint) {
  switch(site.form) {
    case 'arena': return arena(site,a);
    case 'courts': return courts(site,a,footprint);
    case 'ball': return pitch(site,a);
    case 'pool': {
      for(const s of [-1,1]) {
        a.box([site.w*.5*s,.06,0],[1.2,.12,site.depth],style.limestone);
        a.box([0,.06,site.depth*.5*s],[site.w,.12,1.2],style.limestone);
      }
      return;
    }
    default: return athletics(site,a);
  }
}
