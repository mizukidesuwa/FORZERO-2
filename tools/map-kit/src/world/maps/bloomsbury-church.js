// @ts-check
import { localModel, faceNormal } from '../assets/index.js';
import { masonry, plate, namedSign, addLampSite } from '../geometry.js';
import { universityFurniture } from '../../data/bloomsbury-university.js';

// Plan axes along the nave (east) and across Byng Place (south).
// Historic England 1113038. The west wall is brick. The central spire was never built.
const yaw=.596, stone='#ccac80', ashlar='#dbc39d', chalk='#f1dbaf', trim='#aa865f';
const slate='#524c50', lead='#69656a', shadow='#493d37', iron='#253133';
const {box,p}=localModel({x:0,z:0,yaw},{scenery:masonry});
const half=Math.PI/2;

/** Local east, south and turn from the street frontage.
 * @param {number} u @param {number} v @param {number} turn */
function wall(u,v,turn=0){
  const [x,,z]=p(u,0,v);
  const f=localModel({x,z,yaw:yaw+turn},{scenery:masonry});
  const normal=f.direction(0,0,1);
  /** @param {number} a @param {number} h @param {number} b @param {number} k
   * @param {number} r @param {string} color @param {number} d */
  function stroke(a,h,b,k,r,color,d){
    masonry.tube(f.p(a,h,d),f.p(b,k,d),r,r,color,5,false);
  }
  /** Pointed arch built from two segmental arcs with an inset reveal.
   * @param {number} x @param {number} y @param {number} w @param {number} h */
  function lancet(x,y,w,h,glass='#354653',depth=0){
    const spring=y+h-w*.85, r=w*.5;
    for(const [inset,paint,d] of /** @type {[number,string,number][]} */ ([[-.15,ashlar,.034],[-.08,shadow,.06],[0,glass,.085]])){
      const halfWidth=r-inset, z=depth+d;
      const at=(/** @type {number} */ a,/** @type {number} */ b)=>f.p(x+a,b,z);
      masonry.quad(at(-halfWidth,y),at(halfWidth,y),at(halfWidth,spring),at(-halfWidth,spring),paint,normal);
      for(let i=0;i<6;i++){
        const angle=(i-3)*Math.PI/9;
        const tip=(/** @type {number} */ t)=>at(Math.sign(t)*halfWidth*(Math.cos(Math.PI/3-Math.abs(t))*2-1),
          spring+halfWidth*1.7*Math.sin(Math.PI/3-Math.abs(t))/.866);
        masonry.triangle(at(0,spring),tip(angle+Math.PI/9),tip(angle),paint,normal);
      }
    }
    f.box([x,y,depth+.09],[w+.52,.14,.28],chalk);
    const bar=(/** @type {number} */ left,/** @type {number} */ bottom,/** @type {number} */ right,
      /** @type {number} */ top,/** @type {string} */ color,/** @type {number} */ d)=>
      masonry.quad(f.p(left,bottom,depth+d),f.p(right,bottom,depth+d),
        f.p(right,top,depth+d),f.p(left,top,depth+d),color,normal);
    if(glass===oak){
      // Continue each board up to the pointed head. The outer frame follows
      // the same two arcs as the reveal, including the short west doorway.
      const top=(/** @type {number} */ u)=>spring+1.7*r*Math.sin(Math.acos((1+Math.abs(u)/r)/2))/.866;
      const edge=(/** @type {number} */ u,/** @type {number} */ d)=>f.p(x+u,top(u),depth+d);
      for(const s of [-1,1]){
        for(let i=0;i<7;i++){
          const a=s*r*(i+.045)/7,b=s*r*(i+.94)/7;
          masonry.quad(f.p(x+a,y,depth+.11),f.p(x+b,y,depth+.11),edge(b,.11),edge(a,.11),
            ['#8b4a30','#824129','#914f33'][i%3],normal);
          const l=s*r*i/7,k=s*r*(i+1)/7;
          masonry.quad(edge(l,.14),edge(k,.14),f.p(x+k,top(k)+.128,depth+.14),
            f.p(x+l,top(l)+.128,depth+.14),i%2?ashlar:chalk,normal);
        }
        for(const h of [.38,1.49]){
          const end=x+s*r*.28;
          bar(x+s*r,h-.056,end,h+.056,iron,.15);
          for(const t of [-1,1])stroke(end+s*.24,h,end,h+t*.23,.027,iron,depth+.164);
          for(const q of [.42,.7,.9])bar(x+s*q*r-.022,h-.022,x+s*q*r+.022,h+.022,trim,.166);
        }
        const u=x+s*.16;
        bar(u-.087,.94,u+.087,1.33,iron,.144);
        stroke(u,1.03,u,1.24,.034,'#ce9d60',depth+.184);
        f.box([x+s*(r+.15),(spring+y)/2,depth+.096],[.14,spring-y,.18],chalk);
      }
      bar(x-.033,y,x+.033,y+h-.08,shadow,.15);
      return;
    }
    if(w>=1 && h>3.8){
      // Two narrow stained lights leave a clear border under the tracery.
      for(let i=0;i<3;i++)for(const s of [-1,1]){
        const cx=x+s*r*.49,cy=y+(i+.5)*(spring-y)/3;
        const a=r*.31,b=(spring-y)*.121;
        const at=(/** @type {number} */ u,/** @type {number} */ v)=>f.p(cx+u,cy+v,depth+.108);
        masonry.quad(at(-a,0),at(0,-b),at(a,0),at(0,b),['#89463e','#386685','#ae814c'][i],normal);
        bar(cx-a*.22,cy-b*.24,cx+a*.22,cy+b*.24,chalk,.121);
      }
      for(const s of [-1,1])masonry.quad(f.p(x,spring,depth+.14),f.p(x+s*r*.65,spring+.55*r,depth+.14),
        f.p(x+s*r*.65,spring+.66*r,depth+.14),f.p(x,spring+.11*r,depth+.14),chalk,normal);
      // Small roundel between the forked mullion and the pointed head.
      const centre=f.p(x,spring+.94*r,depth+.122);
      for(let i=0;i<8;i++){
        const pt=(/** @type {number} */ t,/** @type {number} */ q)=>
          f.p(x+Math.cos(t)*q*r,spring+(.94+Math.sin(t)*q)*r,depth+.122);
        const a=i*Math.PI/4,b=(i+1)*Math.PI/4;
        masonry.triangle(centre,pt(a,.217),pt(b,.217),i%2?'#ac5846':'#c4925a',normal);
        masonry.quad(pt(a,.217),pt(a,.29),pt(b,.29),pt(b,.217),chalk,normal);
      }
    }
    bar(x-.036,y,x+.036,spring+.62*r,trim,.133);
    for(let j=1;j<=3;j++){
      const h=y+(spring-y)*j/3;
      bar(x-r,h-.027,x+r,h+.027,trim,.14);
    }
  }
  /** Stone spokes and alternating coloured lights. @param {number} y @param {number} radius */
  function rose(y,radius){
    for(const [scale,d,color] of /** @type {[number,number,string][]} */ ([
      [1.13,.11,chalk],[1.04,.15,trim],[.98,.19,shadow],[.91,.21,'#29394d']]))
      masonry.tube(f.p(0,y,d-.075),f.p(0,y,d),radius*scale,radius*scale,color,32);
    const r=radius*.91;
    for(let i=0;i<12;i++){
      const t=i*Math.PI/6, a=r*Math.cos(t), b=r*Math.sin(t);
      const pt=(/** @type {number} */ l,/** @type {number} */ s)=>f.p(a*l-b*s,y+b*l+a*s,.232);
      masonry.quad(pt(.2,0),pt(.66,-.135),pt(.92,0),pt(.66,.135),['#b65b45','#5a89a1','#b59758'][i%3],normal);
      stroke(a*.18,y+b*.18,a*.98,y+b*.98,.047,ashlar,.25);
      const round=(/** @type {number} */ t)=>pt(.63+.095*Math.cos(t),.095*Math.sin(t));
      for(let j=0;j<8;j++)masonry.triangle(f.p(.63*a,y+.63*b,.26),round(j*Math.PI/4),
        round((j+1)*Math.PI/4),chalk,normal);
    }
    masonry.tube(f.p(0,y,.18),f.p(0,y,.3),r*.21,r*.21,chalk,12);
    masonry.tube(f.p(0,y,.29),f.p(0,y,.32),r*.14,r*.14,'#994836',12);
  }
  return {...f,lancet,rose,stroke};
}
const oak='#6a3d29';

