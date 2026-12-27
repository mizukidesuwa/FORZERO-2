// @ts-check
import { add, cross, multiply, normalize, placement, scale, subtract, transform } from '../core/math.js';
import { trailKit as kit, trailRiderArt } from '../data/rider-skin-trail.js';

/** @typedef {import('../core/shape.js').Shape} Shape */
/** @typedef {number[]} Vec */
/** @typedef {string | ((segment: number, side: number) => string)} PanelColors */

// A clipped rectangle in plan leaves a broad, flat front to the jaw and jersey.
const outline = [[1,.56],[.56,1],[-.60,1],[-1,.53],[-1,-.53],[-.60,-1],[.56,-1],[1,-.56]];

/** @param {Shape} mesh @param {Vec} a @param {Vec} b @param {Vec} c @param {Vec} d @param {string} color */
function panel(mesh, a, b, c, d, color) {
  mesh.quad(a, b, c, d, color, normalize(cross(subtract(b, a), subtract(d, a))));
}

/** @param {Shape} mesh @param {Vec[]} ring @param {string} color */
function lid(mesh, ring, color) {
  const n = normalize(cross(subtract(ring[1], ring[0]), subtract(ring[2], ring[0])));
  for (let i = 1; i < ring.length - 1; i++) mesh.triangle(ring[0], ring[i], ring[i + 1], color, n);
}

/** Each row holds the centre x/y, depth, half-width and fore/aft slope of one section.
 * @param {Shape} mesh @param {number[][]} rows @param {PanelColors} colors
 * @param {(p: Vec) => Vec} [place] */
function cutBlock(mesh, rows, colors, place = p => p) {
  const rings = rows.map(([x,y,depth,width,tilt]) =>
    outline.map(([u,v]) => place([x + u * depth, y + u * tilt, v * width])));
  const color = (/** @type {number} */ j, /** @type {number} */ i) =>
    typeof colors === 'string' ? colors : colors(j, i);
  for (let j = 1; j < rings.length; j++) {
    const low = rings[j - 1], high = rings[j];
    for (let i = 0; i < low.length; i++) {
      const next = (i + 1) % low.length;
      panel(mesh, low[i], high[i], high[next], low[next], color(j - 1, i));
    }
  }
  lid(mesh, rings[0], color(0, 0));
  lid(mesh, [...rings[rings.length - 1]].reverse(), color(rows.length - 2, 0));
}

const tiltCos = Math.cos(trailRiderArt.headPitch), tiltSin = Math.sin(trailRiderArt.headPitch);

