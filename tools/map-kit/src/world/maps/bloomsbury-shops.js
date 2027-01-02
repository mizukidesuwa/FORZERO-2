// @ts-check
import { signSource } from '../../core/sign-source.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitCantedBay, emitFrontageCourse, emitSteppedGable, faceNormal } from '../assets/index.js';
import { masonry, plate } from '../geometry.js';

/** @typedef {import('./bloomsbury-facades.js').Wall} Wall */

/** @param {string} name @param {string} paint @param {string} ink @param {string} accent */
function shop(name,paint,ink,accent) {
  const title=signSource(576,80,(ctx,w,h)=>{
    ctx.fillStyle=paint;ctx.fillRect(0,0,w,h);
    ctx.fillStyle=ink;ctx.textAlign='center';
    ctx.font=name==='Waterpebbles'?'bold 65px Georgia, serif':'bold 65px Arial';
    ctx.fillText(name,w/2,62,w-48);
    ctx.fillStyle=accent;
    for(const x of [16,w-16]) {
      ctx.fillRect(x-5,27,10,26);ctx.fillRect(x-10,35,20,10);
    }
  });
  return {name,paint,accent,title};
}

const books=shop('Waterpebbles','#173c40','#fff2d4','#d3a064');
const market=shop('Laodl','#184885','#ffdf67','#f38845');
const food=shop('S&M','#18342c','#fff9e9','#a4cc97');
const express=shop('Lesgo','#e8e2d6','#953838','#405985');
// Bernard Street: describe the food, not the operator. OSM nodes 4960301222,
// 4842270130, 4960301223 and 874823425. The convenience store at the east
// end of the north parade (60661040) uses the existing London identity.
const wraps=shop('BURRITOS','#aa5134','#f7e8ca','#ecae65');
const pizza=shop('PIZZA','#91382b','#fff3d5','#ffca87');
const sushi=shop('SUSHI','#315349','#fff9dc','#bed57d');
const cafe=shop('COFFEE','#693332','#f8eed9','#cda47e');
// The silhouettes follow the three surveyed shopfronts. The tea counter
// is part of the game, independent of the real businesses on Cosmo Place.
const joinery=shop('','#414e46','#fff0cc','#a8986c');
const china=shop('CUPS & TEA','#184661','#fff4d4','#d5a057');
const tavern=shop('PUBLIC HOUSE','#632e37','#fff1cf','#cfaa69');
const teacup=signSource(224,256,(ctx,w,h)=>{
  ctx.fillStyle=china.paint;ctx.fillRect(0,0,w,h);
  ctx.strokeStyle=china.accent;ctx.lineWidth=6;
  ctx.strokeRect(9,9,w-18,h-18);
  ctx.fillStyle='#fff3cf';ctx.strokeStyle=ctx.fillStyle;
  ctx.lineWidth=10;
  ctx.beginPath();ctx.arc(164,98,22,0,2*Math.PI);ctx.stroke();
  ctx.beginPath();ctx.arc(106,76,60,0,Math.PI);ctx.fill();
  ctx.fillRect(39,142,141,7);
  ctx.fillStyle=china.accent;
  for(const x of [82,104,126])ctx.fillRect(x,35,6,25);
  ctx.font='bold 66px Georgia, serif';ctx.textAlign='center';
  ctx.fillText('TEA',w/2,220,170);
});

// Select surveyed street walls explicitly, even on mixed-use university blocks.
// FSA entries 1267287 (145 Tottenham Court Rd) and 1942061 (15–17)
// project to (-305.55,-24.19) and (106.83,751.67) in the London extract.
// https://ratings.food.gov.uk/business/1267287
// https://www.marksandspencer.com/stores/tottenham-court-road-5617
const premises=new Map([
  [90261098,books],[750589882,market],[135119002,food],[108251964,express],
  [804410340,wraps],[804410341,pizza],[804410342,sushi],
  [800170195,joinery],[800170196,china],[800170197,tavern],
]);

