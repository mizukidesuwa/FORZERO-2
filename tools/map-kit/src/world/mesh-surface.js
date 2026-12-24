// @ts-check
import { ROAD_CELL, streetCell } from './spatial-grid.js';

/**
 * @typedef {{ x: number, y: number, z: number, dx: number, dz: number, ex: number, ez: number,
 * dy: number, ey: number, inverse: number, minX: number, maxX: number, minZ: number, maxZ: number,
 * hard: boolean }} SurfaceTriangle
 * @typedef {{ cells: Map<number, SurfaceTriangle[]>, largeFaces: SurfaceTriangle[] }} SurfaceIndex
 * @typedef {import('../core/mesh-channels.js').Channel} Channel
 * @typedef {{vertices: Float64Array, indices: Uint32Array, channels?: Channel[]}} PreparedGeometry
 * @typedef {{positions: Float64Array, offsets: Uint32Array | null, hardEnd: number, cells: Map<number, number[]>, largeFaces: number[]}} PreparedIndex
 * @typedef {{mesh:{vertices:ArrayLike<number>,indices:ArrayLike<number>},from:number,to:number}} SurfaceSpan
 * @typedef {{height:number,hard:boolean}} SurfaceHit
 * @typedef {{west:number,north:number,dx:number,dz:number,cols:number,rows:number,heights:Float64Array|Float32Array}} HeightGrid
 */

/** @type {readonly SurfaceTriangle[]} */
const noFaces = [];
/** @type {readonly number[]} */
const noOffsets = [];

/** @type {WeakMap<Float64Array | Channel, WeakMap<Uint32Array, {maxCellsPerFace: number, index: WeakRef<PreparedIndex>}>>} */
const preparedTerrain = new WeakMap();

/** Recognize the actual emitted pairs (NW, SW, SE), (NW, SE, NE).
 * Share a corner only when its coordinates agree exactly. Irregular
 * seams, missing faces and large-face ordering use the general index.
 * @param {SurfaceSpan} span @param {number} limit
 * @returns {HeightGrid | null} */
function heightGrid({mesh:{vertices:v,indices:ix},from,to},limit){
  if(to===from || (to-from)%6)return null;
  const a=ix[from]*11, west=v[a],north=v[a+2];
  const dx=v[ix[from+2]*11]-west,dz=v[ix[from+1]*11+2]-north;
  if(!(dx>0 && dz>0 && dx*dz>=.000001) ||
    (Math.ceil(dx/ROAD_CELL)+1)*(Math.ceil(dz/ROAD_CELL)+1)>limit)return null;
  let cols=1;
  while(from+cols*6<to && v[ix[from+cols*6]*11+2]===north)cols++;
  const rows=(to-from)/(cols*6);
  if(!Number.isInteger(rows))return null;
  // Only uniform, exactly representable steps qualify. Otherwise adjacent
  // cells may overlap by a rounding unit or have different determinants.
  for(let k=0;k<cols;k++)if((west+(k+1)*dx)-(west+k*dx)!==dx)return null;
  for(let j=0;j<rows;j++)if((north+(j+1)*dz)-(north+j*dz)!==dz)return null;
  const heights=new Float64Array((cols+1)*(rows+1));
  const corners=[0,cols+1,cols+2,0,cols+2,1];
  for(let j=0,i=from;j<rows;j++)for(let k=0;k<cols;k++){
    for(let p=0;p<6;p++,i++){
      const u=k+Number(p===2||p>=4),w=j+Number(p===1||p===2||p===4);
      const at=ix[i]*11,slot=j*(cols+1)+k+corners[p];
      if(!Object.is(v[at],west+u*dx)||!Object.is(v[at+2],north+w*dz))return null;
      const first=p===2 || (k===0 && p===1) || (j===0 && p===5) || (j===0 && k===0 && p===0);
      if(first)heights[slot]=v[at+1];
      else if(!Object.is(heights[slot],v[at+1]))return null;
    }
  }
  return {west,north,dx,dz,cols,rows,heights};
}

/** Freeze only the positions needed after generated scene buffers are released.
 * @param {SurfaceSpan[]} spans @param {number} limit
 * @returns {PreparedIndex | HeightGrid} */