/** @param {Shape} mesh @param {Vec} [center] */
export function emitTrailHead(mesh,center=trailRiderArt.headCenter) {
  /** @param {Vec} p @returns {Vec} */
  function headPoint([x,y,z]) {
    return [center[0] + x * tiltCos - y * tiltSin, center[1] + x * tiltSin + y * tiltCos, center[2] + z];
  }
  // Wrap the lens around both temples, sharing the cheek and brow edges.
  cutBlock(mesh, [
    [.017,-.118,.067,.074,-.009], [.009,-.083,.099,.104,-.004],
    [.008,-.049,.112,.111,-.006], [.005,.020,.118,.114,.006],
    [-.003,.065,.097,.103,.008],
  ], (j,i) => j === 2 && (i === 0 || i >= 6) ? kit.vent : kit.skin, headPoint);

  // Cross-sections run from the low nape to the brow. Two open slots interrupt the crown.
  const stations = [
    [-.149,.072,-.010,.058], [-.091,.133,.010,.130],
    [.028,.143,.036,.153], [.111,.123,.044,.118], [.140,.091,.040,.077],
  ];
  const crown = [[-1,0],[-.80,.58],[-.49,.91],[-.24,.97],[0,1],
    [.24,.97],[.49,.91],[.80,.58],[1,0]];
  const roof = stations.map(([x,w,edge,top]) => crown.map(([z,h]) => headPoint([x, edge + (top - edge) * h, z * w])));
  const outer = roof.length - 1, across = crown.length - 1;
  for (let j = 0; j < outer; j++) for (let i = 0; i < across; i++) {
    const a = roof[j][i], b = roof[j][i + 1], c = roof[j + 1][i + 1], d = roof[j + 1][i];
    const vent = (j === 1 || j === 2) && (i === 2 || i === 5);
    if (vent) {
      const floor = [a,b,c,d].map(p => add(p, [0,-.016,0]));
      panel(mesh, floor[0], floor[1], floor[2], floor[3], kit.vent);
      panel(mesh, a, floor[0], floor[3], d, kit.liner);
      panel(mesh, b, c, floor[2], floor[1], kit.liner);
      if (j === 1) panel(mesh, a, b, floor[1], floor[0], kit.liner);
      if (j === 2) panel(mesh, d, floor[3], floor[2], c, kit.liner);
    } else {
      const paint = i === 1 || i === 6 ? kit.stripe : i === 0 || i === 7 ? kit.shell : kit.crown;
      panel(mesh, a, b, c, d, paint);
    }
  }
  // Closed end plates, fitted foam at the rim and a short two-plane peak.
  lid(mesh, [...roof[0]].reverse(), kit.inset);
  lid(mesh, roof[outer], kit.shell);
  const rim = [...roof.map(s => s[0]), ...roof.map(s => s[across]).reverse()];
  const lip = rim.map(p => [p[0],p[1] - .014,p[2] * .985]);
  for (let i = 0; i < rim.length; i++) {
    const k = (i + 1) % rim.length;
    panel(mesh, rim[i], rim[k], lip[k], lip[i], kit.liner);
  }
  lid(mesh, lip, kit.liner);
  for (const side of [-1,1]) {
    const points = [[.080,.065,.120],[.157,.040,.125],[.207,.040,.079],
      [.213,.055,0],[.098,.086,0]];
    const top = points.map(([x,y,z]) => headPoint([x,y,side*z]));
    const bottom = points.map(([x,y,z]) => headPoint([x,y-.012,side*z]));
    if (side < 0) { top.reverse(); bottom.reverse(); }
    lid(mesh, top, kit.shell);
    lid(mesh, [...bottom].reverse(), kit.liner);
    for (let i = 0; i < top.length; i++) {
      const k = (i + 1) % top.length;
      panel(mesh, top[i], bottom[i], bottom[k], top[k], kit.shell);
    }
    // The two arms of the chin strap share a point tucked under the jaw.
    const strap = (/** @type {number} */ x, /** @type {number} */ y, /** @type {number} */ w) => headPoint([x,y,side*w]);
    const joint = strap(-.002,-.074,.110), behind = strap(-.021,-.077,.108);
    const ribbon = (/** @type {Vec[]} */ pts) => {
      if (side > 0) pts.reverse();
      panel(mesh, pts[0],pts[1],pts[2],pts[3],kit.liner);
    };
    ribbon([strap(.039,.045,.119), joint, behind, strap(.020,.044,.121)]);
    ribbon([strap(-.095,.021,.110), strap(-.077,.019,.115), joint, behind]);
  }
}

const {waist,seatedPitch} = trailRiderArt;
const torsoPoses = new Map(Object.entries(seatedPitch).map(([kind,angle]) =>
  [kind,multiply(placement(waist,0,0,angle),placement(scale(waist,-1)))]));

/** @param {string} kind */
export function seatedTorso(kind) { return torsoPoses.get(kind); }

/** @param {Shape} mesh @param {Shape} [headMesh] @param {Float32Array} [torso] */
export function emitTrailBody(mesh, headMesh=mesh, torso) {
  /** @param {Vec} p */
  const place = p => torso ? transform(torso,p) : p;
  cutBlock(mesh, [
    [-.244,.935,.094,.131,-.010], [-.218,.986,.135,.162,-.019], [-.184,1.056,.112,.143,-.018],
  ], kit.shorts);
  cutBlock(mesh, [
    [-.192,1.015,.128,.154,-.022], [-.184,1.052,.139,.158,-.025],
    [-.096,1.178,.139,.174,-.030], [.012,1.279,.136,.196,-.038],
    [.051,1.334,.118,.181,-.039], [.078,1.345,.063,.082,-.025],
  ], (j,i) => {
    if (j === 0) return kit.hem;
    if (j >= 3) return kit.yoke;
    return i === 1 || i === 5 ? kit.flank : kit.jersey;
  },place);
  cutBlock(mesh, [[.076,1.330,.053,.061,-.024],[.141,1.433,.053,.056,-.021]], kit.skin,place);
  emitTrailHead(headMesh,place(trailRiderArt.headCenter));
}

const sides = 7;
const corners = Array.from({ length: sides }, (_,i) => {
  const a = 2 * Math.PI * i / sides;
  return [Math.cos(a), Math.sin(a)];
});

/**
 * Build seven-sided limbs with one shared cross-section at every elbow and knee.
 * Different radii at the same joint form an exposed cuff around the smaller limb.
 * A pose stream may reset the same workspace when the next pose begins.
 * @param {boolean} [stream] Use the bounded face-normal path for Float32 pose vertices.
 * @returns {{ append: import('./skin-animation.js').SkinTube, draw: (mesh: Shape) => void, reset: () => void }}
 */
