// Work on the exporter’s in-memory scene, never the 6.x source assets.
import assert from 'node:assert/strict';
import {transitSites} from '../../../FORZERO-6/src/world/geometry.js';
import {survey} from '../../../FORZERO-6/src/data/bloomsbury.js';
import {elevation} from '../../../FORZERO-6/src/world/maps/bloomsbury-terrain.js';
import {buildingAt, surfaceKindAt} from '../../../FORZERO-6/src/world/query.js';

function triangleLookup({points,faces}) {
  const cells = new Map();
  for(let i=0;i<faces.length;i+=3) {
    const tri=[points[faces[i]],points[faces[i+1]],points[faces[i+2]]];
    const xs=tri.map(p=>Math.floor(p[0]/12)),zs=tri.map(p=>Math.floor(p[1]/12));
    for(let a=Math.min(...xs);a<=Math.max(...xs);a++)for(let b=Math.min(...zs);b<=Math.max(...zs);b++){
      const key=a*65536+b;
      if(!cells.has(key))cells.set(key,[]);
      cells.get(key).push(tri);
    }
  }
  return (x,z,r=0)=>{
    for(let i=Math.floor((x-r)/12);i<=Math.floor((x+r)/12);i++)
      for(let j=Math.floor((z-r)/12);j<=Math.floor((z+r)/12);j++)
        for(const tri of cells.get(i*65536+j)??[]){
          let pos=false,neg=false;
          for(let k=0;k<3;k++){
            const [a,b]=tri[k],[u,v]=tri[(k+1)%3],dx=u-a,dz=v-b;
            const cross=dx*(z-b)-dz*(x-a);
            pos ||= cross>0; neg ||= cross<0;
            const t=Math.max(0,Math.min(1,((x-a)*dx+(z-b)*dz)/(dx*dx+dz*dz||1)));
            if((a+t*dx-x)**2+(b+t*dz-z)**2<=r*r)return true;
          }
          if(!pos||!neg)return true;
        }
    return false;
  };
}

// Keep the authored density and random sequence. Only relocate conflicting plants.
export function londonPlanting() {
  const grass=triangleLookup(survey.grass),walk=triangleLookup(survey.walk),road=triangleLookup(survey.pavement);
  const clear=(x,z,r)=>grass(x,z)&&!walk(x,z,r)&&!road(x,z,r);
  // Some parks are entirely paved in the survey. Use a nearby surveyed
  // lawn as fallback instead of planting on an invisible park polygon.
  const anchors=[];
  for(let k=0;k<survey.grass.faces.length;k+=3){
    const tri=survey.grass.faces.slice(k,k+3).map(n=>survey.grass.points[n]);
    const u=Math.fround((tri[0][0]+tri[1][0]+tri[2][0])/3);
    const v=Math.fround((tri[0][1]+tri[1][1]+tri[2][1])/3);
    if(clear(u,v,.75)&&surfaceKindAt(u,v,false,'bloomsbury')==='grass'&&!buildingAt(u,v,1,elevation(u,v),'bloomsbury'))
      anchors.push([u,v]);
  }
  const taken=[];
  let moved=0;
  return {
    place(kind,f,i,radius){
      if(kind==='street'||kind==='tower')return;
      const x=f[i],z=f[i+2],r=radius*f[i+3]+.04;
      if(!clear(x,z,r)){
        let found=false;
        for(let k=1;k<=36&&!found;k++){
          const n=Math.min(k*6,64);
          for(let j=0;j<n;j++){
            const a=j*2*Math.PI/n,u=Math.fround(x+.5*k*Math.cos(a)),v=Math.fround(z+.5*k*Math.sin(a));
            if(!clear(u,v,r)||surfaceKindAt(u,v,false,'bloomsbury')!=='grass'||
               buildingAt(u,v,Math.max(.95,r),elevation(u,v),'bloomsbury')||
               taken.some(p=>(u-p[0])**2+(v-p[1])**2<(.32*(r+p[2]))**2))continue;
            f[i]=u; f[i+2]=v; f[i+1]=elevation(u,v)-(kind==='boulder'?.06:.02);
            found=true; moved++; break;
          }
        }
        if(!found){
          const best=anchors.filter(([u,v])=>clear(u,v,r)&&!taken.some(p=>(u-p[0])**2+(v-p[1])**2<(r+p[2])**2))
            .sort(([a,b],[c,d])=>Math.hypot(a-x,b-z)-Math.hypot(c-x,d-z))[0];
          assert.ok(best,'No valid lawn for '+kind);
          f[i]=best[0]; f[i+2]=best[1]; f[i+1]=elevation(best[0],best[1])-(kind==='boulder'?.06:.02);
          moved++;
        }
      }
      taken.push([f[i],f[i+2],r]);
    },
    report(){console.log('London planting moved:',moved);}
  };
}

