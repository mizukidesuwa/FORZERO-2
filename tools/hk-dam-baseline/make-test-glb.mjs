// Generates a spec-compliant multi-material glTF 2.0 binary (.glb) roadside safety barrier
// for P1 external model verification (material + shadow + collision).
// Usage: node tools/hk-dam-baseline/make-test-glb.mjs

import fs from 'node:fs';
import path from 'node:path';

const OUT_PATH = path.resolve('assets/external/dam-roadblock.glb');

function srgbToLinear(c) {
  return Math.pow(Math.max(0, Math.min(1, c)), 2.2);
}

function hexToLinear(hex) {
  const v = parseInt(hex.slice(1), 16);
  return [
    srgbToLinear(((v >> 16) & 255) / 255),
    srgbToLinear(((v >> 8) & 255) / 255),
    srgbToLinear((v & 255) / 255),
  ];
}

class MeshBuilder {
  constructor() {
    this.positions = [];
    this.normals = [];
    this.colors = [];
    this.indices = [];
  }

  addBox(cx, cy, cz, sx, sy, sz, colorLin = [1, 1, 1]) {
    const hx = sx * 0.5, hy = sy * 0.5, hz = sz * 0.5;
    const faces = [
      // +X
      { n: [1, 0, 0], v: [[hx, -hy, hz], [hx, -hy, -hz], [hx, hy, -hz], [hx, hy, hz]] },
      // -X
      { n: [-1, 0, 0], v: [[-hx, -hy, -hz], [-hx, -hy, hz], [-hx, hy, hz], [-hx, hy, -hz]] },
      // +Y
      { n: [0, 1, 0], v: [[-hx, hy, hz], [hx, hy, hz], [hx, hy, -hz], [-hx, hy, -hz]] },
      // -Y
      { n: [0, -1, 0], v: [[-hx, -hy, -hz], [hx, -hy, -hz], [hx, -hy, hz], [-hx, -hy, hz]] },
      // +Z
      { n: [0, 0, 1], v: [[-hx, -hy, hz], [hx, -hy, hz], [hx, hy, hz], [-hx, hy, hz]] },
      // -Z
      { n: [0, 0, -1], v: [[hx, -hy, -hz], [-hx, -hy, -hz], [-hx, hy, -hz], [hx, hy, -hz]] },
    ];
    for (const f of faces) {
      const base = this.positions.length / 3;
      for (const [vx, vy, vz] of f.v) {
        this.positions.push(cx + vx, cy + vy, cz + vz);
        this.normals.push(f.n[0], f.n[1], f.n[2]);
        this.colors.push(colorLin[0], colorLin[1], colorLin[2]);
      }
      this.indices.push(base, base + 1, base + 2, base, base + 2, base + 3);
    }
  }

  addCylinderY(cx, y0, y1, cz, r, sides = 14, colorLin = [1, 1, 1]) {
    const baseSide = this.positions.length / 3;
    for (let i = 0; i <= sides; i++) {
      const a = (i / sides) * Math.PI * 2;
      const ca = Math.cos(a), sa = Math.sin(a);
      this.positions.push(cx + ca * r, y0, cz + sa * r);
      this.normals.push(ca, 0, sa);
      this.colors.push(colorLin[0], colorLin[1], colorLin[2]);
      this.positions.push(cx + ca * r, y1, cz + sa * r);
      this.normals.push(ca, 0, sa);
      this.colors.push(colorLin[0], colorLin[1], colorLin[2]);
    }
    for (let i = 0; i < sides; i++) {
      const a = baseSide + i * 2;
      this.indices.push(a, a + 2, a + 3, a, a + 3, a + 1);
    }
    // Top cap
    const topCenter = this.positions.length / 3;
    this.positions.push(cx, y1, cz);
    this.normals.push(0, 1, 0);
    this.colors.push(colorLin[0], colorLin[1], colorLin[2]);
    for (let i = 0; i < sides; i++) {
      const a0 = (i / sides) * Math.PI * 2;
      const a1 = ((i + 1) / sides) * Math.PI * 2;
      const v1 = this.positions.length / 3;
      this.positions.push(cx + Math.cos(a0) * r, y1, cz + Math.sin(a0) * r);
      this.normals.push(0, 1, 0);
      this.colors.push(colorLin[0], colorLin[1], colorLin[2]);
      const v2 = this.positions.length / 3;
      this.positions.push(cx + Math.cos(a1) * r, y1, cz + Math.sin(a1) * r);
      this.normals.push(0, 1, 0);
      this.colors.push(colorLin[0], colorLin[1], colorLin[2]);
      this.indices.push(topCenter, v2, v1);
    }
  }
}