/** @param {number} id @param {Wall} face */
export function tenant(id,{width,x,z,normal,street}) {
  const business=premises.get(id);
  if(street==='Cosmo Place' && normal[2]>.8 &&
     (business===joinery || business===china || business===tavern))return business;
  if(business===books && (width>48 || Math.abs(x-44.55)<.1 || Math.abs(x-88.75)<.1))return books;
  if((business===wraps || business===pizza || business===sushi) && normal[2]<-.85 && width>5)return business;
  if(business===market && width>59 && x<-300)return market;
  if(business===food && width>54)return food;
  if(business===express && (z<39 || x<-725 && width>18))return express;
  return null;
}

// Timber double front with small panes, transoms and a closed door.
// https://historicengland.org.uk/listing/the-list/list-entry/1245252
/** @param {Wall} face @param {number} floor @param {number} top @param {ReturnType<typeof shop>} brand */
function cosmoFront(face,floor,top,brand) {
  const {point,panel,width,yaw}=face;
  const {paint,accent,title}=brand;
  const center=width/2, head=top-.78, sill=floor+.54;
  panel(floor,top,paint);
  for(const [y,h,d] of [[head,.09,.19],[top-.12,.08,.22]]) {
    masonry.box(point(center,y,d/2),[width,h,d],accent,yaw);
  }
  if(brand!==joinery)plate(title,point(center,head+.35,.055),Math.min(4.58,width-.4),.62,yaw);
  panel(floor,head-.06,paint,center-.62,center+.62,.12);
  panel(floor+.89,head-.19,'#35444b',center-.47,center+.47,.14);
  panel(head-.57,head-.5,accent,center-.47,center+.47,.16);
  masonry.box(point(center+.4,floor+.98,.192),[.055,.32,.07],accent,yaw);
  for(const [left,right] of [[.16,center-.72],[center+.72,width-.16]]) {
    masonry.box(point((left+right)/2,sill,.09),[right-left+.1,.09,.18],accent,yaw);
    emitFrontageCourse({face,left,right,base:sill,top:head-.1,bays:1,floors:1,
      family:finish.shop,color:paint,offset:.06},{masonry});
    const pitch=(right-left)/4;
    for(let i=1;i<4;i++) {
      const u=left+i*pitch;
      panel(sill,head-.1,paint,u-.022,u+.022,.115);
    }
    for(let j=1;j<=2;j++) {
      const y=sill+(head-.1-sill)*j/3;
      panel(y-.025,y+.025,paint,left,right,.12);
      if(brand!==china)continue;
      panel(y-.04,y+.015,accent,left,right,.13);
      for(let i=0;i<4;i++) {
        const u=left+(i+.5)*pitch;
        const color=(i+j)%2?'#e0edf0':'#eab682';
        panel(y+.016,y+.14,color,u-.083,u+.083,.09);
        panel(y+.098,y+.12,paint,u-.083,u+.083,.105);
        panel(y+.055,y+.114,color,u+.083,u+.124,.09);
      }
    }
  }
  if(brand!==china)return;
  // Suspend the double-sided sign above both approaches. No pavement posts.
  const u=width-.14, y=floor+2.88;
  masonry.box(point(u,y+.59,.61),[.068,.07,1.22],paint,yaw);
  for(const d of [.32,1.01])masonry.box(point(u,y+.54,d),[.04,.13,.04],accent,yaw);
  masonry.box(point(u,y,.665),[.098,1.02,.90],accent,yaw);
  for(const s of [-1,1])plate(teacup,point(u+s*.055,y,.665),.87,.99,yaw+s*Math.PI/2);
}

/** @param {Wall} face @param {number} left @param {number} pitch @param {number} floor @param {number} index */
export function shelving({panel},left,pitch,floor,index) {
  const spines=['#b56847','#e5cc96','#788c7a','#b49b87','#997480','#56798e','#cb9150'];
  for(let j=0;j<2;j++){
    const base=floor+.51+j*.53;
    panel(base-.064,base,'#b28a5c',left+.1,left+pitch-.1,.10);
    const n=7+(index+j)%3;
    for(let i=0;i<n;i++){
      const l=left+.2+i*(pitch-.4)/n;
      const k=i+index*4+j*3;
      panel(base,base+.27+(k*5%7)*.029,spines[k%7],l,l+(pitch-.4)/n-.037,.08);
    }
  }
}