export function indexSceneTerrain(spans,limit){
  const active=spans.filter(s=>s.to>s.from);
  if(active.length===1){
    const grid=heightGrid(active[0],limit);
    if(grid)return grid;
  }
  const positions=new Float64Array(active.reduce((n,s)=>n+s.to-s.from,0)*3);
  let cursor=0;
  for(const {mesh:{vertices:v,indices:ix},from,to} of active){
    for(let i=from;i<to;i++){
      const at=ix[i]*11;
      positions[cursor++]=v[at];positions[cursor++]=v[at+1];positions[cursor++]=v[at+2];
    }
  }
  return indexPacked(positions,null,limit,0);
}

/**
 * Borrowed terrain outlives the upload. A cell needs only offsets into its
 * immutable index stream, in draw order. Never use this for editable layers
 * whose vertices can be detached or reused as soon as the upload completes.
 * @param {PreparedGeometry} geometry @param {number} limit
 * @returns {PreparedIndex}
 */
function indexOffsets(geometry, limit) {
  const channel = geometry.channels?.[0];
  const v = channel?.values ?? geometry.vertices;
  const ix = geometry.indices.map(i => channel ? channel.ids[i]*3 : i*11);
  return indexPacked(v,ix,limit,0);
}

/** Paving layers disappear immediately after upload. Copy only upward-facing
 * XYZ triples in draw order, retaining the binary64 coordinates and the
 * exact boundary between hard patches and overlaid lawns.
 * @param {SurfaceSpan[]} asphalt @param {SurfaceSpan[]} lawns @returns {PreparedIndex}
 */
export function indexPaving(asphalt,lawns) {
  const spans = asphalt.concat(lawns);
  const capacity = spans.reduce((n,span)=>n+span.to-span.from,0)*3;
  const positions = new Float64Array(capacity);
  let end = 0, hardEnd = 0;
  for (let k=0; k<spans.length; k++) {
    const {mesh:{vertices:v,indices:ix},from,to} = spans[k];
    for (let i=from; i<to; i+=3) {
      const a=ix[i]*11, b=ix[i+1]*11, c=ix[i+2]*11;
      if (v[a+4]+v[b+4]+v[c+4] < .6) continue;
      positions[end++]=v[a]; positions[end++]=v[a+1]; positions[end++]=v[a+2];
      positions[end++]=v[b]; positions[end++]=v[b+1]; positions[end++]=v[b+2];
      positions[end++]=v[c]; positions[end++]=v[c+1]; positions[end++]=v[c+2];
    }
    if (k<asphalt.length) hardEnd=end;
  }
  return indexPacked(positions.subarray(0,end),null,Infinity,hardEnd);
}

/** @param {Float64Array} v @param {Uint32Array | null} ix
 * @param {number} limit @param {number} hardEnd @returns {PreparedIndex} */
function indexPacked(v,ix,limit,hardEnd) {
  /** @type {Map<number, number[]>} */
  const cells = new Map();
  const largeFaces = [];
  const end = ix ? ix.length : v.length;
  for (let i = 0; i < end; i += ix ? 3 : 9) {
    const a = ix ? ix[i] : i, b = ix ? ix[i+1] : i+3, c = ix ? ix[i+2] : i+6;
    const det = (v[b]-v[a])*(v[c+2]-v[a+2]) - (v[b+2]-v[a+2])*(v[c]-v[a]);
    if (Math.abs(det) < .000001) continue;
    const left = Math.floor(Math.min(v[a], v[b], v[c]) / ROAD_CELL);
    const right = Math.floor(Math.max(v[a], v[b], v[c]) / ROAD_CELL);
    const top = Math.floor(Math.min(v[a+2], v[b+2], v[c+2]) / ROAD_CELL);
    const bottom = Math.floor(Math.max(v[a+2], v[b+2], v[c+2]) / ROAD_CELL);
    if ((right-left+1) * (bottom-top+1) > limit) {
      largeFaces.push(i);
      continue;
    }
    for (let col = left; col <= right; col++) for (let row = top; row <= bottom; row++) {
      const key = streetCell(col * ROAD_CELL, row * ROAD_CELL);
      const bucket = cells.get(key);
      if (bucket) bucket.push(i);
      else cells.set(key, [i]);
    }
  }
  return {positions: v, offsets: ix, hardEnd, cells, largeFaces};
}

