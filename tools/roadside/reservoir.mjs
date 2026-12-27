// Finish the official reservoir scenery after collision and prop placement.
// Nothing here registers a solid, a lamp or a tree site with the simulation.
import { courseFrame, offsetVertex } from '../map-kit/src/world/geometry.js';
import { cross, normalize, subtract, tint } from '../map-kit/src/core/math.js';
import { Shape } from '../map-kit/src/core/shape.js';
import { emitCliffOutcrop, emitGraniteValveHouse } from '../map-kit/src/world/assets/mountain-scenery.js';
import { emitAzaleaBed, emitReedClump, emitSedgeBank, emitWoodlandFloor } from '../map-kit/src/world/assets/trees.js';

// Dressed granite along a level crest. Cross sections share their end
// points, so the gutter, flags and narrow coping all turn with the road.
function stoneWalk(lane, from, to, wall, ground, mesh) {
  const apron = lane.halfWidth - .04; // tuck under the elevated road edge
  const count = Math.ceil((to - from) / 1.65);
  const pitch = (to - from) / count;
  const stone = ['#b4aa95', '#ada691', '#b2a993', '#b7ae9b', '#aea694'];
  for (const flank of [-1, 1]) {
    function corner(at, offset) {
      const p = offsetVertex(courseFrame(lane.path, at), offset * flank, 0);
      p[1] = ground(p[0],p[2]) + .034;
      return p;
    }
    function band(a, b, inside, outside, color) {
      const l = flank > 0 ? inside : outside, r = flank > 0 ? outside : inside;
      mesh.quad(corner(a,l), corner(a,r), corner(b,r), corner(b,l), color);
    }
    for (let i = 0; i < count; ++i) {
      const a = from + i * pitch, b = from + (i + 1) * pitch;
      const gutter = wall - .28;
      const slab = stone[(i * 3 + flank + 1) % stone.length];
      band(a, b, apron, apron + .12, '#837e70');
      band(a, b, apron + .12, apron + .36, '#c8bca4');
      band(a, b, apron + .36, apron + .4, '#988f7e');
      band(a, b - .026, apron + .4, gutter, slab);
      band(b - .026, b, apron + .4, gutter, tint(slab,.87));
      band(a, b, gutter, gutter + .06, '#938974');
      band(a, b, gutter + .06, gutter + .19, '#6f6b60');
      band(a, b, gutter + .19, wall + .16, '#89806c');
    }
  }
}

// Splayed blades bend back over a common root, below the upright cattails.
function rushes({x,y,z,yaw,size}, {foliage}) {
  for (let i = 0; i < 8; ++i) {
    const a = yaw + i*2.4, c = Math.cos(a), s = Math.sin(a);
    const point = (r,h,w) => [x + size*(c*r - s*w), y + size*h, z + size*(s*r + c*w)];
    const reach = .64 + .25*Math.sin(a*3), h = .72 - .38*reach + .16*Math.cos(a*5);
    const left = point(reach*.58,h,-.075), right = point(reach*.55,h+.06,.075);
    const root = point(.04,-.12,0);
    foliage.triangle(root, right, left, i%2 ? '#56743d' : '#728642');
    foliage.triangle(left, right, point(reach,h*.81,.03), i%2 ? '#899843' : '#aaa451');
  }
}