/** Splayed shop entrance. Keep the step and the closed doors inside the street wall.
 * @param {Wall} face @param {number} u @param {number} pitch @param {number} floor @param {number} head
 * @param {{paint:string,accent:string}} [finishPaint] */
export function bookEntrance(face,u,pitch,floor,head,finishPaint=books) {
  const {point,panel,yaw}=face;
  const {paint,accent}=finishPaint, back=-.58, transom=floor+2.08;
  const a=point(u-1.29,floor), b=point(u-.99,floor,back);
  const c=point(u+.99,floor,back), d=point(u+1.29,floor);
  masonry.quad(a,d,c,b,'#bfae90');
  for(const [l,r] of [[a,b],[c,d]]) {
    const top=[r[0],head,r[2]];
    masonry.quad(l,r,top,[l[0],head,l[2]],'#435b58',faceNormal(l,r,top));
  }
  masonry.quad(point(u-1.29,head),point(u-.99,head,back),
    point(u+.99,head,back),point(u+1.29,head),'#302e28',[0,-1,0]);
  panel(floor,head,paint,u-pitch/2,u-1.29);
  panel(floor,head,paint,u+1.29,u+pitch/2);
  // The full-height interior shows only above the leaves, through the transom.
  emitFrontageCourse({face,left:u-.99,right:u+.99,base:floor,top:head,bays:1,floors:1,
    family:finish.shop,color:paint,offset:back},{masonry});
  panel(floor,transom,paint,u-.99,u+.99,back+.023);
  for(const side of [-1,1]) {
    const mid=u+side*.49;
    panel(floor+.54,transom-.09,'#455963',mid-.38,mid+.38,back+.05);
    panel(floor+.06,floor+.17,accent,mid-.41,mid+.41,back+.05);
    masonry.box(point(u+side*.17,floor+1.09,back+.11),[.055,.64,.09],'#efc981',yaw);
    masonry.box(point(u+side*1.34,(floor+head)/2,.067),[.15,head-floor,.17],accent,yaw);
  }
  masonry.box(point(u,head-.079,.374),[pitch-.14,.15,.77],paint,yaw);
  masonry.box(point(u,head-.035,.77),[pitch-.14,.058,.052],accent,yaw);
}

/** Draw a continuous trim, then alternate glazed bays and recessed door pairs.
 * @param {Wall} face @param {number} floor @param {number} top @param {ReturnType<typeof shop>} brand
 * @param {number} [bays] */
