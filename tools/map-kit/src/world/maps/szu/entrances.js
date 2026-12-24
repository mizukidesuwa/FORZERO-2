import { CITY_ASPHALT, ROAD_Y, TAU, clamp, mix, rgb } from '../../../core/math.js';
import { szuEntrances, szuWestMedian, szuGateGround as style } from '../../../data/map-assets.js';
import { createPavingSurface } from '../../ground-paving.js';
import { campusFixtures, campusFootprint, courseFrame, lotPart, lotPoint, citySolid, masonry,
  road, pavement, plate, scenery, foliage } from '../../geometry.js';
import { emitCampusEntrance, emitCampusPortal, emitGatePalm, emitPlantedMedian } from '../../assets/index.js';
import { signCanvas } from '../../../core/canvas.js';
import { campusGates, canghaiGates, cityLinks, roads } from './layout.js';

// The two tight turns at Baishi and the small west gate put the actual threshold
// slightly inside the survey anchor. Render and query the same local frame.
export const entrances = [...campusGates, ...canghaiGates].map(gate => {
  const spec = szuEntrances[gate.name];
  let [x, z] = gate.xy, [fx, , fz] = gate.facing;
  if (spec.setback) {
    const link = roads.find(path => path.rows.at(-1).p[0] === x && path.rows.at(-1).p[2] === z);
    const frame = courseFrame(link, link.length - spec.setback);
    [x, , z] = frame.p;
    [fx, , fz] = frame.f;
  }
  if (spec.offset) { x += spec.offset[0]; z += spec.offset[1]; }
  const frame = campusFootprint(x, z, 0, 0, Math.atan2(fx, fz));
  const [width, depth, v] = spec.apron;
  const apron = { ...lotPart(frame, 0, v, width, depth, 0), name: gate.name };
  return { name: gate.name, frame, apron, walk: gate.walk, spec };
});

// Group actual shared path nodes, including T-junctions where one path
// continues through the other. Leave the original hill subdivisions intact.
export function campusJunctions(onHill) {
  const nodes = new Map();
  for (const path of roads) for (const {p:[x,,z],distance} of path.rows) {
    const key = Math.round(100*x)+'/'+Math.round(100*z);
    let node = nodes.get(key);
    if (!node) nodes.set(key, node = {x,z,arms:[]});
    node.arms.push({path,distance});
  }
  return [...nodes.values()].filter(({x,z,arms})=>arms.length>1 && !onHill(x,z));
}

const { west } = style;
const { sections, fork } = szuWestMedian;

export function nearWestMedian(x,z) {
  return x < west.right && z >= sections[0][0] && z <= sections.at(-1)[0];
}

function finishWestFork(cover) {
  const {x,z,nose,tip}=fork;
  const axis=t=>[mix(x,tip[0],t), mix(z,tip[1],t)];
  const edge=(side,t)=>[axis(t)[0]+side*(1-t)*.95,ROAD_Y+.008,axis(t)[1]];
  const ink='#e1dfc7';
  // End both footways on a single semicircle, then widen the tarmac
  // around it. The first and last points run inside the existing roads.
  for (let i=0;i<8;i++) {
    const arc=j=>[x+nose*Math.cos(j*Math.PI/8),z+nose*Math.sin(j*Math.PI/8)];
    const a=arc(i), b=arc(i+1);
    cover(road,[a,b,[b[0],z+4],[a[0],z+4]],style.asphalt);
    cover(pavement,[[x,z],a,b],style.paving);
  }
  for (const s of [-1,1]) {
    const strip=(t,offset)=>{const p=edge(s,t);p[0]+=s*offset;return p;};
    masonry.quad(strip(.15,0),strip(.15,.1),strip(1,.1),strip(1,0),ink);
  }
  for (const t of [.21,.36,.51,.66,.81]) {
    const l=edge(-1,t), r=edge(1,t);
    masonry.quad(l,r,[r[0],r[1],r[2]+.17],[l[0],l[1],l[2]+.17],ink);
  }
}

