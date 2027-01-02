import { ROAD_Y, WATER_Y } from '../../../core/math.js';
import { emitAzaleaBed, emitFloweringTree, emitReedClump, emitWoodlandFloor } from '../../assets/index.js';
import { localFrame } from '../../assets/local-model.js';
import { addLampSite, courseFrame, foliage, masonry, offsetVertex, pavement, road } from '../../geometry.js';
import { nightGlass } from '../../night-glass.js';

// GS11. Use the same terrace polygon as the survey's rideable plaza.
// The water is on the left in this frame. The approach opens onto the
// tiled part, leaving the timber walk clear from one end to the other.
function terrace({board:[left,right,back,front]},p,pave) {
  const point=(u,d)=>{
    const [x,,z]=p(u,0,d);
    return [x,z];
  };
  const strip=(mesh,a,b,color,d=back,e=front)=>
    pave(mesh,[point(a,d),point(a,e),point(b,e),point(b,d)],ROAD_Y,color);
  const joint=left+5.8;
  const wood=['#bb8b5d','#bd9061','#c09567','#b78960','#c4986c'];
  const n=Math.ceil((front-back)/.55), pitch=(front-back)/n;
  strip(road,left,left+.32,'#bfb9a7');
  for(let i=0;i<n;i++)
    strip(road,left+.32,joint,wood[i%wood.length],back+i*pitch,back+(i+1)*pitch);
  strip(road,joint,joint+.16,'#765945');
  strip(road,joint+.16,joint+.51,'#e0cfaf');
  strip(pavement,joint+.51,right-.48,'#c3b59d');
  strip(road,right-.48,right-.18,'#a38463');
  strip(road,right-.18,right,'#d4c8b7');
}

// A cantilever keeps the existing riding surface clear. Both piles and
// their low bracing are outside the shore, including at the last bay.
function gallery({board:[left,,back,front],yaw},p,wet) {
  const steel='#466262', wood='#89563a', trim='#c49562';
  const box=(u,h,d,w,b,l,color)=>masonry.box(p(u,h,d),[w,b,l],color,yaw);
  const checkPile=(u,d,span)=>{
    for(const du of [-span/2,0,span/2]) for(const dd of [-span/2,0,span/2]) {
      const [x,,z]=p(u+du,0,d+dd);
      if(!wet(x,z)) throw Error('River garden pile outside water at '+[x,z]);
    }
  };
  const foot=left-2.25, edge=left+5.9, outer=foot-1.8;
  const mid=(back+front)/2, length=front-back-3, width=edge-outer;
  const bays=Math.round(length/5.4), pitch=length/bays;
  for(let i=0;i<=bays;i++) {
    const d=mid+(i-bays/2)*pitch;
    for(const u of [foot,foot-1.28]) {
      checkPile(u,d,.63);
      box(u,.24,d,.63,.72,.63,'#918b7d');
      box(u,2.3,d,.28,3.48,.28,steel);
      box(u,.67,d,.34,.16,.34,trim);
    }
    masonry.tube(p(foot,2.26,d),p(left+2.2,3.95,d),.16,.1,steel,6);
    masonry.tube(p(foot-1.28,.55,d),p(foot,3.75,d),.09,.09,steel,5);
    box((edge+outer)/2,4,d,width,.27,.26,wood);
    box(left+3,3.83,d,1.76,.1,.2,steel);
    nightGlass(masonry,.86,()=>box(left+3,3.75,d,1.64,.075,.15,'#ffe1a5'));
    if(i%2) addLampSite(p(left+3,3.65,d));
    if(i<bays) {
      const [x,,z]=p(foot,WATER_Y,d+pitch*.45);
      emitReedClump({x,z,y:WATER_Y-.04,yaw:yaw+i},{foliage});
    }
  }
  for(const u of [outer+.19,foot,edge-3.1,edge-.21])
    box(u,4.18,mid,.19,.25,length+.86,trim);
  for(let i=0;i<bays*12;i++) {
    const d=mid-length/2+pitch*(i+.5)/12;
    box((edge+outer)/2,4.36,d,width,.15,.24,i%3?wood:'#a36c43');
  }
  for(const u of [outer,edge]) box(u,4.35,mid,.16,.38,length+.88,steel);
  // Break up the silhouette with trailing leaves on the slatted roof.
  // All growth on the dry side is above the lowest frame member.
  for(let i=0;i<bays*3;i++) {
    const d=mid-length/2+pitch*(i+.5)/3;
    const k=1+.22*Math.cos(i*1.8);
    if(i%5===3) continue;
    foliage.ellipsoid(p(edge-.32,4.51,d),[1.32*k,.46*k,1.67*k],i%2?'#55844a':'#669949',6,3,.1,yaw);
    foliage.ellipsoid(p(edge+.16,4.34,d+.3),[.43,.71*k,.82],'#436e46',5,3,.13,yaw);
    if(i%3) foliage.ellipsoid(p(edge+.34,4.42,d),[.29,.32,.54],i%2?'#c86978':'#de947f',5,2,.2,yaw);
  }
  // Flowering trees in planters on the two end piles, clear of the
  // promenade. Neither the trunk nor the planter projects onto dry land.
  for(const side of [-1,1]) {
    const d=mid+side*(length/2+2.2);
    const [x,,z]=p(foot,0,d);
    checkPile(foot,d,2.16);
    box(foot,.34,d,2.04,.96,2.04,'#897b68');
    box(foot,.84,d,2.16,.16,2.16,'#c3b199');
    box(foot,.93,d,1.92,.05,1.92,'#564833');
    emitFloweringTree({x,y:.95,z,size:1.55+side*.18,yaw:yaw+side},{scenery:masonry,foliage});
  }
}

