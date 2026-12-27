// Qingyun Lake, western cove. Everything above the lake, including the
// mooring posts, lies inside the existing water polygon. No site registration.
import { TAU, UP, WATER_Y, rgb, tint } from '../../core/math.js';
import { faceNormal, localFrame, localModel } from '../assets/local-model.js';
import { nightGlass } from '../night-glass.js';

function flowerBoat(scenery) {
  const {p,box}=localModel({x:-75.5,z:62.68,y:WATER_Y,yaw:-.54},{scenery});
  const wood='#76372b', red='#b93922', rail='#9a4931', bronze='#e0a047';
  const dark='#432c2d', jade='#25645d', tile='#337772', cream='#ecd8aa';
  function panel(a,b,c,d,color,flip=false) {
    if(flip) [a,b,c,d]=[d,c,b,a];
    scenery.quad(a,b,c,d,color,faceNormal(a,b,c));
  }
  function pole(a,b,r,color) {
    scenery.tube(p(...a),p(...b),r,r,color,5,false);
  }

  // Carved timber hull. Run two painted strakes and a brass rubbing rail
  // continuously up the sheer of the bow and around the square transom.
  const cuts=[[-5.9,1.04,1.2],[-4.8,1.52,.93],[-2.64,1.66,.84],
    [2.39,1.66,.84],[4.34,1.33,.99],[5.75,.69,1.31],[6.58,.095,1.65]];
  const section=([u,r,h],s)=>[p(.88*u,-.29,.65*r*s),p(.962*u,h*.49,.91*r*s),
    p(.986*u,h-.18,r*s),p(u,h-.093,r*s),p(u,h,(r+.041)*s)];
  for(let i=1;i<cuts.length;i++) {
    for(const s of [-1,1]) {
      const a=section(cuts[i-1],s),b=section(cuts[i],s);
      for(const [j,color] of [dark,wood,jade,bronze].entries())
        panel(a[j],b[j],b[j+1],a[j+1],color,s<0);
    }
    const a=cuts[i-1],b=cuts[i];
    const top=([u,r,h],s)=>p(u,h,(r+.041)*s);
    panel(top(a,1),top(b,1),top(b,-1),top(a,-1),'#bb8152');
  }
  for(const s of [-1,1]) {
    const end=s<0?cuts[0]:cuts.at(-1),a=section(end,1),b=section(end,-1);
    for(let j=0;j<4;j++)panel(a[j],b[j],b[j+1],a[j+1],j===3?bronze:wood,s<0);
  }
  box([-.5,.952,0],[8.18,.23,2.9],rail);
  box([-.5,1.085,0],[8.32,.085,2.99],cream);
  box([-.5,3.14,0],[8.55,.14,2.94],dark);
  for(const s of [-1,1]) {
    for(let i=0;i<5;i++) {
      const u=-4.42+i*1.96,v=s*1.32;
      box([u,2.112,v],[.163,2.016,.166],red);
      box([u,1.216,v],[.218,.19,.214],bronze);
      box([u,2.982,v],[.376,.18,.232],rail);
      box([u,3.1,v],[.48,.102,.26],bronze);
      if(i===4)continue;
      box([u+.98,1.47,v],[1.8,.66,.085],wood);
      box([u+.98,1.47,v],[1.59,.47,.108],jade);
      box([u+.98,1.813,v],[1.91,.088,.175],bronze);
      // A gold lotus relief on the outward face of the balustrade.
      const scroll=(du,h)=>p(u+.98+s*du,h,s*1.385);
      for(const dir of [-1,1]) {
        const low=scroll(0,1.296),tip=scroll(dir*.526,1.594),edge=scroll(dir*.11,1.501);
        const petal=dir>0?[low,tip,edge]:[low,edge,tip];
        scenery.triangle(...petal,cream,faceNormal(...petal));
      }
      panel(scroll(-.102,1.471),scroll(0,1.319),scroll(.102,1.471),scroll(0,1.64),bronze);
      if (i===0 || i===3) {
        nightGlass(scenery,.22,()=>box([u+.98,2.365,s*1.27],[1.9,1.06,.064],'#334448'));
        for(let j=1;j<5;j++) {
          const x=u+.084+j*.358;
          panel(p(x-.029,1.827,s*1.307),p(x+.029,1.827,s*1.307),
                p(x+.029,2.91,s*1.307),p(x-.029,2.91,s*1.307),red,s<0);
        }
        box([u+.98,2.6,s*1.33],[1.94,.055,.075],bronze);
      } else {
        box([u+.98,1.46,s*1.046],[1.89,.093,.5],cream);
      }
      box([u+.98,2.95,v],[1.94,.234,.11],jade);
    }
    // Two ribbed lanterns hang below each eave, clear of the open bays.
    for(const u of [-4.48,3.48]) {
      const v=s*1.68;
      box([u,3.146,s*1.55],[.112,.075,.47],rail);
      pole([u,2.83,v],[u,3.171,v],.024,dark);
      nightGlass(scenery,.8,()=>scenery.ellipsoid(p(u,2.65,v),[.262,.324,.261],'#f64924',8,4));
      for(const y of [2.355,2.945])box([u,y,v],[.233,.064,.233],bronze);
      pole([u,2.11,v],[u,2.36,v],.044,red);
      for(const a of [0,1.57,3.14,4.71]) {
        const dx=.264*Math.cos(a),dz=.264*Math.sin(a);
        const edge=[u+dx,2.65,v+dz],b=[u+dx*.54,2.355,v+dz*.54];
        pole(b,edge,.013,red);
        pole(edge,[b[0],2.945,b[2]],.013,red);
      }
    }
  }
  // Swept eaves. Side and end slopes share their hip points, including
  // the short kicked-up tips at the four corners.
  const roof=(side,f,t)=>{
    const end=Math.pow(Math.abs(f),6);
    return p(-.5+f*(3.12+t*1.78),4.26-1.19*t+.191*t*t+end*(.15+.27*t*t),
      side*t*1.99);
  };
  const columns=[-1,-.89,-.69,-.34,0,.34,.69,.89,1];
  const rows=[0,.36,.74,1];
  for(const s of [-1,1]) {
    for(let i=1;i<columns.length;i++) {
      const l=columns[i-1],r=columns[i];
      for(let j=1;j<rows.length;j++) {
        const h=rows[j-1], k=rows[j];
        panel(roof(s,l,h),roof(s,l,k),roof(s,r,k),roof(s,r,h),j===3?tile:jade,s<0);
      }
      const lower=([x,y,z])=>[x,y-.147,z];
      const a=roof(s,l,1),b=roof(s,r,1);
      panel(lower(a),lower(b),b,a,rail,s<0);
      scenery.tube(a,b,.043,.043,bronze,5,false);
      if(s>0) scenery.tube(roof(s,l,0),roof(s,r,0),.092,.092,bronze,6,false);
    }
    for(const side of [-1,1]) {
      const apex=roof(side,s,0);
      const centre=t=>p(-.5+s*(3.12+1.78*t),apex[1]-1.14*t+.12*t*t,0);
      const a=rows[1], mid=centre(a), b=roof(side,s,a);
      const tri=side*s>0?[apex,b,mid]:[apex,mid,b];
      scenery.triangle(...tri,jade,faceNormal(...tri));
      for(let j=1;j<rows.length;j++) {
        const h=rows[j-1],k=rows[j];
        const top=roof(side,s,h),bottom=roof(side,s,k);
        scenery.tube(top,bottom,.069,.069,bronze,5,false);
        if(j>1)panel(top,bottom,centre(k),centre(h),jade,side*s<0);
      }
      scenery.tube(centre(1),roof(side,s,1),.074,.074,rail,6,false);
    }
  }
  // Tie both ends to timber piles. The stern sweep passes down through
  // the waterline on the far side of the mooring.
  for(const s of [-1,1]) {
    const u=s*5.1,v=-1.98;
    scenery.tube(p(u,-.3,v),p(u,1.55,v),.131,.11,dark,6);
    scenery.tube(p(u,1.23,v),p(u,1.39,v),.14,.14,cream,6);
    pole([u,1.32,v],[s*4.7,.93,-.98],.047,bronze);
  }
  pole([-4.4,1.72,.36],[-7.61,.26,.84],.05,wood);
  scenery.tube(p(-7.31,.39,.793),p(-8.24,-.215,.91),.125,.156,wood,5);
}

