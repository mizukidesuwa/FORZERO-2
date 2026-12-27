// @ts-check
import { signSource } from '../../core/sign-source.js';
import { engineering, entranceFixtures } from '../../data/bloomsbury.js';
import { localModel } from '../assets/index.js';
import { addLampSite, masonry, namedSign, plate, scenery } from '../geometry.js';

// The building runs west from the closed glass doors. Coordinates are in
// metres relative to the main entrance, including the two open street gates.
const {p,box}=localModel(engineering,{scenery:masonry});
const iron='#252c32',shadow='#192029',frame='#9da7a8',stone='#ddaa78',glass='#3c5965';
const {yaw,roof}=engineering;

// UCL's entrance photo shows the two lines on a black projecting sign,
// facing traffic along Malet Place, with an orange strip across the base.
// https://www.ucl.ac.uk/engineering/sites/engineering/files/events/engineering-entrance.jpg
const fascia=signSource(960,320,(ctx,w,h)=>{
  ctx.fillStyle='#14171c';ctx.fillRect(0,0,w,h);
  ctx.fillStyle='#f7f5ef';ctx.font='500 88px Arial';ctx.fillText('UCL Engineering',42,127);
  ctx.font='42px Arial';ctx.fillText('Main Entrance',44,210);
  ctx.fillStyle='#ef531d';ctx.fillRect(0,277,w,h-277);
  ctx.font='900 69px Arial';ctx.fillText('UCL',771,281);
});

// A closed leaf with the frosted geometric band on the outside of the glass.
const film=signSource(384,172,(ctx,w,h)=>{
  ctx.fillStyle='#38505a';ctx.fillRect(0,0,w,h);
  for(let i=0;i<4;i++){
    const x=i*96;
    ctx.fillStyle=i===1?'#da632f':'#c1ccca';
    ctx.beginPath();ctx.moveTo(x,0);ctx.lineTo(x+96,0);ctx.lineTo(x+48,80);ctx.fill();
    ctx.fillStyle=i%2?'#9aaead':'#dce1db';
    ctx.beginPath();ctx.moveTo(x,h);ctx.lineTo(x+96,h);ctx.lineTo(x+48,h-80);ctx.fill();
  }
});

function doors(){
  box([.044,1.86,0],[.126,3.72,6.95],shadow);
  box([.114,3.08,0],[.08,1.04,6.44],'#293f4b');
  for(let i=0;i<6;i++){
    const v=(i-2.5)*1.05;
    box([.133,1.27,v],[.115,2.47,1.038],frame);
    box([.191,1.3,v],[.024,2.25,.919],i%2?'#304955':'#364f59');
    box([.135,3.05,v-.525],[.065,.98,.052],iron);
    plate(film,p(.211,1.28,v),.919,.412,yaw+Math.PI/2);
    const handle=v+(i%2?-.391:.391);
    box([.253,1.12,handle],[.056,.64,.036],'#dbdfdd');
    box([.19,.125,v],[.034,.14,.928],'#768388');
  }
  for(const v of [-3.31,3.31]){
    box([.117,1.84,v],[.26,3.68,.24],iron);
    box([.257,1.22,v],[.064,.27,.14],shadow);
  }
  // The slim metal canopy and both faces of its suspended blade sign.
  box([1.235,3.8,0],[2.47,.145,7.16],iron);
  for(let i=0;i<12;i++)
    box([1.23,3.716,(i-5.5)*.579],[2.34,.025,.564],i%2?'#bbc0bb':'#c9c9bd');
  box([1.247,3.296,0],[2.36,.79,.09],shadow);
  for(const side of [-1,1]){
    plate(fascia,p(1.247,3.296,side*.056),2.36,.79,yaw+(side<0?Math.PI:0));
    box([1.2,3.685,side*2.39],[.87,.028,.136],'#fff4d3');
    addLampSite(p(1.2,3.56,side*2.39));
  }
}