/**
 * Index a whole immutable terrain supplied by its scene producer. A different index
 * stream or grid policy needs its own pass even when the vertex storage is shared.
 * Idle maps can release their collision objects independently of the prepared mesh.
 * @param {PreparedGeometry} geometry
 * @param {number} maxCellsPerFace
 * @returns {PreparedIndex}
 */
export function preparedTerrainIndex(geometry, maxCellsPerFace) {
  const { indices } = geometry;
  const vertices = geometry.channels?.[0] ?? geometry.vertices;
  if (typeof WeakRef === 'undefined') {
    return indexOffsets(geometry, maxCellsPerFace);
  }
  let byIndices = preparedTerrain.get(vertices);
  if (!byIndices) preparedTerrain.set(vertices, byIndices = new WeakMap());
  const previous = byIndices.get(indices);
  if (previous?.maxCellsPerFace === maxCellsPerFace) {
    const cached = previous.index.deref();
    if (cached) return cached;
  }
  const index = indexOffsets(geometry, maxCellsPerFace);
  byIndices.set(indices, { maxCellsPerFace, index: new WeakRef(index) });
  return index;
}

/**
 * Index a range of triangles from the scene's actual mesh.
 * @param {{ vertices: ArrayLike<number>, indices: ArrayLike<number> }} mesh
 * @param {number} from
 * @param {number} to
 * @param {{ index?: SurfaceIndex, hard?: boolean, upwardOnly?: boolean, maxCellsPerFace?: number }} [options]
 * @returns {SurfaceIndex}
 */
export function indexSurfaceTriangles(mesh, from, to, {
  index = { cells: new Map(), largeFaces: [] }, hard = false, upwardOnly = false, maxCellsPerFace = Infinity,
} = {}) {
  const { vertices, indices } = mesh;
  for (let i = from; i < to; i += 3) {
    const a = indices[i] * 11, b = indices[i + 1] * 11, c = indices[i + 2] * 11;
    if (upwardOnly && vertices[a + 4] + vertices[b + 4] + vertices[c + 4] < .6) continue;
    const x = vertices[a], z = vertices[a + 2], y = vertices[a + 1];
    const bx = vertices[b], bz = vertices[b + 2], cx = vertices[c], cz = vertices[c + 2];
    const dx = bx - x, dz = bz - z, ex = cx - x, ez = cz - z;
    const det = dx * ez - dz * ex;
    if (Math.abs(det) < .000001) continue;
    const minX = Math.min(x, bx, cx), maxX = Math.max(x, bx, cx);
    const minZ = Math.min(z, bz, cz), maxZ = Math.max(z, bz, cz);
    const triangle = {
      x, z, y, dx, dz, ex, ez, dy: vertices[b + 1] - y, ey: vertices[c + 1] - y,
      inverse: 1 / det, minX, maxX, minZ, maxZ, hard,
    };
    const left = Math.floor(minX / ROAD_CELL), right = Math.floor(maxX / ROAD_CELL);
    const firstRow = Math.floor(minZ / ROAD_CELL), lastRow = Math.floor(maxZ / ROAD_CELL);
    // A map-sized base quad needs only one copy of each face.
    if ((right - left + 1) * (lastRow - firstRow + 1) > maxCellsPerFace) {
      index.largeFaces.push(triangle);
      continue;
    }
    for (let col = left; col <= right; col++) {
      for (let row = firstRow; row <= lastRow; row++) {
        const key = streetCell(col * ROAD_CELL, row * ROAD_CELL);
        let bucket = index.cells.get(key);
        if (!bucket) index.cells.set(key, bucket = []);
        bucket.push(triangle);
      }
    }
  }
  return index;
}

/**
 * @param {SurfaceIndex | PreparedIndex | HeightGrid | null | undefined} index
 * @param {number} x
 * @param {number} z
 * @param {SurfaceHit} [out] Caller-owned storage. Untouched on a miss.
 * @returns {SurfaceHit | null}
 */