// Wavy discs tilted to reveal their lighter edges. Pads near the surface
// are flat, emergent leaves stand on bent stalks behind them.
function pad(mesh,x,z,r,h,a,i) {
  const y=WATER_Y+h, tilt=h>.11 ? .29 : .025;
  const hub=mesh.vertex([x,y,z],UP,rgb(i%2?'#48734a':'#346453'));
  const rim=['#67a04b','#59a368','#569249','#70a751'][i%4];
  for(let j=0;j<8;j++) {
    const t=j*TAU/8,w=r*(1+.08*Math.cos(3*t+a));
    const u=w*Math.cos(t+a),v=w*Math.sin(t+a);
    mesh.vertex([x+u,y+w*(.093+.048*Math.sin(3*t)+tilt*Math.cos(t)),z+v],
      UP,tint(rim,j%2 ? .9 : 1.03));
  }
  for(let j=0;j<8;j++) mesh.indices.push(hub,hub+1+(j+1)%8,hub+1+j);
  if(h>.11)mesh.tube([x+r*.26,WATER_Y-.06,z], [x,y,z],.021,.014,'#59834d',4,false);
}

function blossom(mesh,x,z,a,open) {
  const h=WATER_Y+.56+.13*Math.cos(a*3.4);
  const centre=[x,h,z];
  mesh.tube([x-.12,WATER_Y-.08,z-.056],centre,.017,.013,'#63944c',4,false);
  const petal=(t,d,y)=>[x+Math.cos(t)*d,h+y,z+Math.sin(t)*d];
  // A ring of folded petals around a raised yellow seedpod. Both faces
  // matter from the low water side and from the high camera on the road.
  for(let j=0;j<7;j++) {
    const t=j*TAU/7+a,r=open ? .287 : .153;
    const tip=petal(t,r,.18+.063*Math.cos(3*j+a)+(open?0:.096));
    const left=petal(t-.71,r*.73,.105),right=petal(t+.71,r*.73,.105);
    const front=j%3?'#ffcfca':'#fff1e1', back=j%2?'#ef7390':'#e695a8';
    for(const [b,c] of [[right,tip],[tip,left]]) {
      mesh.triangle(centre,b,c,front,faceNormal(centre,b,c));
      mesh.triangle(centre,c,b,back,faceNormal(centre,c,b));
    }
  }
  mesh.tube(centre,[x,h+.142,z],.012,.076,'#f2b645',4);
}

