// @ts-check
import { ROAD_Y, UP } from '../../core/math.js';
import { universityFurniture } from '../../data/bloomsbury-university.js';
import { localModel } from '../assets/index.js';
import { masonry, namedSign, plate, road } from '../geometry.js';
import { elevation } from './bloomsbury-terrain.js';

const iron='#263c36',bronze='#4e6259',sand='#c7b99c',wood='#986043';
const district=localModel({x:0,z:0,yaw:.596},{scenery:masonry});

/** Russell Square's fountain is a level paved surface. Use concentric
 * courses, brass flush nozzles and short jets, leaving the crossing open. */
function fountain(){
  /** @param {number} angle @param {number} radius @param {number} lift */
  function at(angle,radius,lift){
    const [x,,z]=district.p(255.45+radius*Math.cos(angle),0,486.42+radius*Math.sin(angle));
    return [x,elevation(x,z)+ROAD_Y+lift,z];
  }
  const n=36;
  for(let i=0;i<n;i++){
    const a=i*2*Math.PI/n,b=(i+1)*2*Math.PI/n;
    road.triangle(at(0,0,.024),at(b,1.24,.024),at(a,1.24,.024),'#758789',UP);
    for(const [lo,hi,col] of /** @type {[number,number,string][]} */ ([
      [1.24,2.75,i%2?'#768988':'#839496'],[2.75,2.9,'#394b49'],
      [2.9,4.45,i%2?'#b2a797':'#c1b7a7'],[4.45,4.63,'#806a55'],[4.63,5.25,sand],
    ])){
      road.quad(at(a,lo,.024),at(b,lo,.024),at(b,hi,.024),at(a,hi,.024),col,UP);
    }
    if(i%3)continue;
    const nozzle=at(a,1.96,.029);
    const h=i%2?.46:.74;
    masonry.tube(nozzle,at(a,1.96,.066),.142,.131,'#82704e',6);
    masonry.tube(at(a,1.96,.066),at(a,1.82,h),.042,.018,'#a4d9dd',4,false);
    masonry.tube(at(a,1.82,h),at(a,1.78,h+.095),.025,.012,'#e5f5ed',3,false);
  }
}

export function gardenDetails(){
  fountain();
  for(const {kind,x,z,yaw,w,h} of universityFurniture){
    const y=elevation(x,z);
    const {p,box,direction}=localModel({x,z,yaw,y},{scenery:masonry});
    if(kind==='rail'){
      // Both sides of the thin ironwork are visible. Follow the ground at
      // each post instead of allowing the ends to float above the lawn.
      const count=Math.ceil(w/.205);
      const pt=(/** @type {number} */ u,/** @type {number} */ rise)=>{
        const [x,,z]=p(u,0,0);
        return [x,elevation(x,z)+rise,z];
      };
      const normal=direction(0,0,1);
      for(let i=0;i<=count;i++){
        const u=w*(i/count-.5);
        const r=i%10===0 || i===count?.051:.019;
        masonry.quad(pt(u-r,-.04),pt(u+r,-.04),pt(u+r,h),pt(u-r,h),iron,normal);
        masonry.triangle(pt(u-.043,h-.026),pt(u+.043,h-.026),pt(u,h+.095),iron,normal);
        if(i%10===0||i===count){
          const v=w*(Math.max(0,i-(i%10||10))/count-.5);
          if(i)for(const height of [.16,h-.12]){
            masonry.quad(pt(v,height),pt(u,height),pt(u,height+.052),pt(v,height+.052),iron,normal);
          }
          masonry.tube(pt(u,-.08),pt(u,h+.11),.063,.052,iron,4,false);
        }
      }
    }else if(kind==='bench'){
      for(const s of [-1,1]){
        box([s*.82,.18,0],[.088,.59,.48],iron);
        box([s*.82,.62,-.246],[.075,.55,.067],iron);
        box([s*.82,.64,.015],[.077,.054,.52],iron);
      }
      for(let i=0;i<3;i++){
        box([0,.466,i*.181-.169],[w,.061,.162],i===1?'#be8658':wood);
        box([0,.588+.115*i,-.193],[w,.096,.064],wood);
      }
    }else if(kind==='garden'){
      box([0,.063,0],[w,.32,1.33],sand);
      box([0,.229,0],[w-.13,.06,1.21],'#4f442e');
      for(let i=-3;i<=3;i++){
        const u=i*.4,v=.17*Math.cos(i*3);
        masonry.ellipsoid(p(u,.36,v),[.46,.31,.42],i%2?'#577039':'#67844c',5,3);
        for(const s of [-1,1])box([u+s*.105,.65,v+s*.08],[.13,.071,.14],
          i%2?'#efd78b':'#cb86a0');
      }
    }else if(kind==='bust'){
      // Small bronze memorial silhouettes on two different stone plinths.
      box([0,.09,0],[.86,.28,.86],'#887865');
      box([0,.77,0],[.58,1.15,.58],sand);
      box([0,1.34,0],[.69,.12,.66],'#95856f');
      box([0,.89,.306],[.43,.34,.03],bronze);
      for(let i=0;i<3;i++)box([0,.97-i*.071,.327],[.31-.046*i,.017,.012],sand);
      masonry.ellipsoid(p(0,1.55,0),[.38,.225,.229],bronze,7,4);
      masonry.ellipsoid(p(0,h-.25,.01),[.173,.25,.178],bronze,8,5);
      masonry.ellipsoid(p(0,h-.171,-.074),[.19,.196,.17],iron,6,4);
      masonry.tube(p(0,h-.325,.13),p(0,h-.297,.232),.054,.022,bronze,4);
    }else if(kind.endsWith(' SQUARE')){
      const [u,,v]=p(0,0,.105);
      box([0,h/2-.05,0],[w,h+.1,.17],iron);
      plate(namedSign(kind,'GARDENS','#f6edcc',iron),[u,y+h-.21,v],w*.97,.32,yaw);
      box([0,.97,.093],[.83,.91,.018],'#b7c198');
      for(const s of [-1,1])box([s*.21,.97,.112],[.052,.79,.021],'#f8eacc');
      box([0,1,.115],[.81,.063,.022],'#f8eacc');
      box([0,.82,.127],[.084,.084,.018],'#bc513f');
    }
  }
}