// Group the understorey in drifts. Leave gaps between them, especially on
// the water side where the next pair of chevrons silhouettes against the bay.
// Share the terrain fit and grass checks between the wild shore and
// the smaller planted beds around the waterworks cottages.
export function bankPlanting(provider, foliage) {
  const ground = provider.rideElevation;
  const grass = (x,z) => provider.inBounds(x,z) && provider.surfaceKindAt(x,z) === 'grass' &&
    !provider.waterHazardAt(x,z) && !provider.buildingAt(x,z,.55);
  const tuft = new Shape();
  function plant(emit, x, z, yaw, size, flowering=false) {
    if (!grass(x,z)) return;
    const y = ground(x,z);
    tuft.clearGeometry();
    emit({x,y:0,z,yaw,size,flowering}, {foliage:tuft});
    const v = tuft.vertices;
    const bush = emit === emitAzaleaBed;
    const mat = bush || emit === emitReedClump;
    const shade = .76 + .11*Math.sin(x*.74+z*.36);
    for (let i=0;i<v.length;i+=11) {
      if (!grass(v[i],v[i+2])) return;
      const h = ground(v[i],v[i+2]);
      if (Math.abs(h-y) > .4*size) return;
      // Each stem in a broad bed follows the bank. A fern has a single root.
      v[i+1] += mat ? h : y;
      if (v[i+7] > v[i+6]) {
        v[i+6] *= shade * (bush ? .85 : 1);
        v[i+7] *= shade;
        v[i+8] *= .96;
      }
    }
    const start = foliage.vertices.length/11;
    for (let i=0;i<v.length;i+=11)
      foliage.vertex(v.slice(i,i+3),v.slice(i+3,i+6),v.slice(i+6,i+9));
    for (const i of tuft.indices) foliage.indices.push(start+i);
  }

  return {grass,plant};
}