/** @param {number} u @param {number} v @param {number} w @param {number} d
 * @param {number} eaves @param {number} high */
function ridge(u,v,w,d,eaves,high,turn=0){
  const f=wall(u,v,turn), a=w/2,b=d/2;
  f.box([0,eaves/2-.2,0],[w,eaves+.4,d],stone);
  for(const s of [-1,1]){
    const A=f.p(-a,eaves,s*b),B=f.p(a,eaves,s*b),C=f.p(0,high,s*b);
    masonry.triangle(A,B,C,ashlar,f.direction(0,0,s));
    const tl=f.p(0,high+.12,-b-.16),tr=f.p(0,high+.12,b+.16);
    const bl=f.p((a+.22)*s,eaves-.04,-b-.16),br=f.p((a+.22)*s,eaves-.04,b+.16);
    masonry.quad(tl,tr,br,bl,slate,s>0?faceNormal(tl,tr,br):faceNormal(tr,tl,bl));
    f.box([s*a,eaves-.12,0],[.52,.38,d+.33],chalk);
    for(const end of [-1,1])masonry.tube(f.p(0,high+.14,end*b),f.p(s*a,eaves,end*b),.17,.17,chalk,6);
  }
  f.box([0,high+.13,0],[.21,.19,d+.45],lead);
}

