import { clamp, placement } from '../core/math.js';
import { commuteRules } from '../data/commute.js';
import { londonTraffic,trafficRules } from '../data/traffic.js';
import { createTrafficProbe,cachedTrafficPosition,trafficCandidates } from '../world/traffic.js';
import { frustumPlanes, seesBounds } from './bounds.js';

const queryDistance = Math.max(londonTraffic.render.drawDistance,
  commuteRules.cycleRender.drawDistance, commuteRules.motorRender.drawDistance);
const predict = createTrafficProbe();
const trafficPlanes = [];

// A projected near miss is presentation only. The mark is depth tested by
// the scene (walls and crests still occlude it) and fades on both approaches.
function cue(camera,rider,actor,pose,p,time,distance,opacity,meshes,batches) {
  const rules=trafficRules.sight;
  if(distance<rules.near || rider.speed<1 || distance>(rider.speed+actor.speed)*rules.horizon+actor.halfL) return;
  const fx=Math.cos(rider.heading),fz=Math.sin(rider.heading);
  const dx=p[0]-rider.position[0],dz=p[2]-rider.position[2];
  if(dx*fx+dz*fz<0 || Math.abs(p[1]-rider.position[1])>2.2) return;
  const across=(pose.frame.f[2]*fx-pose.frame.f[0]*fz)*actor.direction;
  const side=Math.abs(across)>.55;
  if(Math.abs(dz*fx-dx*fz)>rules.lateral+actor.halfW+Math.abs(across)*actor.speed*rules.horizon+4) return;
  // A miss outside either axis of the fade envelope has zero opacity.
  // Preserve the exact Euclidean minimum and earliest time inside it.
  let best=rules.lateral+actor.halfW,at=0;
  for(let t=rules.step;t<=rules.horizon;t+=rules.step) {
    const next=predict(actor,time+t);
    if(!next || next.entering || next.opacity<actor.collisionOpacity) continue;
    const x=next.point[0]-rider.position[0],z=next.point[2]-rider.position[2];
    const along=Math.max(0,Math.abs(x*fx+z*fz-rider.speed*t)-actor.halfL-(rider.speed+actor.speed)*rules.step*.5);
    const lateral=z*fx-x*fz;
    if (along>best || Math.abs(lateral)>best) continue;
    const miss=Math.hypot(along,lateral);
    if(miss<best) { best=miss;at=t; }
  }
  const alpha=opacity*clamp((rules.horizon-at)/rules.fade,0,1)*
    clamp((distance-rules.near)/(rules.full-rules.near),0,1)*clamp(rules.lateral+actor.halfW-best,0,1);
  if(alpha<=0) return;
  const mesh=meshes.get(side?'crossing':'closing');
  const scale=Math.max(rules.minScale,distance*rules.scale);
  const yaw=Math.atan2(camera.back[0],camera.back[2])+(side && across<0?Math.PI:0);
  const m=placement([p[0],p[1]+(actor.height??2)+rules.lift*scale,p[2]],0,yaw);
  for(let i=0;i<12;i++) m[i]*=scale;
  if(!batches.has(mesh)) batches.set(mesh,[]);
  batches.get(mesh).push([m,alpha]);
}