export function storefront(face,floor,top,brand,bays) {
  if(brand===joinery || brand===china || brand===tavern)return cosmoFront(face,floor,top,brand);
  const {point,panel,width,yaw}=face;
  // Maple House has three mapped entrances. The shop occupies the north end
  // around entrance 7018032818. Leave the academic frontage to its south.
  const length=brand===market?19.6:width;
  const n=bays??Math.max(3,Math.round(length/3.15)), pitch=length/n;
  const door=brand===books && width>20?n-2:Math.floor(n/2);
  const head=top-.95;
  const {paint,title,accent}=brand;
  if(length<width)emitFrontageCourse({face,left:length,right:width,base:floor,top,bays:12,
    floors:1,family:finish.steel,color:'#807265',offset:0},{masonry});
  panel(brand===books?head:floor,top,paint,0,length);
  masonry.box(point(length/2,head,.13),[length,.086,.27],accent,yaw);
  masonry.box(point(length/2,top-.04,.11),[length,.08,.23],paint,yaw);
  for(let i=0;i<n;i++) {
    const u=(i+.5)*pitch,left=i*pitch,right=left+pitch;
    const entry=i===door || (brand===food && Math.abs(i-door)===6);
    if(brand===books && entry) bookEntrance(face,u,pitch,floor,head);
    else if(entry) {
      for(const s of [-1,1]) {
        const c=u+s*pitch*.237;
        panel(floor,head-.12,'#809394',c-pitch*.227,c+pitch*.227,.036);
        panel(floor+.1,head-.19,'#253944',c-pitch*.202,c+pitch*.202,.058);
        panel(floor+.96,floor+1.04,accent,c-pitch*.202,c+pitch*.202,.084);
        masonry.box(point(u+s*.13,floor+1.06,.107),[.046,.67,.096],'#cfbd9d',yaw);
      }
    } else if(brand===books) {
      // Just the display beside the door uses the day/night shop interior.
      // Leave a few panes as plain reflected glass between the bookcases.
      if(i===door-1)emitFrontageCourse({face,left,right,base:floor,top:head,bays:1,floors:1,
        family:finish.shop,color:paint,offset:0},{masonry});
      else {
        panel(floor,head,paint,left,right);
        panel(floor+.4,head-.14,i%3?'#354f57':'#415e64',left+.13,right-.13,.036);
        panel(head-.61,head-.53,paint,left+.13,right-.13,.063);
      }
      if(i%3!==1)shelving(face,left,pitch,floor,i);
      masonry.box(point(u,floor+.38,.075),[pitch-.12,.086,.19],accent,yaw);
    } else {
      panel(floor+.1,head-.12,i%3?'#354f57':'#415e64',left+.1,right-.1,.04);
      panel(floor+.12,floor+.64,paint,left+.1,right-.1,.077);
      if(i%3===0) {
        panel(floor+.81,head-.32,accent,u-.56,u+.56,.083);
        panel(floor+.92,head-.42,paint,u-.48,u+.48,.109);
      }
    }
    if(i>0)masonry.box(point(left,(floor+head)/2,.096),[.14,head-floor,.22],paint,yaw);
  }
  const signAt=length>30?(door+.5)*pitch:length/2;
  /** @param {number} u */
  function nameboard(u){
    const w=Math.min(length-.14,5.72);
    if(brand===books)masonry.box(point(u,head+.472,.247),[w+.087,.82,.123],paint,yaw);
    plate(title,point(u,head+.472,brand===books?.331:.086),w,.79,yaw);
  }
  nameboard(signAt);
  if(length>30)nameboard(5.4);
  if(brand===books && width>20) {
    // Project over the pavement, keeping the Gower Street corner readable.
    masonry.box(point(width-.88,head+.24,.96),[.108,.52,1.94],paint,yaw);
    for(const s of [-1,1])plate(title,point(width-.88+s*.077,head+.24,.97),1.89,.4,yaw+s*Math.PI/2);
  }
  if(brand===pizza || brand===sushi || brand===wraps || brand===cafe){
    // Short folded awnings over the shop glass. No supports on the walk.
    const drop=.29, reach=1.04;
    const normal=[face.normal[0]*.27,.963,face.normal[2]*.27];
    for(let i=0;i<13;i++){
      const left=.09+(length-.18)*i/13,right=.09+(length-.18)*(i+1)/13;
      const color=i%2?paint:accent;
      masonry.quad(point(left,head,.18),point(left,head-drop,reach),
        point(right,head-drop,reach),point(right,head,.18),color,normal);
      panel(head-drop-.095,head-drop,color,left,right,reach);
    }
  }
}

/** @param {Wall} face @param {number} floor @param {number} top */
export function bernardParade(face,floor,top) {
  const {point,panel,width}=face;
  panel(floor,top,'#a29381');
  /** @type {Array<[number,number,typeof cafe]>} */
  const units=[[8.7,22.7,cafe],[28.2,width-.35,express]];
  for(const [a,b,brand] of units){
    storefront({...face,width:b-a,
      point:(u,y,v=0)=>point(u+a,y,v),
      panel:(y,h,color,left=0,right=b-a,v=0)=>panel(y,h,color,a+left,a+right,v),
    },floor,top,brand);
  }
  for(const [left,right] of [[0,8.7],[22.7,28.2]])emitFrontageCourse({face,left,right,base:floor,top,
    bays:Math.round((right-left)/2),floors:1,family:finish.steel,color:'#99775d',offset:.052},{masonry});
}

