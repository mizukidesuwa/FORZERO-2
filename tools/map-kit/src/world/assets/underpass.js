// @ts-check
import { ROAD_Y, UP,normalize } from '../../core/math.js';
import { campusGeometry } from '../../data/campus-survey.js';

/** Cross-section stations are shared by all strips. Paint and wall panels
 * partition their surfaces. The parapet has no second face behind its trim.
 * @param {ReturnType<typeof import('../maps/campuses/underpass.js').underpass>} bore
 * @param {{road:import('../../core/shape.js').Shape,masonry:import('../../core/shape.js').Shape,scenery:import('../../core/shape.js').Shape,lamp:(p:number[])=>void}} sinks */
export function emitUnderpass({length,width,half,from,to,plan,grade,yaw},{road,masonry,scenery,lamp}) {
  const spec=campusGeometry.tunnel;
  const {apron,thickness,step,wall,lampPitch,drop,parapet,trim,lip,gutter,railWidth}=spec;
  const west=half===3.5,finish=west?spec.west:spec.nanhu;
  const dx=Math.cos(yaw),dz=-Math.sin(yaw);
  /** @param {number} d @param {number} s @param {number} y */
  const at=(d,s,y)=>{const [x,z]=plan(d,s);return [x,y,z];};
  const stops=[apron,from,to,length-apron];
  const slope='#525f67';
  for(let k=1;k<stops.length;k++) {
    const start=stops[k-1],end=stops[k],n=Math.ceil((end-start)/step);
    const covered=k===2,top=covered?-thickness:parapet;
    for(let i=0;i<n;i++) {
      const a=start+i*(end-start)/n,b=start+(i+1)*(end-start)/n;
      const ya=grade(a)+ROAD_Y,yb=grade(b)+ROAD_Y;
      const fall=(ya-yb)/(b-a);
      const normal=normalize([fall*dx,1,fall*dz]);
      /** @param {number} l @param {number} r @param {string} color */
      const strip=(l,r,color)=>road.quad(at(a,l,ya),at(a,r,ya),at(b,r,yb),at(b,l,yb),color,normal);
      strip(-.075,.075,west||i%3===0?finish.centre:slope);
      for(const side of [-1,1]) {
        const s=width*side,outer=s+wall*side,inward=[side*dz,0,-side*dx];
        strip(side*.075,side*half,slope);
        strip(side*half,side*(half+railWidth),'#f4f2dd');
        strip(side*(half+railWidth),side*(width-gutter),slope);
        strip(side*(width-gutter),s,i%4===0?'#32414a':'#8e9794');
        /** @param {number} l @param {number} r @param {number} h @param {number} j @param {string} color */
        const face=(l,r,h,j,color)=>masonry.quad(at(a,s,l),at(b,s,r),at(b,s,j),at(a,s,h),color,inward);
        // Keep the stripe within the wall at the very start of the ramp.
        const al=Math.min(top-.38,ya+finish.height),bl=Math.min(top-.38,yb+finish.height);
        face(ya,yb,ya+lip,yb+lip,'#6a777d');
        face(ya+lip,yb+lip,al,bl,i%4?'#c8cfd1':'#bec5c7');
        face(al,bl,al+.27,bl+.27,finish.stripe);
        face(al+.27,bl+.27,top-trim*.6,top-trim*.6,i%4?finish.panel:'#d1d4d0');
        face(top-trim*.6,top-trim*.6,top,top,covered?'#89959c':'#e3ddcd');
        if(!covered) {
          masonry.quad(at(a,s,top),at(b,s,top),at(b,outer,top),at(a,outer,top),'#b7bcbb',UP);
          masonry.quad(at(a,outer,0),at(a,outer,top),at(b,outer,top),at(b,outer,0),'#a4aba7',inward.map(v=>-v));
          if(i===0||i===n-1){
            const d=i===0?a:b,sign=i===0?-1:1;
            masonry.quad(at(d,s,0),at(d,s,top),at(d,outer,top),at(d,outer,0),'#a4aba7',[dx*sign,0,dz*sign]);
          }
        }
        if(i%4===2)scenery.box(at((a+b)/2,s-side*.036,(ya+yb)/2+.33),[.28,.12,.06],'#ffedb6',yaw);
      }
    }
  }
  masonry.box(at(length/2,0,-thickness/2),[to-from,thickness,2*width],'#59636b',yaw);
  for(const d of [from,to]) {
    masonry.box(at(d,0,.39),[1.08,.71,width*2+1.4],finish.stripe,yaw);
    for(const s of [-1,1]) {
      const x=s*(width+wall*.6);
      masonry.box(at(d,x,-drop*.46),[1,drop+1.1,wall],'#adb6b6',yaw);
      for(let j=0;j<6;j++)scenery.box(at(d,s*(width-.056),-drop+.32+j*.29),[.68,.27,.106],j%2?'#303e44':'#f5b343',yaw);
    }
  }
  for(const s of [-1,1]) {
    scenery.box(at(length/2,s*(width-.32),-thickness-.075),[to-from,.12,.18],'#cdd7d6',yaw);
    for(let d=from+lampPitch*.45;d<to-2;d+=lampPitch) {
      const offset=s*(west?1.77:width-.84);
      lamp(at(d,offset,-thickness-.2));
      scenery.box(at(d,offset,-thickness-.088),[west?2.1:3.8,.15,.34],'#fffcdb',yaw);
    }
  }
}