function planting(layout,garden,p) {
  const {board:[left,right,back,front],groves,yaw,path}=garden;
  const bed=(x,z,size,angle,flowering)=>{
    if(layout.wet(x,z) || layout.paved(x,z,4) || garden.contains(x,z,2*size)) return;
    const spec={x,z,y:layout.elevation(x,z),size,yaw:angle};
    if(flowering) emitAzaleaBed({...spec,flowering},{foliage});
    else emitWoodlandFloor(spec,{foliage});
  };
  // Follow the bends with short, staggered banks of low flowers. Leave
  // openings on either side so the lawn is visible and still rideable.
  for(const side of [-1,1]) {
    for(let i=0;i<Math.floor(path.length/3.5);i++) {
      const d=10+(i+.35*side)*3.5;
      if(d>=path.length) break;
      const phase=i+side*4;
      const frame=courseFrame(path,d);
      const angle=Math.atan2(frame.f[2],frame.f[0]);
      const at=(offset,size,flowers)=>{
        const [x,,z]=offsetVertex(frame,side*(path.width+offset),0);
        bed(x,z,size,angle+.22*Math.sin(phase),flowers);
      };
      if(Math.sin(phase*.63) > -.66)
        at(4.9+.75*Math.cos(phase*.84),1.08+.17*Math.sin(i*2.4),i%5!==1);
      if(Math.cos(phase*.47) > -.28)
        at(8.2+1.4*Math.sin(i),1.54+.24*Math.cos(i*1.6),i%3!==0);
      if(i%3===0) at(4.22,.72,false);
    }
  }
  // Keep the open lawn between the path and terrace.
  const along=Math.ceil((front-back)/3.3), across=Math.ceil((right-left)/2.9);
  for(let i=0;i<along+across;i++) {
    const [x,,z]=i<along?p(right+2.6+.45*Math.sin(i),0,front-i*3.3)
                        :p(left+(i-along)*2.9,0,back-3.3);
    bed(x,z,.96+.18*Math.cos(3*i),yaw+(i<along?Math.PI/2:0),i%4!==1);
  }
  for(const [u,v,rx,rz] of groves) {
    const [x,z]=layout.survey.point(u,v);
    for(let i=0;i<7;i++) {
      const a=i*2.4+u, r=.75*Math.sqrt(i/7);
      bed(x+Math.cos(a)*rx*r,z+Math.sin(a)*rz*r,.64+.19*Math.sin(a),a,i%3===0);
    }
  }
}

export function riverGardens(layout,pave) {
  for(const garden of layout.gardens) {
    const {p}=localFrame(garden);
    terrace(garden,p,pave);
    gallery(garden,p,layout.wet);
    planting(layout,garden,p);
  }
}