export function sampleMeshSurface(index, x, z, out) {
  if (!index) return null;
  if ('heights' in index) return sampleGrid(index,x,z,out);
  if ('offsets' in index) return samplePrepared(index, x, z, out);
  const local = index.cells.get(streetCell(x, z)) ?? noFaces;
  const { largeFaces } = index, count = largeFaces.length + local.length;
  let top = -Infinity, hard = false;
  for (let i = 0; i < count; i++) {
    const face = i < largeFaces.length ? largeFaces[i] : local[i - largeFaces.length];
    if (x < face.minX || x > face.maxX || z < face.minZ || z > face.maxZ) continue;
    const dx = x - face.x, dz = z - face.z;
    const u = (dx * face.ez - dz * face.ex) * face.inverse;
    const v = (face.dx * dz - face.dz * dx) * face.inverse;
    if (u < -.00001 || v < -.00001 || u + v > 1.00001) continue;
    const height = face.y + u * face.dy + v * face.ey;
    if (height >= top - .00001) {
      top = height;
      hard = face.hard;
    }
  }
  return surfaceResult(top,hard,out);
}

/** Include both neighbours on cell edges. Retain the original winding,
 * subtraction order and last-hit rule, including the diagonal tolerance.
 * @param {HeightGrid} grid @param {number} x @param {number} z @param {SurfaceHit} [out] */
function sampleGrid({west,north,cols,rows,dx,dz,heights},x,z,out){
  const col=Math.floor((x-west)/dx),row=Math.floor((z-north)/dz);
  let top=-Infinity;
  for(let j=Math.max(0,row-1);j<=Math.min(rows-1,row+1);j++){
    const az=north+j*dz,bz=north+(j+1)*dz;
    if(z<az||z>bz)continue;
    for(let k=Math.max(0,col-1);k<=Math.min(cols-1,col+1);k++){
      const ax=west+k*dx,bx=west+(k+1)*dx;
      if(x<ax||x>bx)continue;
      const at=j*(cols+1)+k,y=heights[at];
      for(let t=0;t<2;t++){
        const ux=t?bx-ax:0,uz=bz-az,vx=bx-ax,vz=t?0:bz-az;
        const inverse=1/(ux*vz-uz*vx);
        const u=((x-ax)*vz-(z-az)*vx)*inverse,v=(ux*(z-az)-uz*(x-ax))*inverse;
        if(u<-.00001||v<-.00001||u+v>1.00001)continue;
        const h=y+u*(heights[at+cols+1+t]-y)+v*(heights[at+(t?1:cols+2)]-y);
        if(h>=top-.00001)top=h;
      }
    }
  }
  return surfaceResult(top,false,out);
}

/** @param {number} height @param {boolean} hard @param {SurfaceHit} [out] */
function surfaceResult(height,hard,out) {
  if (height===-Infinity) return null;
  if (!out) return {height,hard};
  out.height=height;
  out.hard=hard;
  return out;
}

/** Match the editable path's bounds, determinant cut, arithmetic order and
 * last-hit tie rule. Immutable terrain references its original indexed
 * vertices. Paving uses a consecutive stream of nine values per face.
 * @param {PreparedIndex} index @param {number} x @param {number} z @param {SurfaceHit} [out]
 */
function samplePrepared({positions: p, offsets: ix, cells, largeFaces, hardEnd}, x, z, out) {
  const local = cells.get(streetCell(x, z)) ?? noOffsets;
  const count = largeFaces.length + local.length;
  let top = -Infinity, hard = false;
  for (let j = 0; j < count; j++) {
    const i = j < largeFaces.length ? largeFaces[j] : local[j-largeFaces.length];
    const a = ix ? ix[i] : i, b = ix ? ix[i+1] : i+3, c = ix ? ix[i+2] : i+6;
    const ax = p[a], bx = p[b], cx = p[c];
    if (x < Math.min(ax,bx,cx) || x > Math.max(ax,bx,cx)) continue;
    const az = p[a+2], bz = p[b+2], cz = p[c+2];
    if (z < Math.min(az,bz,cz) || z > Math.max(az,bz,cz)) continue;
    const dx = bx-ax, dz = bz-az, ex = cx-ax, ez = cz-az;
    const det = dx*ez - dz*ex;
    const inverse = 1/det;
    const u = ((x-ax)*ez - (z-az)*ex)*inverse;
    const v = (dx*(z-az) - dz*(x-ax))*inverse;
    if (u < -.00001 || v < -.00001 || u+v > 1.00001) continue;
    const y = p[a+1], height = y + u*(p[b+1]-y) + v*(p[c+1]-y);
    if (height >= top - .00001) {
      top = height;
      hard = i < hardEnd;
    }
  }
  return surfaceResult(top,hard,out);
}