// 1. Matte painted jersey concrete base + alternating hazard orange/white stripes (2.20m wide x 0.86m deep)
const paintedBase = new MeshBuilder();
const concreteCol = hexToLinear('#9aa0a2');
const orangeCol = hexToLinear('#e85c24');
const whiteCol = hexToLinear('#eef0ec');
paintedBase.addBox(0, 0.24, 0, 2.08, 0.34, 0.68, concreteCol);
paintedBase.addBox(0, 0.56, 0, 2.04, 0.32, 0.42, concreteCol);
// Hazard stripe board panels across front/back (7 alternating orange/white blocks)
const stripeCount = 7;
const totalW = 2.12;
const stripeW = totalW / stripeCount;
for (let i = 0; i < stripeCount; i++) {
  const sx = -totalW * 0.5 + (i + 0.5) * stripeW;
  const col = (i % 2 === 0) ? orangeCol : whiteCol;
  paintedBase.addBox(sx, 0.88, 0, stripeW - 0.008, 0.26, 0.14, col);
}

// 2. Brushed stainless steel upper rail frame & side stanchions (high metallic, low roughness)
const steelFrame = new MeshBuilder();
steelFrame.addBox(0, 1.12, 0, 2.18, 0.065, 0.065);
steelFrame.addBox(-1.04, 0.66, 0, 0.07, 0.96, 0.07);
steelFrame.addBox(1.04, 0.66, 0, 0.07, 0.96, 0.07);
steelFrame.addBox(0, 0.66, 0, 0.06, 0.96, 0.06);
// Diagonal steel braces on the sides
steelFrame.addBox(-1.04, 0.28, 0, 0.06, 0.07, 0.78);
steelFrame.addBox(1.04, 0.28, 0, 0.06, 0.07, 0.78);

// 3. Heavy dark vulcanized rubber stabilizer feet (matte, dark)
const rubberFeet = new MeshBuilder();
rubberFeet.addBox(-0.92, 0.05, 0, 0.32, 0.10, 0.86);
rubberFeet.addBox(0.92, 0.05, 0, 0.32, 0.10, 0.86);
rubberFeet.addBox(0.0, 0.045, 0, 0.42, 0.09, 0.76);

// 4. Amber reflective warning beacons on top corners
const beacons = new MeshBuilder();
beacons.addCylinderY(-0.96, 1.15, 1.28, 0, 0.065, 16);
beacons.addCylinderY(0.96, 1.15, 1.28, 0, 0.065, 16);

const parts = [
  {
    name: 'painted_hazard_barrier',
    mesh: paintedBase,
    useVertexColor: true,
    material: {
      name: 'matte_hazard_paint',
      pbrMetallicRoughness: {
        baseColorFactor: [1.0, 1.0, 1.0, 1.0],
        metallicFactor: 0.0,
        roughnessFactor: 0.82,
      },
    },
  },
  {
    name: 'brushed_steel_frame',
    mesh: steelFrame,
    useVertexColor: false,
    material: {
      name: 'brushed_steel',
      pbrMetallicRoughness: {
        baseColorFactor: [0.76, 0.80, 0.84, 1.0],
        metallicFactor: 0.92,
        roughnessFactor: 0.22,
      },
    },
  },
  {
    name: 'rubber_stabilizer_feet',
    mesh: rubberFeet,
    useVertexColor: false,
    material: {
      name: 'dark_rubber',
      pbrMetallicRoughness: {
        baseColorFactor: [0.06, 0.07, 0.08, 1.0],
        metallicFactor: 0.0,
        roughnessFactor: 0.92,
      },
    },
  },
  {
    name: 'amber_beacons',
    mesh: beacons,
    useVertexColor: false,
    material: {
      name: 'gloss_amber',
      pbrMetallicRoughness: {
        baseColorFactor: [0.95, 0.56, 0.05, 1.0],
        metallicFactor: 0.18,
        roughnessFactor: 0.16,
      },
    },
  },
];

// Pack binary buffer views & accessors
const chunks = [];
let binLen = 0;
function appendBuffer(typedArray) {
  const pad = (4 - (binLen % 4)) % 4;
  if (pad > 0) {
    chunks.push(Buffer.alloc(pad));
    binLen += pad;
  }
  const offset = binLen;
  const buf = Buffer.from(typedArray.buffer, typedArray.byteOffset, typedArray.byteLength);
  chunks.push(buf);
  binLen += buf.length;
  return { byteOffset: offset, byteLength: buf.length };
}