/** @param {number} u @param {number} v @param {number} h */
function pinnacle(u,v,h,r=.79){
  for(const [a,b,l,k,color] of /** @type {[number,number,number,number,string][]} */ ([
    [-.36,h,r,r,ashlar],[h-.45,h,r*1.23,r*1.23,chalk],[h,h+.8,r*.85,r*.85,trim],
    [h+.8,h+1,r*1.08,r*1.08,chalk],[h+1,h+1+4*r,r,.054,stone],[h+1+4*r,h+1.5+4*r,.09,.075,trim]
  ]))masonry.tube(p(u,a,v),p(u,b,v),l,k,color,8);
}

/** @param {ReturnType<typeof wall>} f @param {number} x @param {number} h */
function buttress(f,x,h){
  for(const [a,b,d,w] of [[-.38,1.04,.38,1.13],[1,4,.32,.95],[4,h,.24,.78]]){
    f.box([x,(a+b)/2,d*.36],[w,b-a,d*1.32],stone);
    f.box([x,b,d*.36],[w+.15,.19,d*1.6],chalk);
  }
  const [a,,b]=f.p(x,0,0);
  masonry.tube([a,h,b],[a,h+1.75,b],.49,.064,ashlar,4);
}

/** @param {ReturnType<typeof wall>} f @param {number} x @param {number} h */
function lantern(f,x,h){
  f.box([x,h,.235],[.23,.66,.14],iron);
  f.box([x,h,.43],[.265,.43,.27],'#ffe3a5');
  for(const s of [-1,1]){
    f.box([x,h+s*.252,.43],[.36,.078,.36],iron);
    f.box([x+s*.108,h,.571],[.032,.44,.029],iron);
  }
  masonry.tube(f.p(x,h+.29,.43),f.p(x,h+.49,.43),.242,.046,iron,6,false);
  addLampSite(f.p(x,h,.61));
}

/** @param {number} x @param {number} z */
function kiosk(x,z){
  const f=localModel({x,z,yaw},{scenery:masonry}), red='#be2620';
  f.box([0,1.13,0],[.92,2.46,.91],red);
  for(let j=0;j<4;j++){
    const a=localModel({x,z,yaw:yaw+j*half},{scenery:masonry});
    a.box([0,1.13,.46],[.72,1.85,.04],'#304352');
    for(const i of [-1,1])a.box([.18*i,1.13,.49],[.035,1.88,.03],red);
    for(let i=1;i<8;i++)a.box([0,.2+i*.23,.49],[.75,.036,.03],red);
    a.box([0,2.2,.47],[.82,.17,.026],'#fff2ca');
  }
  plate(namedSign('TELEPHONE','','#fff2ca',iron),f.p(0,2.2,.5),.8,.17,yaw);
  f.box([0,2.38,0],[1.01,.09,1.01],red);
  masonry.ellipsoid(f.p(0,2.42,0),[.59,.18,.59],red,8,3,0);
}