// Eight bays, three-bay returns, oriels and tiled octagonal corner roofs.
// https://historicengland.org.uk/listing/the-list/list-entry/1379009
/** @param {Wall} face @param {number} low @param {number} roof */
export function bookElevation(face,low,roof) {
  const {point,panel,width,yaw}=face;
  const brick='#9f4937',sandstone='#e3bc89',clay='#ba674a';
  const front=width>40, bays=front?8:3, pitch=width/bays, first=3.84;
  const sill=roof-3.85;
  panel(low,.14,'#554c42');
  // One window per bay on the returns, two along the longer elevation.
  // Place the stone piers between units, clear of the doors.
  storefront(face,.14,first,books,front?2*bays:bays);
  emitFrontageCourse({face,left:0,right:width,base:first,top:sill,bays:bays*3,
    floors:2,family:finish.roundHead,color:brick,offset:0},{masonry});
  panel(sill,roof,brick);
  for(const y of [first,(first+sill)/2,sill]){
    masonry.box(point(width/2,y,.09),[width,.21,.34],sandstone,yaw);
    masonry.box(point(width/2,y+.21,.055),[width,.19,.22],clay,yaw);
  }
  for(let i=0;i<bays;i++){
    const mid=pitch*(i+.5), [x,,z]=point(mid,0,.095);
    if(front && i>0 && i<bays-1)for(const y of [first+.19,(first+sill)/2+.19]){
      const h=(sill-first)/2-.16;
      emitCantedBay({x,y,z,yaw,width:pitch*.43,height:h,projection:.63,frame:sandstone,
        glass:'#3b4e57',apron:clay},{masonry});
      for(const s of [-1,1])masonry.box(point(mid+s*.29,y+.53*h,.78),[.063,h*.72,.09],sandstone,yaw);
    }
    emitSteppedGable({x,y:roof-.08,z,yaw,width:pitch*.93,height:3.23,wall:brick,trim:clay},{masonry});
    emitFrontageCourse({face,left:mid-.33*pitch,right:mid+.33*pitch,base:sill+.24,top:roof-.29,
      bays:3,floors:1,family:finish.roundHead,color:clay,offset:.065},{masonry});
    masonry.tube(point(mid,roof+3.07,.03),point(mid,roof+3.68,.03),.17,.065,sandstone,6,true);
    if(i===0)continue;
    const u=i*pitch;
    masonry.box(point(u,first/2,.124),[.23,first,.26],sandstone,yaw);
    masonry.box(point(u,(first+roof)/2,.17),[.26,roof-first,.38],clay,yaw);
    for(const y of [first+.15,sill,roof-.35])masonry.box(point(u,y,.22),[.45,.38,.48],sandstone,yaw);
    if(front && i%2){
      masonry.box(point(u,roof+1.42,-4),[1.2,2.86,.87],brick,yaw);
      masonry.box(point(u,roof+2.84,-4),[1.38,.18,1.03],sandstone,yaw);
    }
  }
  if(front)for(const [x,z] of [[40.68,175.53],[84.75,146.61]]){
    const tube=(/** @type {number} */ y,/** @type {number} */ h,/** @type {number} */ r,
      /** @type {number} */ end,/** @type {string} */ color)=>masonry.tube([x,y,z],[x,h,z],r,end,color,8,true);
    tube(.03,first,1.3,1.3,books.paint);
    tube(first,roof+.8,1.45,1.45,clay);
    for(const y of [first,first+.31,(first+sill)/2,sill,roof+.64])tube(y,y+.18,1.55,1.55,sandstone);
    tube(roof+.82,roof+4.88,1.7,.13,'#5a544e');
    tube(roof+4.87,roof+5.51,.13,.05,sandstone);
  }
}