export function clearAthletics(plan,trees,provider){
  const tracks=plan.lots.filter(s=>s.form==='track');
  function onField(x,z,pad){
    return tracks.some(({x:a,z:b,yaw,w,depth})=>{
      const r=Math.min(w*.45,depth*.279), s=depth*.48-r;
      const u=(x-a)*Math.cos(yaw)-(z-b)*Math.sin(yaw);
      const v=(x-a)*Math.sin(yaw)+(z-b)*Math.cos(yaw);
      return u*u+Math.max(0,Math.abs(v)-s)**2<=(r+pad)**2;
    });
  }
  const shifts=[];
  let moved=0;
  for(const item of transitSites){
    if(item.mode!=='plane'||!onField(item.x,item.z,.5))continue;
    const tree=trees.find(t=>t.x===item.x&&t.z===item.z);
    assert.ok(tree);
    const {x,z}=tree;
    let found=false;
    for(let k=1;k<=65&&!found;k++)for(let j=0;j<64;j++){
      const a=j*Math.PI/32,u=x+k*Math.cos(a),v=z+k*Math.sin(a);
      if(onField(u,v,3)||surfaceKindAt(u,v,false,'whut')!=='grass'||provider.rideElevation(u,v)!==0||
         !provider.safeToRide(u,v,false,false)||buildingAt(u,v,2,0,'whut')||
         trees.some(t=>(u-t.x)**2+(v-t.z)**2<16))continue;
      shifts.push({x,z,dx:u-x,dz:v-z});
      tree.x=item.x=u;tree.z=item.z=v;
      found=true; moved++;break;
    }
    assert.ok(found,'No safe ground near stadium');
  }
  assert.ok(!trees.some(t=>onField(t.x,t.z,.28)),'Athletics track obstructed');
  console.log('Campus trees moved:',moved);
  return (x,z,r)=>{
    if(!onField(x,z,r))return;
    const nearest=shifts.reduce((a,b)=>Math.hypot(a.x-x,a.z-z)<Math.hypot(b.x-x,b.z-z)?a:b);
    return nearest;
  };
}

// Subtract a corridor from foliage triangles, including triangles spanning
// the deck with all three vertices outside. Preserve geometry below the slab.
export function pruneDecks(shape,decks){
  if(!decks.length)return;
  const v=shape.vertices,ids=shape.indices, count=shape.indexCount??ids.length;
  const cells=new Map();
  for(const d of decks){
    const {ax,az,bx,bz,y0,y1,halfWidth}=d;
    const len=Math.hypot(bx-ax,bz-az);
    if(len<.0001)continue;
    const dx=(bx-ax)/len,dz=(bz-az)/len,w=halfWidth+.55;
    const planes=[[dx,0,dz,.35],[-dx,0,-dz,len+.35],[dz,0,-dx,w],[-dz,0,dx,w],
                  [0,1,0,.65-Math.min(y0,y1)],[0,-1,0,3.4+Math.max(y0,y1)]];
    const clip=planes.map(([a,b,c,h])=>p=>a*(p[0]-ax)+b*p[1]+c*(p[2]-az)+h);
    for(let i=Math.floor((Math.min(ax,bx)-w-1)/16);i<=Math.floor((Math.max(ax,bx)+w+1)/16);i++)
      for(let j=Math.floor((Math.min(az,bz)-w-1)/16);j<=Math.floor((Math.max(az,bz)+w+1)/16);j++){
        const key=i*65536+j;
        if(!cells.has(key))cells.set(key,[]);
        cells.get(key).push(clip);
      }
  }
  const extra=[],out=[],base=shape.vertexCount??v.length/11;
  let pruned=0;
  function subtract(poly,planes){
    if(planes.some(f=>poly.every(p=>f(p)<=0)))return [poly];
    const result=[];
    for(const f of planes){
      const inside=[],outside=[];
      for(let j=0;j<poly.length;j++){
        const a=poly[j],b=poly[(j+1)%poly.length],u=f(a),w=f(b);
        (u>0?inside:outside).push(a);
        if((u>0)!==(w>0)){
          const p=a.map((value,k)=>value+(b[k]-value)*u/(u-w));
          outside.push(p);inside.push(p);
        }
      }
      if(outside.length>=3)result.push(outside);
      poly=inside;
      if(poly.length<3)break;
    }
    return result;
  }
  for(let k=0;k<count;k+=3){
    const a=ids[k]*11,b=ids[k+1]*11,c=ids[k+2]*11;
    const x0=Math.floor(Math.min(v[a],v[b],v[c])/16),x1=Math.floor(Math.max(v[a],v[b],v[c])/16);
    const z0=Math.floor(Math.min(v[a+2],v[b+2],v[c+2])/16),z1=Math.floor(Math.max(v[a+2],v[b+2],v[c+2])/16);
    let cuts;
    for(let i=x0;i<=x1;i++)for(let j=z0;j<=z1;j++){
      const here=cells.get(i*65536+j);
      if(here)for(const cut of here)(cuts??=new Set()).add(cut);
    }
    if(cuts){
      const triangle=[a,b,c].map(i=>Array.from(v.slice(i,i+11)));
      let polys=[triangle];
      for(const planes of cuts)polys=polys.flatMap(p=>subtract(p,planes));
      if(polys.length!==1||polys[0]!==triangle){
        pruned++;
        for(const poly of polys){
          const start=base+extra.length/11;
          for(const p of poly)extra.push(...p);
          for(let i=2;i<poly.length;i++)out.push(start,start+i-1,start+i);
        }
        continue;
      }
    }
    out.push(ids[k],ids[k+1],ids[k+2]);
  }
  if(!pruned)return;
  const vertices=new Float32Array(base*11+extra.length);
  vertices.set(v.subarray?v.subarray(0,base*11):v.slice(0,base*11));
  vertices.set(extra,base*11);
  console.log('Deck foliage trimmed:',pruned);
  return {vertices,indices:Uint32Array.from(out),vertexCount:vertices.length/11,indexCount:out.length};
}