function drawWestMedian(surface) {
  emitPlantedMedian(szuWestMedian,{
    scenery, foliage, footprint:(...args)=>citySolid.push(campusFootprint(...args)),
  });
  for(let i=1;i<sections.length;i++) {
    const [z,l,r]=sections[i-1], [end,a,b]=sections[i];
    // Reserve the full divider before either road submits its surface.
    surface(pavement,[[l,z],[r,z],[b,end],[a,end]],CITY_ASPHALT,style.paving);
    if (i===1 || i===sections.length-1) continue;
    for(const side of [-1,1]) {
      const x=(side<0?l:r)+side*.23, u=(side<0?a:b)+side*.23;
      const y=ROAD_Y+.007;
      masonry.quad([x-.045,y,z],[x+.045,y,z],[u+.045,y,end],[u-.045,y,end],'#e1e0c9');
    }
  }
}

export function drawEntrances(treeBed) {
  const labels = new Map();
  for (const { frame, spec, name } of entrances) {
    const point = (u,y,v) => lotPoint(frame,u,y,v);
    const solid = (u,v,w,d,h) => campusFixtures.push(lotPart(frame,u,v,w,d,h));
    const plaque = (text,u,y,v,w,h,reverse,vertical) => {
      const granite = text === '深圳大学' && spec.form === 'west';
      const dark = !vertical && !granite;
      const face = dark || granite ? spec.accent : '#eee9da';
      const key = [text, face, vertical].join('/');
      if (!labels.has(key)) labels.set(key, signCanvas(vertical?128:448,vertical?448:144,(ctx,width,height) => {
        ctx.fillStyle = face;
        ctx.fillRect(0,0,width,height);
        ctx.fillStyle = dark ? '#fff6dc' : '#292b28';
        ctx.textAlign = 'center';
        ctx.textBaseline = 'middle';
        ctx.font = 'bold 92px KaiTi, STKaiti, "Microsoft YaHei", serif';
        if (vertical) [...text].forEach((ch,i) => ctx.fillText(ch,width/2,(i+.5)*height/text.length));
        else ctx.fillText(text,width/2,height*.53);
      }));
      plate(labels.get(key),point(u,y,v),w,h,frame.yaw+(reverse?Math.PI:0));
    };
    if (spec.form === 'portal') {
      const [x,,z] = point(0,0,-.41);
      emitCampusPortal({x,z,yaw:frame.yaw},{scenery,footprint:(...args)=>campusFixtures.push(campusFootprint(...args))});
    }
    emitCampusEntrance({...spec,name,point,yaw:frame.yaw},{scenery,foliage,solid,plaque});
    if (spec.form === 'west') {
      for (const [u,v,height] of [[-11,-6.4,4.25],[-16,-6.4,4.85],[10,1.5,4.25],[14,2.6,4.85]]) {
        const [x,,z] = point(u,0,v);
        treeBed(x,z,frame.yaw);
        emitGatePalm({point,u,v,height},{scenery,foliage,solid});
      }
    }
  }
}
function distanceToEntrance(x, z) {
  let distance = Math.hypot(Math.max(west.left - x, 0, x - west.right), Math.max(west.north - z, 0, z - west.south));
  for (const { frame } of entrances) {
    const dx = x - frame.x, dz = z - frame.z;
    if (Math.abs(dx) < distance && Math.abs(dz) < distance) distance = Math.min(distance, Math.hypot(dx, dz));
  }
  return distance;
}

export function inGateMouth(x, z) {
  return entrances.some(({ apron }) => {
    const dx = x - apron.x, dz = z - apron.z;
    return Math.abs(dx * apron.c - dz * apron.s) < apron.w / 2 &&
      Math.abs(dx * apron.s + dz * apron.c) < apron.depth / 2 + 1;
  });
}

