// @ts-check
import { arcade as c } from '../../data/whut-arcade.js';
/** @typedef {import('../../core/shape.js').Shape} Mesh */
const pearl='#d3e9e5',frame='#393b5b',black='#10152b';
/** @param {Mesh} mesh @param {number} x @param {number} y @param {number} z
 * @param {number} r @param {number} first @param {number} span @param {number} width @param {string} tint */
function arc(mesh,x,y,z,r,first,span,width,tint) {
  /** @param {number} a @param {number} radius */
  const p=(a,radius)=>[x,y+radius*Math.sin(a),z+radius*Math.cos(a)];
  const count=Math.ceil(span*9);
  for(let i=0;i<count;i++){
    const a=first+span*i/count,b=first+span*(i+1)/count;
    mesh.quad(p(a,r),p(b,r),p(b,r-width),p(a,r-width),tint,[-1,0,0]);
  }
}
/** @param {{sign:number[][]}} spec @param {{scenery:Mesh}} sinks */
export function emitDilaCorner({sign},{scenery:m}){
  // Set the play area into a tiled shop floor. All units in metres.
  for(let i=-6;i<8;i++)for(let j=-8;j<=8;j++)
    m.box([i*.66,-.038,j*.66],[.657,.076,.657],(i+j)%2?'#263351':'#212d48');
  m.box([3.18,1.85,0],[.16,3.7,11],black);
  for(const z of [-3.4,3.4])m.box([0,1.85,z],[8,3.76,.14],frame);
  m.box([0,3.59,0],[10,.18,11],black);
  for(let i=-4;i<6;i++){
    m.box([i*.8,3.458,0],[.058,.071,10],i%3?frame:c.mint);
    m.box([i*.8,1.66,-3.29],[.06,3.54,.09],i%3===0?c.pink:'#161b32');
    m.box([3.06,1.7,i*.8],[.08,3.49,.04],i%2===0?c.blue:frame);
  }
  for(const y of [.19,2.67,2.79]) {
    m.box([3.04,y,0],[.04,.042,10],y<2?c.pink:c.mint);
    m.box([0,y,-3.19],[8,.042,.04],y<2?c.pink:c.gold);
  }
  for(const z of [-2.41,-1.36,1.84,2.87]){
    const tint=z<0?c.pink:c.blue;
    m.beveledBox([1.87,.98,z],[.79,1.96,.85],frame,.08);
    m.box([1.451,1.33,z],[.062,.738,.71],black);
    m.box([1.392,1.92,z],[.24,.23,.963],tint);
    m.box([1.354,.88,z],[.37,.113,.91],black);
    for(const s of [-1,1]){
      m.box([1.448,1.32,z+s*.38],[.078,.85,.035],tint);
      m.box([1.23,.96,z+s*.19],[.078,.078,.09],c.gold);
      m.box([1.45,.42,z+s*.33],[.14,.8,.025],pearl);
    }
    arc(m,1.404,1.335,z,.253,.4,5.6,.037,tint);
    arc(m,1.403,1.335,z,.141,2.3,4.6,.039,c.blue);
    m.tube([.99,.03,z],[.99,.585,z],.094,.06,frame,10);
    m.tube([.99,.48,z],[.99,.598,z],.212,.212,tint,14);
    m.tube([.99,.018,z],[.99,.064,z],.23,.19,black,14);
  }
  const tau=Math.PI*2;
  for(const side of [-1,1]){
    const z=side*c.offset,y=c.center,tint=side>0?c.mint:c.pink;
    m.beveledBox([.46,.036,z],[1.72,.072,1.25],black,.1);
    m.box([-.336,.076,z],[.025,.01,1.2],tint);
    for(const s of [-1,1]){
      m.box([.196,.076,z+.61*s],[1.09,.01,.018],tint);
      m.ellipsoid([.065+s*.075,.071,z+.195*s],[.22,.006,.117],'#080d1d',16,4);
    }
    m.beveledBox([.968,.385,z],[.69,.65,1.06],pearl,.14);
    m.beveledBox([.881,.369,z],[.64,.515,.84],frame,.09);
    m.beveledBox([1.045,1.205,z],[.485,1.7,1.05],pearl,.1);
    m.beveledBox([.875,.72,z],[.61,.17,1.08],black,.12);
    m.box([.56,.74,z],[.04,.017,1.026],tint);
    // Two speakers and a recessed reader with a striped access panel.
    for(const s of [-1,1]){
      m.tube([.6,.383,z+s*.257],[.548,.383,z+s*.257],.153,.142,black,28);
      arc(m,.546,.383,z+s*.257,.128,0,tau,.012,tint);
      arc(m,.544,.383,z+s*.257,.093,0,tau,.048,frame);
      for(let j=-2;j<=2;j++)m.box([.539,.383+.035*j,z+s*.257],[.01,.008,.18],black);
    }
    m.beveledBox([.527,.664,z],[.148,.138,.23],frame,.1);
    m.box([.45,.665,z],[.01,.07,.15],black);
    m.box([.442,.681,z],[.01,.015,.125],c.mint);
    for(let i=0;i<4;i++)m.box([.556,.32+i*.034,z],[.012,.012,.087],black);

    // Circular display, eight individually recessed keys and a translucent rim.
    m.tube([1.06,y,z],[.69,y,z],.602,.577,pearl,64);
    m.tube([.695,y,z],[.65,y,z],.562,.541,black,64);
    arc(m,.644,y,z,.545,0,tau,.022,tint);
    arc(m,.646,y,z,.51,0,tau,.18,pearl);
    arc(m,.643,y,z,.352,0,tau,.024,frame);
    arc(m,.64,y,z,.326,0,tau,.004,c.blue);
    for(const [i,[py,pz]] of c.pads.entries()){
      const angle=Math.atan2(py-y,pz);
      arc(m,.636,y,z,.505,angle-.38,.76,.155,frame);
      arc(m,c.face,y,z,.496,angle-.352,.704,.138,'#eef6fc');
      arc(m,c.face-.003,y,z,.486,angle-.323,.646,.038,i%2?tint:c.gold);
      arc(m,c.face-.004,y,z,.383,angle-.27,.54,.009,'#9aabcb');
      m.box([.606,py,z+pz],[.01,.017,.017],frame);
    }
    m.beveledBox([.839,2.05,z],[.32,.31,1.186],pearl,.16);
    m.beveledBox([.68,2.05,z],[.062,.25,1.12],frame,.12);
    m.box([.632,2.178,z],[.019,.015,1.05],tint);
    for(const [sy,dz,w] of sign)m.box([.64,sy+.035,z+dz],[.016,.0076,w],dz<.111?pearl:c.gold);
    for(const s of [-1,1])m.tube([.86,1.81,z+s*.34],[.86,2.03,z+s*.34],.045,.048,frame,8);
  }
  // The waiting area sits outside both players' arm spans.
  m.beveledBox([.16,.34,-1.71],[.63,.67,.56],frame,.08);
  for(const d of [-1,1]){
    m.tube([.14,.68,-1.71+d*.115],[.14,.864,-1.71+d*.115],.053,.076,d<0?c.gold:c.pink,14);
    m.tube([.14,.864,-1.71+d*.115],[.14,.877,-1.71+d*.115],.08,.08,pearl,14);
    m.tube([.14,.877,-1.71+d*.115],[.12,.965,-1.71+d*.115],.008,.008,black,6);
  }
  m.beveledBox([-.35,.24,-1.57],[.26,.478,.369],'#375386',.21);
  m.beveledBox([-.493,.18,-1.57],[.093,.22,.312],frame,.14);
  m.box([-.54,.231,-1.57],[.014,.021,.232],c.gold);
}
/** @param {{t:number,pose:ReturnType<typeof import('../../data/whut-arcade.js').arcadePose>}} spec @param {{scenery:Mesh}} sinks */
export function emitDilaLights({t,pose},{scenery:m}){
  const y=c.center;
  for(const s of [-1,1]){
    const color=s<0?c.mint:c.pink;
    for(let i=0;i<4;i++){
      const a=t*1.15*s+i*1.57,r=.06+.245*((t*.84+i*.25)%1);
      arc(m,.632,y,0,.08+i*.056,a,.95,.009,color);
      const theta=Math.PI*(.25*i+.625)+(s<0?Math.PI:0);
      arc(m,.626,y+r*Math.sin(theta),r*Math.cos(theta),.025,0,Math.PI*2,.008,color);
      arc(m,.625,y,0,.56,a,.47,.009,i%2?color:c.gold);
    }
  }
  for(const {pad,age} of pose.hits){
    const [y,z]=c.pads[pad],k=age/.26;
    arc(m,.579,y,z,.104+k*.1,.07,6.14,.019*(1-k),pad<4?c.mint:c.gold);
    if(k<.59)m.box([.602,y,z],[.009,.109,.123],'#fffced');
    for(let j=0;j<6;j++){
      const a=j*1.047,b=.122+.106*k;
      m.box([.543,y+b*Math.cos(a),z+b*Math.sin(a)],[.012,.032*(1-k),.01],c.gold);
    }
  }
  if(t>14.08&&t<14.72&&!pose.partner)for(const angle of [-.785,.785]){
    m.tube([.588,1.292,.086*Math.sin(angle)],[.588,1.424,-.086*Math.sin(angle)],.014,.014,c.pink,5);
  }
  if(pose.phone>.22) {
    const [x,y,z]=pose.hands[1];
    m.beveledBox([x+.019,y+.065,z],[.026,.169,.087],black,.14,.45,-.38);
    m.box([x+.002,y+.065,z+.008],[.006,.143,.077],c.mint,.45,-.38);
    for(let j=0;j<3;j++)m.box([x-.015+j*.012,y+.041+j*.029,z+.014],[.009,.013,.054],black,.45,-.38);
  }
}