export function buildChurch(){
  // Aisles are closed on the actual surveyed ring by the caller. The two
  // pitched ranges intersect above the crossing, leaving room for the chapel.
  ridge(47,109.65,10.95,53.9,16.4,22.8,half);
  ridge(51.55,104.35,12.54,30.26,16.8,23.28);
  ridge(80.16,104.38,9.88,12.86,10.12,15.97,half);
  ridge(88.4,96.07,3.97,4.25,5.83,8.2,half);
  box([51.55,22.15,109.5],[11.6,5.8,11.7],stone);
  box([51.55,25.12,109.5],[12.14,.52,12.24],chalk);
  for(const s of [-1,1]){
    for(const t of [-1,1])pinnacle(51.55+s*5.52,109.5+t*5.58,25.6,.45);
    const f=wall(51.55,s===1?119.52:89.16,s===1?0:Math.PI);
    for(const sign of [-1,1])pinnacle(51.55+sign*6.08,s===1?119.46:89.26,17.62);
    for(const i of [-1,0,1]){
      f.lancet(i*2.85,1.35,1.9,5.17);
      f.lancet(i*2.85,7.42,1.9,5.38,'#475d6c');
    }
    f.rose(16.16,2.88);
    for(const h of [.72,6.89,13.15])f.box([0,h,.104],[12.6,.24,.31],chalk);
    for(const i of [-1,1]){
      buttress(f,i*4.69,12.27);
      if(s===1)lantern(f,i*4.69,3.22);
    }
    const top=wall(51.55,109.5+5.86*s,s>0?0:Math.PI);
    for(let i=-3;i<=3;i++)top.lancet(i*1.4,22.19,.87,2.22,trim);
  }
  for(const [a,b,count] of [[20,45.3,5],[57.8,74,3]]){
    const f=wall(a,119.51),clerestory=wall(a,115.15),pitch=(b-a)/count;
    for(let i=0;i<count;i++){
      const x=(i+.5)*pitch;
      for(const side of [-1,1]){
        f.lancet(x+.81*side,1.47,1.16,5.12);
        clerestory.lancet(x+.83*side,10.19,1.27,5.23);
      }
      buttress(f,i*pitch+.44,8.57);
    }
    for(const h of [.66,7.79,8.41])f.box([(b-a)/2,h,.06],[b-a,.22,.36],chalk);
    const A=f.p(0,8.53,.14),B=f.p(b-a,8.53,.14),C=f.p(b-a,10,-4.58);
    masonry.quad(A,B,C,f.p(0,10,-4.58),lead,faceNormal(A,B,C));
    for(let i=0;i<=count*12;i++){
      const x=i*(b-a)/(count*12);
      masonry.quad(f.p(x-.023,0,.31),f.p(x+.023,0,.31),f.p(x+.023,1.12,.31),f.p(x-.023,1.12,.31),iron,f.direction(0,0,1));
    }
    for(const h of [.24,1])f.box([(b-a)/2,h,.31],[b-a,.05,.047],iron);
  }
  const west=wall(19.87,109.66,-half);
  west.box([0,8.15,0],[11,16.6,.16],'#985d43');
  for(let i=-1;i<=1;i++)west.lancet(i*2.8,5,1.69,7.8,'#414452',.1);
  west.lancet(0,.03,3.06,4.2,oak,.1);
  for(const s of [-1,1]){
    lantern(west,s*2.22,2.63);
    west.lancet(s*7.22,1.44,1.63,5.23);
  }
  // The north court ends at the cloisters. Carry the sill and window
  // rhythm around the west return, stopping before the adjoining range.
  const north=wall(30.3,100.21,Math.PI);
  for(let i=-2;i<=2;i++)north.lancet(i*3.91,1.45,1.66,5.12);
  for(const h of [.67,7.84])north.box([0,h,.07],[20.7,.21,.32],chalk);
  const east=wall(86.62,104.38,half);
  for(const i of [-1,0,1])east.lancet(i*2.34,1.4,1.5,6.6);
  east.rose(10.5,1.75);
  for(const s of [-1,1])pinnacle(86.52,104.38+s*4.76,10.9,.56);
  const aisle=wall(80.21,110.84);
  for(const x of [-4,0,4]){
    for(const i of [-1,1])aisle.lancet(x+i*.65,1.6,1,4.89);
    buttress(aisle,x-1.92,8.63);
  }
  const door=wall(90.73,96.08,half);
  door.lancet(0,.04,2.49,4.28,oak);
  door.rose(5.45,.7);
  for(const s of [-1,1])buttress(door,s*1.74,5.5);
  plate(namedSign('CHRIST THE KING','GORDON SQUARE',iron,chalk),east.p(0,.81,.19),3.62,.7,yaw+half);
  for(const s of [-1,1])lantern(door,s*1.74,2.87);
  const corner=wall(74.11,115.09,half);
  corner.lancet(0,.06,2.43,4.52,oak);
  for(const sign of [-1,1]){
    buttress(corner,sign*2.14,7.5);
    lantern(corner,sign*2.14,2.91);
  }
  for(const site of universityFurniture)if(site.kind==='phones'){
    for(const dx of [-1.13,0,1.13])kiosk(site.x+dx*Math.cos(yaw),site.z-dx*Math.sin(yaw));
  }
}
