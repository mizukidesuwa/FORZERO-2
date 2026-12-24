// @ts-check
'use strict';
const {check}=require('./skin-surfaces.cjs');
/** @type {Readonly<Record<string,string[]>>} */
const options=Object.freeze({
  kind:['human','chibi','animal','plush','robot','alien','custom'],
  species:['fox','cat','bear','panda','red-panda','rabbit','dog','mouse','tiger','wolf','frog','owl','penguin','jelly'],
  hair:['none','crop','bob','braid','twins','pony','spikes'],
  ears:['none','round','point','long','fold-left','fold-right'],
  tail:['none','puff','rings','long','plume'],
  outfit:['jersey','jacket','cape','raincoat','sailor','overalls','armor','none'],
  gear:['none','bag','helmet','visor','scarf','pack','headphones'],
  limbs:['full','arms','legs','none'],
  face:['eyes','anime','visor','blank'],
  badge:['none','star','heart','cross','diamond'],
  build:['regular','slim','broad'],
});
/** Expand a short, optional recipe into ordinary editable parts. The game
 * never needs the recipe again and never inserts missing limbs on reload.
 * @param {Record<string,any>} base */
function makeBase(base) {
  check(base&&typeof base==='object'&&!Array.isArray(base),'base object required');
  for(const [key,val] of Object.entries(base)){
    check(Object.hasOwn(options,key)&&options[key].includes(val),'unknown base.'+key);
  }
  const kind=base.kind??'human',species=base.species??'fox',animal=kind==='animal'||kind==='plush';
  const bot=kind==='robot',alien=kind==='alien',toy=kind==='chibi'||kind==='plush';
  const panda=species==='red-panda',rabbit=species==='rabbit',dark=species==='panda'||species==='penguin';
  const fur=panda?'#b84924':dark?'#263044':species==='frog'?'#69ae61':rabbit?'#7bd4bc':'#da863b';
  const palette={coat:bot?'#dae2ee':alien?'#7165ce':'#278983',ink:'#182239',skin:animal?fur:bot?'#424d62':'#ecad82',
    sole:'#f6edd9',trim:'#ffc04c',hair:'#3b2830',rose:'#ed837a',ice:'#64e6ee',eye:'#17132a',shade:'#753f34'};
  /** @type {any[]} */ const parts=[];
  /** @type {(id:string,primitive:string,material:string,anchor:string,data?:object)=>void} */
  const add=(id,primitive,material,anchor,data={})=>parts.push({id,primitive,material,anchor,...data});
  /** @type {(id:string,m:string,center:number[],size:number[],anchor?:string,sides?:number)=>void} */
  const ball=(id,m,center,size,anchor='head',sides=10)=>add(id,'ellipsoid',m,anchor,{center,size,sides});
  /** @type {(id:string,m:string,center:number[],size:number[],anchor?:string,roll?:number,yaw?:number)=>void} */
  const box=(id,m,center,size,anchor='body',roll=0,yaw=0)=>add(id,'bevel-box',m,anchor,{center,size,roll,yaw});
  /** @type {(id:string,m:string,from:number[],to:number[],radius:number,radius2:number,anchor:string)=>void} */
  const tube=(id,m,from,to,radius,radius2,anchor)=>add(id,'tube',m,anchor,{from,to,radius,radius2});
  /** @type {(id:string,m:string,path:number[][],anchor?:string,bands?:string[],motion?:number)=>void} */
  const sweep=(id,m,path,anchor='head',bands=[],motion=0)=>add(id,'sweep',m,anchor,{path,sides:8,...(bands.length?{bands}:{}),...(motion?{motion:{pivot:path[0].slice(0,3),axis:'z',amount:motion}}:{})});
  /** @type {(id:string,m:string,sections:number[][],anchor?:string,bands?:string[])=>void} */
  const loft=(id,m,sections,anchor='body',bands=[])=>add(id,'loft',m,anchor,{sections:sections.map(([x,y,...rest])=>[x,y,0,...rest]),sides:10,...(bands.length?{bands}:{})});
  const outfit=base.outfit??(bot?'armor':alien?'none':kind==='plush'?'overalls':'jersey');
  const limbs=base.limbs??(alien?'none':'full');
  const hair=base.hair??(animal||bot||alien?'none':'crop');
  const ears=base.ears??(!animal||['penguin','frog','owl'].includes(species)?'none':rabbit?'long':['bear','panda','mouse'].includes(species)?'round':'point');
  const tail=base.tail??(panda?'rings':rabbit?'puff':animal&&['cat','fox','dog','wolf','tiger'].includes(species)?'long':'none');
  const face=base.face??(bot?'visor':'eyes');
  const h=toy?.209:animal?.174:bot?.14:.139,w=toy?.227:animal?.195:bot?.154:.125;
  const x=.055,y=toy?1.554:1.574,depth=w*.94;
  if(kind!=='custom'){
    if(alien) {
      loft('body','coat',[[-.19,1.005,.094,.105],[-.097,1.31,.137,.154],[.01,1.405,.288,.308],[.015,1.45,.302,.322],[.035,1.61,.225,.251],[.046,1.682,.084,.088]],'body',['coat','ink','ice','coat','coat']);
      for(let i=0;i<8;i++){
        const a=i*Math.PI/4,dx=.205*Math.cos(a),z=.237*Math.sin(a);
        sweep('tendril_'+i,i%2?'ice':'trim',[[dx,1.43,z,.028],[dx-.092,1.16,z*1.27,.024],[dx-.135,1.03,z*1.32,.015],[dx-.17,.87-.045*(i%3),z*1.17,.005]],'back',[],.075);
      }
    } else {
      const width=(outfit==='jacket'?.235:toy?.205:.185)*(base.build==='broad'?1.12:base.build==='slim'?.89:1);
      loft('body',outfit==='none'?'skin':'coat',[[-.219,.948,.115,.142],[-.19,1.024,.141,width*.93],[-.173,1.057,.148,width],[-.075,1.25,.153,width*.92,-.038],[-.005,1.355,.137,width,-.04],[.024,1.405,.095,.105,-.014]],'body',['ink','trim',outfit==='none'?'skin':'coat',outfit==='none'?'skin':'coat','coat']);
      tube('neck','skin',[-.005,1.36,0],[.043,1.52,0],.072,.06,'neck');
      if(bot) box('head','coat',[x,y,0],[.288,.271,.309],'head');
      else ball('head','skin',[x,y,0],[depth,h,w],'head',16);
    }
    if(face==='visor') {
      box('visor','ink',[.199,y,0],[.047,.095,.282],'head');
      box('optic','trim',[.226,y,0],[.014,.036,.188],'head');
    }
    for(const [name,s] of /** @type {const} */ ([['left',-1],['right',1]])) {
      const a=name+'_',px=alien?.266:x+depth*.902,py=alien?1.5:y;
      if(animal){
        if(species==='tiger')for(let i=0;i<3;i++)sweep(a+'stripe_'+i,'ink',[[.026,1.694-i*.031,s*(.125+i*.017),.016],[.086,1.672-i*.031,s*(.153+i*.013),.004]]);
        if(species==='owl'||species==='penguin')ball(a+'mask','sole',[x+depth*.772,y,s*w*.383],[.026,.073,.064]);
        const folded=ears==='fold-'+name;
        if(ears!=='none') {
          const long=rabbit||ears==='long', z=s*w*.7, ey=y+h*.62;
          const len=long?.282:ears==='round'?.131:.154;
          const tip=[x+(folded?.075:-.01),ey+(folded?.052:len),z+s*(folded?.131:.037)];
          if(ears==='round')ball(a+'ear','skin',[x,ey+.039,z],[.067,.087,.088]);
          else sweep(a+'ear','skin',[[x,ey,z,.072,.058],[x-.009,ey+len*.49,z+s*.039,.06,.048],[...tip,long?.038:.009]],'head',['skin',panda?'sole':'skin']);
          ball(a+'inner',panda?'shade':'rose',[x+.044,ey+len*.39,z+s*.037],[.016,folded?.03:len*.36,.036],'head',8);
        }
        if(!rabbit)ball(a+'cheek','sole',[x+depth*.685,y-h*.27,s*w*.502],[.047,.052,.062]);
        if(panda||dark)ball(a+'brow','sole',[px-.005,y+.056,s*w*.39],[.021,.019,.047],'head',8);
      }
      if(face==='eyes'||face==='anime'){
        const z=s*w*.385,big=face==='anime';
        ball(a+'eye','eye',[px+.004,py+.002,z],[.016,big?.037:.023,big?.024:.017],'head',8);
        ball(a+'glint','sole',[px+.019,py+.011,z-.004],[.004,.006,.006],'head',6);
        if(big||toy)ball(a+'blush','rose',[px-.01,py-.034,z*1.32],[.01,.009,.023],'head',6);
      }
      if(hair!=='none') {
        sweep(a+'fringe','hair',[[.07,y+h*.87,0,.045],[.129,y+h*.69,s*w*.63,.058],[.131,y+.016,s*w*.89,.026]],'head');
        if(hair==='bob')ball(a+'lock','hair',[.018,y-.018,s*w*.94],[.087,.165,.042]);
        if(hair==='twins'||(s<0&&hair==='braid')||(s>0&&hair==='pony')){
          const z=hair==='twins'?s*.147:hair==='braid'?-.084:0;
          sweep(a+'locks','hair',[[-.048,1.642,z,.047],[-.145,1.633,z*1.4,.067],[-.222,1.543,z*1.58,.062],[-.256,1.385,z*1.72,.041],[-.301,1.23,z*1.81,.016]],'head',['trim','hair','hair','hair'],.082);
        }
      }
      if(outfit==='armor')box(a+'armor',s>0?'trim':'coat',[-.036,1.35,s*.201],[.194,.148,.131],name+'Hand',-.2);
      if(outfit==='overalls'){
        sweep(a+'strap','trim',[[-.319,1.101,-s*.128,.022],[-.248,1.25,0,.023],[-.153,1.363,s*.113,.022],[.012,1.406,s*.114,.023],[.076,1.218,s*.106,.024]],'body');
        ball(a+'stud','trim',[.08,1.209,s*.104],[.014,.023,.02],'body',6);
      }
      if(base.gear==='headphones')ball(a+'phone','trim',[x,y,s*w],[.074,.076,.042]);
    }
    if(animal&&['owl','penguin'].includes(species))add('beak','cone','trim','head',{from:[x+depth*.8,y-.026,0],to:[x+depth+.054,y-.052,0],radius:.037,sides:6});
    if(animal&&!rabbit&&!['owl','penguin','frog'].includes(species)){
      ball('snout','sole',[x+depth,y-.044,0],[.053,.044,.067]);
      ball('nose','eye',[x+depth+.045,y-.022,0],[.017,.017,.032],'head',8);
    }
    if(hair!=='none'){
      ball('hair','hair',[x-.029,y+h*.473,0],[depth*1.08,h*.706,w*1.08],'head',14);
      if(hair==='spikes') for(let i=-2;i<=2;i++)sweep('spike_'+(i+2),'hair',[[x,y+.095,i*.043,.045],[x-.064,y+.207-Math.abs(i)*.019,i*.06,.004]]);
    }
    if(outfit==='cape'||outfit==='raincoat'){
      loft('cape','coat',[[-.108,1.126,.251,.294,-.058],[-.126,1.162,.249,.289,-.049],[-.036,1.32,.208,.239,-.051],[.014,1.421,.116,.123]],'back',['trim','coat','coat']);
      sweep('lapel','sole',[[.132,1.393,-.055,.014],[.162,1.254,.035,.014],[.135,1.108,.075,.012]],'body');
    }
    if(outfit==='sailor'||base.gear==='scarf'){
      loft('collar','sole',[[-.029,1.299,.19,.218,-.071],[.011,1.414,.129,.147,-.044]],'body');
      box('bow','rose',[.161,1.269,0],[.044,.07,.144],'body',-.17);
    }
    if(base.badge&&base.badge!=='none'){
      const mask={star:['00100','01110','11111','01110','01010'],heart:['01010','11111','11111','01110','00100'],cross:['00100','00100','11111','00100','00100'],diamond:['00100','01110','11011','01110','00100']};
      const pixels=mask[/** @type {keyof typeof mask} */ (base.badge)].map(row=>[...row].map(v=>v==='1'?'trim':'ink'));
      const front=outfit==='raincoat'||outfit==='cape'?.075:0;
      add('badge','decal','ink','back',{corners:[[-.219-front,1.306,-.063],[-.219-front,1.306,.063],[-.294-front,1.189,.063],[-.294-front,1.189,-.063]],pixels,bend:[-.009,0,0]});
    }
    if(base.gear==='bag'||base.gear==='pack'){
      box('backpack','trim',[-.301,1.157,-.069],[.128,.199,.262],'back',-.275);
      sweep('sling','ink',[[-.331,1.208,-.162,.024],[-.229,1.304,.021,.019],[-.117,1.374,.127,.018],[.033,1.374,.132,.019],[.087,1.267,.075,.018],[-.054,1.074,-.095,.02]],'body');
    }
    if(base.gear==='helmet')ball('helmet','trim',[x-.017,y+h*.61,0],[depth*1.14,h*.694,w*1.18],'head',14);
    if(base.gear==='visor'&&face!=='visor')box('glasses','ink',[x+depth,y+.012,0],[.045,.068,w*1.8],'head');
    if(tail==='puff')ball('puff','sole',[-.371,1.055,0],[.097,.104,.104],'back');
    else if(tail!=='none')sweep('tail','skin',[[-.237,1.03,0,.067],[-.385,1.011,.07,.081],[-.493,1.047,.129,.09],[-.536,1.138,.196,.092],[-.493,1.247,.26,.086],[-.438,1.306,.315,.069],[-.385,1.326,.365,.032]],'back',tail==='rings'?['shade','skin']:['skin','skin','skin','skin','sole'],.072);
  }
  for(const [name,s] of /** @type {const} */ ([['left',-1],['right',1]])){
    const a=name+'_',elbow=[.16,1.22,s*.2],palm=[.41,1.055,s*.23],knee=[.05,.76,s*.135];
    if(limbs==='full'||limbs==='arms'){
      tube(a+'sleeve','coat',[-.06,1.37,s*.13],elbow,.078,.049,name+'Hand');
      tube(a+'forearm',animal||bot?'ink':outfit==='jacket'?'coat':'skin',elbow,palm,.05,.032,name+'Hand');
      box(a+'hand','ink',palm,[.075,.062,.073],name+'Hand');
    }
    if(limbs==='full'||limbs==='legs'){
      tube(a+'upper_leg','ink',[-.21,1.01,s*.1],knee,.092,.056,name+'Foot');
      tube(a+'lower_leg','ink',knee,[-.09,.56,s*.142],.056,.037,name+'Foot');
      box(a+'shoe','sole',[-.07,.525,s*.142],[.194,.079,.101],name+'Foot');
    }
  }
  return {parts,palette};
}
module.exports={makeBase,options};
