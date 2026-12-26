// @ts-check
import { signSource } from '../../core/sign-source.js';
import { frontageMaterial as finish } from '../../data/map-assets.js';
import { emitFrontageCourse } from '../assets/index.js';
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

// Select surveyed street walls explicitly, even on mixed-use university blocks.
// FSA entries 1267287 (145 Tottenham Court Rd) and 1942061 (15–17)
// project to (-305.55,-24.19) and (106.83,751.67) in the London extract.
// https://ratings.food.gov.uk/business/1267287
// https://www.marksandspencer.com/stores/tottenham-court-road-5617
const premises=new Map([
  [90261098,books],[750589882,market],[135119002,food],[108251964,express],
]);

/** @param {number} id @param {Wall} face */
export function tenant(id,{width,x,z}) {
  const business=premises.get(id);
  if(business===books && (width>48 || Math.abs(x-44.55)<.1))return books;
  if(business===market && width>59 && x<-300)return market;
  if(business===food && width>54)return food;
  if(business===express && (z<39 || x<-725 && width>18))return express;
  return null;
}

/** @param {Wall} face @param {number} left @param {number} pitch @param {number} floor @param {number} index */
function shelving({panel},left,pitch,floor,index) {
  const spines=['#b56847','#e5cc96','#788c7a','#b49b87','#997480','#56798e','#cb9150'];
  for(let j=0;j<2;j++){
    const base=floor+.24+j*.53;
    panel(base-.064,base,'#b28a5c',left+.1,left+pitch-.1,.10);
    const n=7+(index+j)%3;
    for(let i=0;i<n;i++){
      const l=left+.2+i*(pitch-.4)/n;
      const k=i+index*4+j*3;
      panel(base,base+.27+(k*5%7)*.029,spines[k%7],l,l+(pitch-.4)/n-.037,.08);
    }
  }
}

/** Draw a continuous trim, then alternate glazed bays and recessed door pairs.
 * @param {Wall} face @param {number} floor @param {number} top @param {ReturnType<typeof shop>} brand */
export function storefront(face,floor,top,brand) {
  const {point,panel,width,yaw}=face;
  // Maple House has three mapped entrances. The shop occupies the north end
  // around entrance 7018032818. Leave the academic frontage to its south.
  const length=brand===market?19.6:width;
  const n=Math.max(3,Math.round(length/3.15)), pitch=length/n;
  const door=brand===books && width>20?n-2:Math.floor(n/2);
  const head=top-.95;
  const {paint,title,accent}=brand;
  if(length<width)emitFrontageCourse({face,left:length,right:width,base:floor,top,bays:12,
    floors:1,family:finish.steel,color:'#807265',offset:0},{masonry});
  panel(floor,top,paint,0,length);
  masonry.box(point(length/2,head,.13),[length,.086,.27],accent,yaw);
  masonry.box(point(length/2,top-.04,.11),[length,.08,.23],paint,yaw);
  for(let i=0;i<n;i++) {
    const u=(i+.5)*pitch,left=i*pitch,right=left+pitch;
    const entry=i===door || (brand===food && Math.abs(i-door)===6);
    if(entry) {
      for(const s of [-1,1]) {
        const c=u+s*pitch*.237;
        panel(floor,head-.12,'#809394',c-pitch*.227,c+pitch*.227,.036);
        panel(floor+.1,head-.19,'#253944',c-pitch*.202,c+pitch*.202,.058);
        panel(floor+.96,floor+1.04,accent,c-pitch*.202,c+pitch*.202,.084);
        masonry.box(point(u+s*.13,floor+1.06,.107),[.046,.67,.096],'#cfbd9d',yaw);
      }
    } else {
      panel(floor+.1,head-.12,i%3?'#354f57':'#415e64',left+.1,right-.1,.04);
      if(brand===books)shelving(face,left,pitch,floor,i);
      else {
        panel(floor+.12,floor+.64,paint,left+.1,right-.1,.077);
        if(i%3===0) {
          panel(floor+.81,head-.32,accent,u-.56,u+.56,.083);
          panel(floor+.92,head-.42,paint,u-.48,u+.48,.109);
        }
      }
    }
    if(i>0)masonry.box(point(left,(floor+head)/2,.096),[.14,head-floor,.22],paint,yaw);
  }
  const signAt=length>30?(door+.5)*pitch:length/2;
  plate(title,point(signAt,head+.472,.086),5.72,.79,yaw);
  if(length>30)plate(title,point(5.4,head+.472,.086),5.72,.79,yaw);
  if(brand===books && width>20) {
    // Project over the pavement, keeping the Gower Street corner readable.
    masonry.box(point(width-.88,head+.24,.96),[.108,.52,1.94],paint,yaw);
    for(const s of [-1,1])plate(title,point(width-.88+s*.077,head+.24,.97),1.89,.4,yaw+s*Math.PI/2);
  }
}