// Keep the original ribbon tessellation outside the entrances, including hill
// subdivision. At a junction the driveway takes precedence over every sidewalk.
export function createEntranceGround(junctions) {
  const surface = createPavingSurface(), walks = [], asphaltSpans = [];
  drawWestMedian(surface);
  const streetColor = rgb(style.asphalt);
  function clipped(x,z) {
    return distanceToEntrance(x,z) <= style.radius || junctions.some(j =>
      (x-j.x)**2+(z-j.z)**2 < style.junctionRadius**2);
  }
  function cover(mesh, points, color) {
    const start = mesh.vertices.length, from = mesh.indices.length;
    surface(mesh, points, CITY_ASPHALT, color);
    if (mesh !== road || mesh.indices.length === from) return;
    // The clipped road no longer sits on a hidden sheet of pavement. Index
    // its exposed triangles as hard ground, including the rounded corners.
    const last = asphaltSpans.at(-1);
    if (last?.to === from) last.to = mesh.indices.length;
    else asphaltSpans.push({ mesh, from, to: mesh.indices.length });
    if (color === style.asphalt) return;
    const vertices = mesh.vertices;
    for (let i = start; i < vertices.length; i += 11) {
      const distance = distanceToEntrance(vertices[i], vertices[i + 2]);
      const t = clamp((distance - style.blendStart) / (style.blendEnd - style.blendStart), 0, 1);
      vertices[i + 1] = mix(CITY_ASPHALT, color===style.campusAsphalt ? ROAD_Y : ROAD_Y+style.walkLift, t);
      for (let j = 0; j < 3; j++) vertices[i + 6 + j] = mix(streetColor[j], vertices[i + 6 + j], t);
    }
  }
  function submit(mesh, corners, color) {
    const points = corners.map(([x, , z]) => [x, z]);
    if (mesh === pavement) walks.push({ points, color });
    else cover(road, points, color);
  }
  const sink = mesh => ({
    quad(a, b, c, d, color) {
      if (!clipped((a[0] + c[0]) / 2, (a[2] + c[2]) / 2)) {
        mesh.quad(a, b, c, d, color);
      } else submit(mesh, [a, b, c, d], color);
    },
    triangle(a, b, c, color) {
      if (!clipped(a[0], a[2])) mesh.triangle(a, b, c, color);
      else submit(mesh, [a, b, c], color);
    },
  });

  function finish() {
    // At a shared end point the two paths have different tangents. Both
    // stop at their own perpendicular, leaving a wedge towards the centre.
    const joints = new Map();
    for (const path of [...roads, ...cityLinks.map(link => link.path)]) {
      for (const {p:[x,,z]} of [path.rows[0], path.rows.at(-1)]) {
        if (!clipped(x,z)) continue;
        const key = x + '/' + z, width = joints.get(key);
        if (width) {
          const radius = Math.min(path.width, width);
          cover(road, Array.from({length:16}, (_,i) =>
            [x + radius * Math.cos(i*TAU/16), z + radius * Math.sin(i*TAU/16)]), style.campusAsphalt);
        }
        joints.set(key, path.width);
      }
    }
    // Join the asphalt to each kerb where the old verge tapered to a point.
    for (let i=2;i<sections.length-1;i++) {
      const [z,l,r]=sections[i-1], [end,a,b]=sections[i];
      cover(road,[[l-1,z],[r+1,z],[b+1,end],[a-1,end]],style.asphalt);
    }
    // Round off the transition into the tree pocket, past the last kerb.
    const [z,l,r]=sections[1];
    cover(pavement,[[l,z],[r+1,z],[-112.28,-121],[-115.65,-121]],style.paving);
    finishWestFork(cover);
    const southWalk = [];
    for (const { frame, apron, walk } of entrances) {
      const w = apron.w / 2, d = apron.depth / 2, bevel = Math.min(1.6, d / 3);
      const plan = (lot, u, v) => {
        const [x, , z] = lotPoint(lot, u, 0, v);
        return [x, z];
      };
      const corners = [];
      for (const [a,b] of [[-1,-1],[1,-1],[1,1],[-1,1]]) {
        const pair = [plan(apron, a * (w - bevel), b * d), plan(apron, a * w, b * (d - bevel))];
        corners.push(...(a === b ? pair.reverse() : pair));
      }
      cover(pavement, corners, style.stone);
      if (walk) cover(pavement, [plan(frame,-2,-walk[0]),plan(frame,2,-walk[0]),
        plan(frame,2,walk[1]),plan(frame,-2,walk[1])], style.paving);
      if (walk && frame.c > 0) {
        southWalk.push([plan(frame, 0, walk[1] - 2.2), plan(frame, 0, walk[1])]);
      }
    }
    // Join the outer ends of the two southern pedestrian approaches.
    for (let i=1; i<southWalk.length; i++) {
      const a=southWalk[i-1], b=southWalk[i];
      cover(pavement,[a[0],a[1],b[1],b[0]],style.paving);
    }
    for (const {points,color} of walks) cover(pavement, points, color);
  }
  return { road: sink(road), pavement: sink(pavement), finish, asphaltSpans };
}