export function createTrailTubes(stream=false) {
  /** @typedef {{ from: Vec, to: Vec, axis: Vec, startRadius: number, endRadius: number, color: string }} Link */
  /** @type {Map<string, {links:Link[], count:number}>} */
  const chains = new Map();
  // A panel only needs two rings at a time. Keep all arithmetic in
  // binary64 until the receiving mesh copies the vertices.
  const points = () => Array.from({length:sides}, () => [0,0,0]);
  const directions = points(), first = points(), second = points();
  const backwards = first.slice().reverse();
  const u = [0,0,0], v = [0,0,0], axis = [0,0,0], normal = [0,0,0];
  const up = [0,1,0], front = [0,0,1];
  /** @param {Vec} link @param {Vec} [next] */
  const ringDirections = (link,next) => {
    const direction = next ? unit(axis, link[0]+next[0], link[1]+next[1], link[2]+next[2]) : link;
    crossInto(u,direction,Math.abs(direction[2]) > .9 ? up : front);
    unit(u,u[0],u[1],u[2]);
    crossInto(v,direction,u);
    for (let i=0; i<sides; i++) {
      const dir=directions[i], c=corners[i][0], s=corners[i][1];
      dir[0]=u[0]*c+v[0]*s;
      dir[1]=u[1]*c+v[1]*s;
      dir[2]=u[2]*c+v[2]*s;
    }
  };
  /** @param {Vec[]} out @param {Vec} p @param {number} radius */
  const ring = (out,p,radius) => {
    for (let i=0; i<sides; i++) {
      const q=out[i], d=directions[i];
      q[0]=p[0]+d[0]*radius;
      q[1]=p[1]+d[1]*radius;
      q[2]=p[2]+d[2]*radius;
    }
  };
  /** @param {Shape} mesh @param {Vec[]} a @param {Vec[]} b @param {string} color */
  const join = (mesh,a,b,color) => {
    for (let i=0; i<sides; i++) {
      const k = (i+1) % sides;
      const p=a[i], q=a[k], r=b[i];
      const x=q[0]-p[0], y=q[1]-p[1], z=q[2]-p[2];
      const dx=r[0]-p[0], dy=r[1]-p[1], dz=r[2]-p[2];
      const nx=y*dz-z*dy, ny=z*dx-x*dz, nz=x*dy-y*dx;
      if (stream) {
        const inv=1/Math.max(Math.sqrt(nx*nx+ny*ny+nz*nz),1e-8);
        normal[0]=nx*inv; normal[1]=ny*inv; normal[2]=nz*inv;
      } else unit(normal,nx,ny,nz);
      mesh.quad(p,q,b[k],r,color,normal);
    }
  };

  return {
    reset() {
      for (const chain of chains.values()) chain.count = 0;
    },
    append(_mesh, from, to, startRadius, endRadius, color, part) {
      const key = part.role;
      if (!key) return;
      let chain = chains.get(key);
      if (!chain) { chain = { links:[],count:0 }; chains.set(key,chain); }
      const link=chain.links[chain.count++] ??= { from, to, axis:[0,0,0], startRadius, endRadius, color };
      link.from=from; link.to=to;
      link.startRadius=startRadius; link.endRadius=endRadius; link.color=color;
      unit(link.axis,to[0]-from[0],to[1]-from[1],to[2]-from[2]);
    },
    draw(mesh) {
      for (const {links,count} of chains.values()) {
        if (!count) continue;
        let start = first;
        ringDirections(links[0].axis);
        ring(start,links[0].from,links[0].startRadius);
        lid(mesh,backwards,links[0].color);
        for (let i=0; i<count; i++) {
          const link = links[i], next = i+1<count ? links[i+1] : null;
          ringDirections(link.axis,next?.axis);
          const end = start===first ? second : first;
          ring(end,link.to,link.endRadius);
          join(mesh,start,end,link.color);
          if (!next) {
            lid(mesh,end,link.color);
          } else if (next.startRadius === link.endRadius) {
            start = end;
          } else {
            ring(start,link.to,next.startRadius);
            join(mesh,end,start,link.endRadius > next.startRadius ? link.color : next.color);
          }
        }
      }
    },
  };
}

/** @param {Vec} out @param {number} x @param {number} y @param {number} z */
function unit(out,x,y,z) {
  const s=1/Math.max(Math.hypot(x,y,z),1e-8);
  out[0]=x*s; out[1]=y*s; out[2]=z*s;
  return out;
}

/** @param {Vec} out @param {Vec} a @param {Vec} b */
function crossInto(out,a,b) {
  out[0]=a[1]*b[2]-a[2]*b[1];
  out[1]=a[2]*b[0]-a[0]*b[2];
  out[2]=a[0]*b[1]-a[1]*b[0];
}