const bufferViews = [];
const accessors = [];
const materials = [];
const primitives = [];

for (let i = 0; i < parts.length; i++) {
  const p = parts[i];
  materials.push(p.material);

  const posF32 = new Float32Array(p.mesh.positions);
  const normF32 = new Float32Array(p.mesh.normals);
  const idxU16 = new Uint16Array(p.mesh.indices);

  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
  for (let k = 0; k < posF32.length; k += 3) {
    minX = Math.min(minX, posF32[k]); maxX = Math.max(maxX, posF32[k]);
    minY = Math.min(minY, posF32[k + 1]); maxY = Math.max(maxY, posF32[k + 1]);
    minZ = Math.min(minZ, posF32[k + 2]); maxZ = Math.max(maxZ, posF32[k + 2]);
  }

  const posBv = bufferViews.length;
  bufferViews.push({ buffer: 0, ...appendBuffer(posF32), target: 34962 });
  const posAcc = accessors.length;
  accessors.push({
    bufferView: posBv, componentType: 5126, count: posF32.length / 3, type: 'VEC3',
    min: [minX, minY, minZ], max: [maxX, maxY, maxZ],
  });

  const normBv = bufferViews.length;
  bufferViews.push({ buffer: 0, ...appendBuffer(normF32), target: 34962 });
  const normAcc = accessors.length;
  accessors.push({ bufferView: normBv, componentType: 5126, count: normF32.length / 3, type: 'VEC3' });

  const attrs = { POSITION: posAcc, NORMAL: normAcc };
  if (p.useVertexColor) {
    const colF32 = new Float32Array(p.mesh.colors);
    const colBv = bufferViews.length;
    bufferViews.push({ buffer: 0, ...appendBuffer(colF32), target: 34962 });
    const colAcc = accessors.length;
    accessors.push({ bufferView: colBv, componentType: 5126, count: colF32.length / 3, type: 'VEC3' });
    attrs.COLOR_0 = colAcc;
  }

  const idxBv = bufferViews.length;
  bufferViews.push({ buffer: 0, ...appendBuffer(idxU16), target: 34963 });
  const idxAcc = accessors.length;
  accessors.push({ bufferView: idxBv, componentType: 5123, count: idxU16.length, type: 'SCALAR' });

  primitives.push({ attributes: attrs, indices: idxAcc, material: i, mode: 4 });
}

// Pad BIN chunk to 4-byte boundary
const binPad = (4 - (binLen % 4)) % 4;
if (binPad > 0) {
  chunks.push(Buffer.alloc(binPad));
  binLen += binPad;
}
const binBuffer = Buffer.concat(chunks);

const gltf = {
  asset: { version: '2.0', generator: 'FORZERO-2 make-test-glb.mjs' },
  scene: 0,
  scenes: [{ name: 'dam_roadblock_scene', nodes: [0] }],
  nodes: [{ name: 'dam_roadblock', mesh: 0 }],
  meshes: [{ name: 'dam_roadblock_mesh', primitives }],
  materials,
  buffers: [{ byteLength: binBuffer.length }],
  bufferViews,
  accessors,
};

let jsonBuf = Buffer.from(JSON.stringify(gltf), 'utf8');
const jsonPad = (4 - (jsonBuf.length % 4)) % 4;
if (jsonPad > 0) {
  jsonBuf = Buffer.concat([jsonBuf, Buffer.alloc(jsonPad, 0x20)]);
}

const totalLength = 12 + 8 + jsonBuf.length + 8 + binBuffer.length;
const header = Buffer.alloc(12);
header.writeUInt32LE(0x46546C67, 0); // "glTF"
header.writeUInt32LE(2, 4);
header.writeUInt32LE(totalLength, 8);

const jsonHdr = Buffer.alloc(8);
jsonHdr.writeUInt32LE(jsonBuf.length, 0);
jsonHdr.writeUInt32LE(0x4E4F534A, 4); // "JSON"

const binHdr = Buffer.alloc(8);
binHdr.writeUInt32LE(binBuffer.length, 0);
binHdr.writeUInt32LE(0x004E4942, 4); // "BIN\0"

const glb = Buffer.concat([header, jsonHdr, jsonBuf, binHdr, binBuffer]);
fs.mkdirSync(path.dirname(OUT_PATH), { recursive: true });
fs.writeFileSync(OUT_PATH, glb);
console.log(`[OK] Wrote ${OUT_PATH} (${glb.length} bytes, ${parts.length} PBR submeshes)`);