function exterior(){
  // Honey-coloured panels around the Malet Place entrance. The rear face
  // abuts Roberts. All four walls extend down to the ground.
  box([-15.945,(roof-.3)/2,1.02],[31.82,roof+.3,15.68],stone);
  box([-15.94,roof,1.02],[31.96,.24,15.86],iron);
  for(let i=1;i<56;i++){
    const y=i*.295;
    box([-.021,y,1.02],[.028,.019,15.68],'#aa764c');
  }
  for(let storey=0;storey<4;storey++){
    const base=storey*4.15;
    box([.035,base+.036,1],[.15,.15,15.68],iron);
    for(const v of [-5.45,5.44]){
      box([.005,base+2.1,v],[.102,4.02,1.86],iron);
      box([.066,base+2.08,v],[.028,3.79,1.64],glass);
    }
    if(storey>0){
      box([.02,base+2.1,0],[.12,4.07,6.67],iron);
      for(let i=-2;i<=2;i++){
        box([.085,base+2.08,i*1.313],[.04,3.92,1.246],i%2?'#546d77':'#69828a');
      }
    }
  }
  // Torrington Place has floor-to-ceiling glass behind terracotta fins.
  // https://commons.wikimedia.org/wiki/File:UCL_Engineering_and_Torrington_Place.jpg
  box([-15.94,8.35,8.926],[31.8,16.58,.154],iron);
  box([-15.94,.23,9.032],[31.8,.46,.18],stone);
  for(let i=0;i<20;i++){
    const u=-31.04+1.59*i;
    for(let j=0;j<4;j++){
      const base=j*4.15;
      box([u,base+(j?2.08:2.27),9.021],[1.515,j?4.01:3.56,.046],
        ['#39515c','#52717d','#486773','#60818b'][(i+2*j)%4]);
      box([u,base+3.45,9.05],[1.59,.068,.073],iron);
    }
  }
  for(let i=0;i<=10;i++){
    const x=-31.72+i*3.158;
    box([x,10.28,9.34],[.108,12.58,.12],iron);
    for(const y of [4.12,8.3,12.46,16.41])box([x,y,9.165],[.103,.123,.464],iron);
  }
  for(let i=0;i<40;i++){
    const y=4.13+i*.312;
    const wood=i%4===0?'#b66d44':i%4===1?'#d58e5b':'#c47e51';
    box([-15.952,y,9.46],[32.56,.119,.177],wood);
    for(const x of [-32.16,.262])box([x,y,8.245],[.151,.119,2.36],wood);
  }
  box([-15.95,4.01,9.29],[32.56,.117,.56],iron);
  // Read from Torrington Place before turning through the gates.
  box([-3.28,3.27,9.16],[5.76,1.18,.21],shadow);
  plate(namedSign('UCL Engineering','MALET PLACE   >',shadow,'#fff5df'),p(-3.28,3.27,9.29),5.65,1.10,yaw);
  box([-3.28,2.69,9.28],[5.76,.086,.071],'#ef531d');
  // Downlights on the street fascia, separate from the recessed door canopy.
  for(const u of [-5.06,-1.50]){
    box([u,3.91,9.5],[1.15,.10,.37],iron);
    box([u,3.854,9.55],[1.04,.03,.21],'#fff1cb');
    addLampSite(p(u,3.76,9.64));
  }
  doors();
}

function streetGate(){
  const brass='#bf954b';
  for(const [u,v,w,d,h] of entranceFixtures){
    if(w===d){
      box([u,h/2,v],[w,h,d],iron);
      for(const y of [.23,2.66,2.99])box([u,y,v],[.445,.126,.445],iron);
      box([u,3.315,v],[.39,.48,.39],'#ead7ad');
      for(const a of [-.196,.196])for(const b of [-.196,.196])
        box([u+a,3.316,v+b],[.041,.495,.041],iron);
      box([u,3.58,v],[.521,.08,.521],iron);
      scenery.tube(p(u,3.6,v),p(u,3.812,v),.36,.064,iron,4,true);
      scenery.tube(p(u,3.81,v),p(u,3.94,v),.058,.018,brass,8,true);
      addLampSite(p(u,3.32,v));
      continue;
    }
    const along=w>d;
    for(const y of [.2,.49,2.25,2.435])
      box([u,y,v],[w,.067,d],y===2.25?brass:iron);
    const n=Math.ceil(Math.max(w,d)/.154);
    for(let i=0;i<n;i++){
      const t=(i+.5)/n-.5,x=u+(along?w*t:0),z=v+(along?0:d*t);
      box([x,1.33,z],[.041,2.48,.041],iron);
      scenery.tube(p(x,2.53,z),p(x,h,z),.065,.008,iron,4,true);
    }
  }
}

/** Exterior only. The open iron gates lead along Malet Place. */
export function buildEngineering(){
  exterior();
  streetGate();
}