export function prepareTraffic(camera, time, actors, meshes, elevation, grade = null, rider = null) {
  const [ex, , ez] = camera.eye;
  const models = [], batches = new Map();
  const planes=camera.vp?frustumPlanes(camera.vp,trafficPlanes):null;
  const bounds={low:[0,0,0],high:[0,0,0]};
  for (const actor of trafficCandidates(actors,time,ex,ez,queryDistance)) {
    const {detailDistance,fadeDistance,drawDistance}=actor.pedalModel?commuteRules.cycleRender:
      actor.timetable?commuteRules.motorRender:londonTraffic.render;
    const pose = cachedTrafficPosition(actor, time);
    if (!pose || pose.opacity <= 0) continue;
    const { frame, point } = pose;
    const dx = point[0] - ex, dz = point[2] - ez, distanceSq = dx * dx + dz * dz;
    if (distanceSq >= drawDistance * drawDistance) continue;
    const x=point[0], z=point[2], y=point[1]+elevation(x,z,frame.f);
    if (planes) {
      const radius = Math.hypot(actor.halfL, actor.halfW);
      const {low,high}=bounds;
      low[0]=x-radius; low[1]=y-.1; low[2]=z-radius;
      high[0]=x+radius; high[1]=y+(actor.height??3.8); high[2]=z+radius;
      if (!seesBounds(planes,bounds)) continue;
    }
    const renderPoint = [x,y,z];
    const heading = Math.atan2(frame.f[2] * actor.direction, frame.f[0] * actor.direction);
    const transform = placement(renderPoint, 0, -heading, grade ? Math.atan(grade(renderPoint, heading)) : 0);
    const close=pose.pedal?actor.pedalModel:actor.model;
    const distance=Math.sqrt(distanceSq);
    const lod=pose.signal ? null : actor.lodModel;
    const detail=lod && lod!==close ? clamp((distance-detailDistance)/(detailDistance*.35),0,1) : 0;
    const mesh = meshes.get(pose.signal ? actor.signal : detail===1 ? lod : close);
    const rangeOpacity = clamp((drawDistance - distance) / (drawDistance - fadeDistance), 0, 1);
    if (!batches.has(mesh)) batches.set(mesh, []);
    const opacity=Math.min(pose.opacity,rangeOpacity);
    const blend=detail*detail*(3-2*detail);
    batches.get(mesh).push([transform,opacity,detail===1 ? 1 : 1-blend]);
    if(detail>0 && detail<1) {
      const far=meshes.get(lod);
      if (!batches.has(far)) batches.set(far,[]);
      batches.get(far).push([transform,opacity,-blend]);
    }
    if(rider) cue(camera,rider,actor,pose,renderPoint,time,distance,opacity,meshes,batches);
  }
  return { models, batches };
}

// Submit the original ordered meshes and their independent opacity envelopes
// from one scene VAO. The affine last row is restored in the vertex stage.
export function createTrafficBatchDrawer(gl) {
  const extension=gl.getExtension('WEBGL_multi_draw');
  const capacity=32, matrices=new Float32Array(16*capacity);
  const counts=new Int32Array(capacity), offsets=new Int32Array(capacity);
  const starts=new Int32Array(capacity), copies=new Int32Array(capacity);
  return {
    vertex(source) {
      const enable=extension ? '#extension GL_ANGLE_multi_draw : require\n#define MULTI_TRAFFIC\n' : '';
      return source.replace('precision highp float;',enable+'#define TRAFFIC_INSTANCES\nprecision highp float;');
    },
    draw(batches,u) {
      let vao, used=0, n=0;
      function flush() {
        gl.uniformMatrix4fv(u.uVehicles,false,matrices,0,used*16);
        if(extension) {
          gl.uniform1iv(u.uFirst,starts,0,n);
          if(n===1) gl.drawElementsInstanced(gl.TRIANGLES,counts[0],gl.UNSIGNED_INT,offsets[0],copies[0]);
          else extension.multiDrawElementsInstancedWEBGL(gl.TRIANGLES,counts,0,gl.UNSIGNED_INT,offsets,0,copies,0,n);
        } else {
          for(let i=0;i<n;i++) {
            gl.uniform1i(u.uFirst,starts[i]);
            gl.drawElementsInstanced(gl.TRIANGLES,counts[i],gl.UNSIGNED_INT,offsets[i],copies[i]);
          }
        }
        n=used=0;
      }
      for(const [mesh,instances] of batches) {
        if(vao!==mesh.vao) {
          if(n) flush();
          vao=mesh.vao;
          gl.bindVertexArray(vao);
        }
        let i=0;
        while(i<instances.length) {
          if(used===capacity) flush();
          const count=Math.min(instances.length-i,capacity-used);
          counts[n]=mesh.count; offsets[n]=mesh.offset;
          starts[n]=used; copies[n++]=count;
          for(let end=i+count;i<end;i++) {
            const item=instances[i], at=16*used++;
            matrices.set(item[0],at);
            matrices[at+3]=item[1];
            matrices[at+7]=item[2]??1;
          }
        }
      }
      if(n) flush();
    },
  };
}