function lotusBeds(scenery,bank) {
  // First half of the lake approach. Close drifts alternate with patches
  // of open water where the boat can cast its reflection.
  for(const [at,depth,n] of [[41,2.1,12],[49,3.35,14],[53,2.27,10],
    [66,3.01,16],[71,2.04,13],[78,3.37,16],[84,2.31,13],
    [100,2.02,12],[105,3.89,15],[119,2.51,14],[123,3.79,12]]) {
    for(let i=0;i<n;i++) {
      const a=at+i*2.4,r=Math.sqrt((i+.5)/n);
      const [x,,z]=bank(at+2.79*r*Math.cos(a),depth+1.07*r*Math.sin(a));
      const height=i%4 ? .045+.024*Math.sin(a) : .33+.11*Math.cos(2*a);
      pad(scenery,x,z,.42+.094*Math.cos(3*a),height,a,i);
      if(i%7===2)blossom(scenery,x+.13,z-.09,a,i%3!==0);
    }
  }
}

// Globe amaranth along the lawn. Break the drifts into individual
// sprays with staggered heads, leaving open grass behind the benches.
function amaranth(mesh) {
  const colours=['#d3427a','#f37ca1','#b24478','#d25086','#f59dbd'];
  function head(x,y,z,r,c) {
    const top=mesh.vertex([x,y+r,z],UP,rgb(c));
    const base=mesh.vertex([x,y-r,z],[0,-1,0],tint(c,.64));
    for(let i=0;i<4;i++) {
      const a=i*TAU/4+y, dx=Math.cos(a),dz=Math.sin(a);
      mesh.vertex([x+dx*r,y,z+dz*r],[dx,0,dz],tint(c,i%2 ? .93 : 1.1));
    }
    for(let i=0;i<4;i++) {
      const l=top+i+2,r=top+2+(i+1)%4;
      mesh.indices.push(top,r,l,base,l,r);
    }
  }
  function spray(x,z,phase,c) {
    const y=.193+.063*Math.sin(3.26*phase), b=[x,-.208,z];
    for(let j=0;j<6;j++) {
      const a=phase+TAU*j/6,r=(j%3 ? .76 : .32)+.085*Math.sin(2*a);
      const at=(u,h,v)=>[x+u*Math.cos(a)-v*Math.sin(a),h,z+u*Math.sin(a)+v*Math.cos(a)];
      const tip=at(r,j%3 ? .103+.088*Math.cos(a) : y,0);
      const l=at(r*.55,.038,-.23),q=at(r*.53,.006,.23);
      const leaf=j%2?'#6d953d':'#488243';
      mesh.triangle(b,q,l,leaf,faceNormal(b,q,l));
      mesh.triangle(q,tip,l,j%2?'#91ac40':'#6b9b51',faceNormal(q,tip,l));
      if(j%3===0) {
        // Keep a silhouette under the flower when a leaf turns edge-on.
        mesh.tube(b,tip,.022,.016,'#558340',3,false);
        head(tip[0],y+.038,tip[2],j ? .106 : .128,c);
      }
    }
  }
  // Curve short groups around open pockets. A loose outer ring avoids
  // a picket line when seen across the lawn from the rider's height.
  for(const [x,z,yaw,n] of [[-41,-6,.49,10],[-59,5,.63,13],[-73,14,.34,8],
    [-53,-21,-.56,12],[-82,-26,-.43,10],[-104,-9,.58,11]]) {
    const {p}=localFrame({x,z,yaw});
    for(let i=0;i<n;i++) {
      const t=i%3-1, a=i*2.4+x, r=1.23*Math.sqrt((i+.5)/n);
      const [u,,v]=p(2.14*t+r*Math.sin(a),0,t*t+.72*Math.sin(x+2*t)+1.12*r*Math.cos(a));
      spray(u,v,a,colours[(i+Math.floor(i/3))%colours.length]);
    }
  }
}

export function lakeApproach({scenery,bank}) {
  flowerBoat(scenery);
  lotusBeds(scenery,bank);
  amaranth(scenery);
}
