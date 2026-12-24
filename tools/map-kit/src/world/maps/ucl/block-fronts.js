import { frontageMaterial as family } from '../../../data/map-assets.js';
import { emitFrontageCourse, emitCantedBay } from '../../assets/index.js';
import { facadeOf, lotBox, masonry } from '../../geometry.js';

const brick = ['#925d4e','#92765e','#aa7157','#806451','#a48162'];
const stone = ['#c9beae','#b3ab9a','#c3b39d','#d1c6b4'];
const shopFrames = ['#394848','#465753','#664d49','#394754','#554c40'];
const trim = '#cdc1ab';

export function windowCourse(face,left,right,base,top,bays,floors,profile,color,offset=.044) {
  emitFrontageCourse({face,left,right,base,top,bays,floors,family:profile,color,offset},{masonry});
}

function threshold(face,u,width,height,metal,tint) {
  const door=Math.min(width*.28,metal?2.6:1.38);
  face.panel(u,height*.42,door+.34,height*.84,tint,.105);
  face.panel(u,height*.40,door,height*.80,'#303d40',.16);
  face.panel(u,height*.64,door*.84,height*.20,'#708987',.19);
  face.panel(u+door*.32,height*.32,.05,.32,'#cabda4',.21);
  masonry.box(face.point(u,.09,.23),[door+.54,.18,.47],trim,face.yaw);
  masonry.box(face.point(u,height*.84,.18),[door+.63,.16,.46],metal?'#817e70':trim,face.yaw);
}

export function cityBlock(lot,skin=lot.style,opening=null) {
  const metal=skin==='modern'||skin==='ribbon'||skin==='louvres', pale=skin==='stone';
  const tones=metal?['#9d9d95','#b0aca1','#9b948a']:pale?stone:brick;
  const seed=Math.abs(Math.round(lot.x*.71+lot.z*1.38));
  const retail=lot.highStreet || lot.use?.includes('Tottenham Court Road');
  const h=lot.height,base=opening?.height??Math.min(4.1,h*.28),floors=Math.max(1,Math.round((h-base)/3.12));
  lotBox(lot,0,h/2,0,lot.w,h,lot.depth,tones[seed%tones.length]);
  lotBox(lot,0,h-.13,0,lot.w+.31,.27,lot.depth+.31,trim);
  const longSide=lot.depth>lot.w?1:0;
  for(let side=0;side<4;side++) {
    const face=facadeOf(lot,side),span=face.width;
    const units=Math.max(1,Math.round(span/(metal?20:pale?13:10.4)));
    const width=span/units,front=opening?.side===side;
    for(let i=0;i<units;i++) {
      const id=seed+i+side, left=i*width-span/2, right=left+width, u=(left+right)/2;
      const wall=tones[id%tones.length],bays=Math.max(1,Math.round(width/(metal?2.9:pale?2.7:2.3)));
      const mode=skin==='louvres'?family.louvre:metal?family.steel:pale?family.stone:family.sash;
      windowCourse(face,left,right,base,h-.36,bays,floors,mode,wall);
      if(!metal && !pale && side===(lot.side??longSide) && width>=6 && id%4===1 && h>10) {
        const [x,y,z]=face.point(u,base,.065);
        const paneH=(h-.84-base)/floors;
        for(let floor=0;floor<floors;floor++) {
          emitCantedBay({x,y:y+floor*paneH,z,yaw:face.yaw,width:Math.min(width*.53,4.2),
            height:paneH,projection:.59,apron:wall,frame:trim,glass:'#4e5d63'},{masonry});
        }
      }
      const fascia=shopFrames[id%shopFrames.length];
      if(front) {
        // Special entries occupy only their contracted span. Continue the
        // ground floor on either side, including the Cruciform entrance.
        const reveal=opening.width/2;
        for(const [a,b] of [[left,Math.min(-reveal,right)],[Math.max(reveal,left),right]]) {
          if(b-a<1.25) continue;
          windowCourse(face,a,b,.46,base-.35,Math.max(1,Math.round((b-a)/2.62)),1,
            metal?family.steel:family.roundHead,wall);
          face.panel((a+b)/2,.37,b-a,.19,trim,.084);
        }
      } else {
        const store=retail&&(lot.side===undefined||lot.side===side||side%2===longSide);
        windowCourse(face,left,right,.16,base-.22,Math.max(1,store?Math.round(width/3.5):bays),1,
          store?family.shop:metal?family.steel:family.rusticated,store?fascia:metal?wall:trim);
        face.panel(u,.16,width,.32,store?fascia:'#8c8577',.09);
        if(width>3.3 && (side===(lot.side??longSide) || (span>19 && i%3===1))) threshold(face,u-width*.25,width,base,metal||store,store?fascia:trim);
        if(store) face.panel(u,base-.36,width-.22,.47,fascia,.12);
      }
      face.panel(u,base-.05,width,.22,metal?'#babcb5':trim,.12);
      if(!metal&&width>3.3) {
        face.panel(left+.16,(h+base)/2,.30,h-base-.38,wall,.13);
        const lintel=id%3===0?.45:.25;
        face.panel(u,h-.15+lintel/2,width-.08,lintel,trim,.17);
      }
      if(side===longSide && !metal && width>4.5 && (i+seed)%2===0) {
        const back=Math.min((side===0?lot.depth:lot.w)*.30,3.8);
        masonry.box(face.point(left+width*.20,h+.68,-back),[.92,1.38,1.2],wall,face.yaw);
        masonry.box(face.point(left+width*.20,h+1.39,-back),[1.12,.18,1.36],trim,face.yaw);
        for(const shift of [-.24,.24]) masonry.tube(face.point(left+width*.20+shift,h+1.46,-back),
          face.point(left+width*.20+shift,h+1.96,-back),.14,.12,'#a56951',6,false);
      }
    }
  }
  if(Math.min(lot.w,lot.depth)>5) {
    const cap=Math.min(1.5,h*.09);
    lotBox(lot,0,h+cap*.5,0,lot.w*.81,cap,lot.depth*.71,metal?'#8a908d':'#6b6863');
  }
}