function verge(provider, lane, assets, {scenery, foliage}) {
  const ground = provider.rideElevation;
  const {grass,plant} = bankPlanting(provider,foliage);
  // Start beyond the exclusion around a grove's centre trunk. Use its
  // authored rotation so the two fronds don't repeat at the same compass bearing.
  for (const {id,x,z,radius,yaw} of assets) {
    if (id !== 'tree-grove') continue;
    for (const a of [yaw, yaw+2.4]) {
      const r = 1.5 + radius*.12;
      plant(emitWoodlandFloor,x+r*Math.cos(a),z+r*Math.sin(a),a,.83+.17*Math.cos(a));
    }
  }

  // Length along the coast, signed distance from its centre, spread, height.
  // Darker, taller masses on the inland side. Pale grasses on the exposed lip.
  const stands = [
    [4,-15,10,1.55], [8,-8,5,.78], [21,-12,9,1.28], [23,-8,5,.8],
    [39,-17,12,1.84], [42,-10,8,1.24], [48,-7.8,5,.81], [55,-12,8,1.65],
    [67,-8,5,.88], [78,-12,9,1.15], [92,-8,7,1.09], [99,-12,6,1.25],
    [8,10,7,.94], [19,8,6,.65], [29,14,8,1.15], [45,8,6,.62],
    [48,11,9,.98], [63,8,6,.68], [72,10,4,.71], [98,9,5,.76],
  ];
  for (const [at, offset, length, height] of stands) {
    const side = Math.sign(offset);
    for (let i=0; i<length; ++i) {
      const angle = i*2.4 + at;
      const f = courseFrame(lane.path, at + i - length*.5);
      const [x,,z] = offsetVertex(f,offset + side*1.15*Math.sin(angle),0);
      const yaw = Math.atan2(f.f[2],f.f[0]) + .4*Math.sin(angle);
      const size = height*(.85+.22*Math.cos(angle));
      if (i%3 === 0) plant(emitAzaleaBed,x,z,yaw,size);
      const reach = side*(1.2+.42*Math.sin(2*angle));
      plant(i%3 === 1 ? emitSedgeBank : emitWoodlandFloor,
        x-reach*f.side[0],z-reach*f.side[2],yaw+.35,size*.72);
    }
  }

  // Individually root the scrub on the steep faces. Stretching a whole
  // bed to fit a cut bank would pull its leaves several metres apart.
  const scrub = ['#436c47','#50794a','#456749','#6f883f','#436442'];
  for (const [x,z,length,yaw] of [
    [-26,161,12,.1], [-12,163,13,.2], [5,162,8,-.5], [-4,90,15,1.1],
    [-19,162,12,-.07], [-10,162,9,.24], [11,159,7,-.37],
    [4,99,9,.36], [15,108,9,.57], [18,123,8,-.5], [27,135,13,-.1],
    [-11,89,10,-.37], [-6,94,7,.35], [6,167,7,.2],
  ]) {
    for (let i=0; i<length; ++i) {
      const u = i-length*.5, v = 1.12*Math.sin(i*2.4);
      const tx = x+u*Math.cos(yaw)-v*Math.sin(yaw), tz = z+u*Math.sin(yaw)+v*Math.cos(yaw);
      const r = 1.68 + .59*Math.cos(i*2.18);
      if (!grass(tx,tz) || !grass(tx-r,tz) || !grass(tx+r,tz) ||
          !grass(tx,tz-r) || !grass(tx,tz+r)) continue;
      foliage.ellipsoid([tx,ground(tx,tz)+r*.13,tz], [r,r*.67,r*.85],
        scrub[i%scrub.length], 5,3,.26*Math.sin(i),-yaw);
      plant(emitWoodlandFloor,tx-.83,tz-.7,-yaw,r*.83);
    }
  }

  // Shallow granite shelves on traversable ground. The deeper skirt stays buried.
  const fit = ([x,h,z]) => [x,ground(x,z)+h,z];
  const rock = { triangle(a,b,c,color) {
    const u=fit(a), v=fit(b), w=fit(c);
    scenery.triangle(u,v,w,color,normalize(cross(subtract(v,u),subtract(w,u))));
  }};
  for (const [x,z,width,depth,yaw] of [
    [43,146,6,3.1,.1], [56,155,8,3,-.75], [67,169,5,4,.52],
    [37,161,4,2,-.2], [49,178,5,3,-.56], [58,188,3,1.5,.24],
  ]) {
    emitCliffOutcrop({x,z,width,depth,height:.17,yaw},{scenery:rock});
    for (let i=0; i<10; ++i) {
      const u = Math.cos(i*2.4)*width*.55, v = Math.sin(i*2.4)*depth*.5;
      const tx = x+u*Math.cos(yaw)+v*Math.sin(yaw), tz = z-u*Math.sin(yaw)+v*Math.cos(yaw);
      plant(i%3 ? emitWoodlandFloor : emitAzaleaBed, tx,tz,-yaw,1.17+.27*Math.sin(i));
    }
  }

  // Low shelves break the shoreline in the sheltered coves. Leave stretches
  // of open bank between the taller reeds, especially below the turn signs.
  for (const [at, offset, width, yaw] of [
    [63,24,3.3,.4], [67,22,2.4,.5], [75,20,4.7,.35],
    [82,18,2.4,.16], [96,16,3.2,.04], [102,16,1.7,-.14],
    [117,15,3.7,-.23], [123,17,2.1,-.05], [127,20,3.3,.17],
    [130,22,2.4,.04], [137,27,3.7,.16],
  ]) {
    const [x,,z] = offsetVertex(courseFrame(lane.path, at), offset, 0);
    emitCliffOutcrop({x,z,width,depth:width*.51,height:.15,yaw:-yaw},{scenery:rock});
    const bed = (emit, u, v, size) => plant(emit,
      x + u*Math.cos(yaw) - v*Math.sin(yaw), z + u*Math.sin(yaw) + v*Math.cos(yaw),
      yaw + 1.32*u + .78*v, size);
    bed(rushes, -.44*width, -.61, 1.12);
    bed(rushes, -.62*width, -.25, .74);
    bed(rushes, .69*width, .22, .69);
    if (width > 3) {
      bed(emitReedClump, .51*width, -.46, 1);
      bed(rushes, .15*width, -.94, 1.36);
    }
  }
}

export function dressReservoir({authoring, provider}, assets, sinks) {
  const crest = authoring.lanes.find(l => l.id === 'bowed-granite-dam');
  const coast = authoring.lanes.find(l => l.id === 'tai-tam-corniche');
  const ground = provider.rideElevation;
  stoneWalk(crest, 8, crest.path.length - 7, 5.85 - .55/2, ground, sinks.masonry);
  // Set the house on the solid stone apron behind the parapet.
  const frame = courseFrame(crest.path,54);
  const [x,,z] = offsetVertex(frame,-8.35,0);
  const yaw = -Math.atan2(frame.f[2],frame.f[0]);
  emitGraniteValveHouse({x,y:ground(frame.p[0],frame.p[2]),z,yaw}, {scenery:sinks.masonry});
  verge(provider,coast,assets,sinks);
}
