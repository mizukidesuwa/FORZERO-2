// @ts-check
import { Shape } from '../core/shape.js';
import { releaseStaging } from './mesh-resources.js';
import { streetDetail, visibilityMargin } from '../data/map-assets.js';

// A page holds 512–1024 independent transforms. The same range table
// drives native multi-draw and the fallback on smaller uniform blocks.
const commands = 96, binding = 1;
/** @param {number} capacity */
function propBlock(capacity) {
  return `
layout(std140) uniform PropPage { vec4 transforms[${capacity*2}]; };
#ifdef MULTI_PROP
uniform int uBase[${commands}];
#define PROP_BASE uBase[gl_DrawID]
#else
uniform int uBase;
#define PROP_BASE uBase
#endif
`;
}

/** Project the actual outer branches onto eight support directions. Retain
 * the source colour, height and normal at every support. This envelope is
 * only used beyond the old end of visibility of Wuhan's avenue trees.
 * @param {Shape} tree */
function canopyEnvelope(tree) {
  const out = new Shape(), v = tree.vertices;
  const trunk = [v[6],v[7],v[8]];
  out.tube([0,-.14,0],[0,6.2,0],.41,.24,trunk,4,false);
  /** @param {number} x @param {number} y @param {number} z */
  function support(x,y,z) {
    let best = -Infinity, at = 0;
    for (let i=0; i<v.length; i+=11) {
      if (v[i+1] < 4 || v[i+7] < v[i+6]) continue;
      const t = v[i]*x + v[i+1]*y + v[i+2]*z;
      if (t > best) { best = t; at = i; }
    }
    return out.vertex(v.slice(at,at+3),v.slice(at+3,at+6),v.slice(at+6,at+9));
  }
  const peak = support(0,1,0), base = support(0,-1,0);
  for (let i=0; i<8; i++) {
    const a = i*Math.PI/4;
    support(Math.cos(a),.82,Math.sin(a));
    support(Math.cos(a),-.46,Math.sin(a));
  }
  for (let i=0; i<8; i++) {
    const a = base+1+i*2, b = base+1+((i+1)%8)*2;
    out.indices.push(peak,b,a, a,b,b+1, a,b+1,a+1, a+1,b+1,base);
  }
  return out;
}

/** @typedef {Shape & {lodEllipsoids?:Array<{start:number,lon:number,lat:number}>}} Prototype
 * @typedef {{offset:number, count:number}} Span
 * @typedef {{vertices:Float32Array, indices:Uint32Array}} PropGeometry */

/** Closed ellipsoids have outward winding. Keep the open branches, the
 * distant envelope and all shadow draws double-sided. Index ranges share
 * the original vertices, including normals and colour at the poles.
 * @param {Prototype} tree @param {number} base @param {Uint32Array} indices @param {number} first */
function splitCanopy(tree,base,indices,first) {
  const v=tree.vertices, closed=new Uint8Array(v.length/11);
  let low=Infinity, high=-Infinity, radius=0;
  for(const {start,lon,lat} of tree.lodEllipsoids ?? []) {
    const end=start+(lon+1)*(lat+1);
    closed.fill(1,start,end);
    for(let i=start*11;i<end*11;i+=11) {
      low=Math.min(low,v[i+1]); high=Math.max(high,v[i+1]);
      radius=Math.max(radius,Math.hypot(v[i],v[i+2]));
    }
  }
  let start=first;
  for(const i of tree.indices) if(!closed[i]) indices[start++]=i+base;
  let end=start;
  for(const i of tree.indices) if(closed[i]) indices[end++]=i+base;
  return {low,high,radius,branches:{offset:first*4,count:start-first},leaves:{offset:start*4,count:end-start}};
}

/** @typedef {Span & {far?:Span,crown?:ReturnType<typeof splitCanopy>}} Range
 * @typedef {{mesh:Range,visible:number,instances:Float32Array,selected?:Uint32Array}} Batch
 * @typedef {{vao:WebGLVertexArrayObject,dispose():void}} Owner */

/** Lay out each prototype once, then write directly to upload precision.
 * The synchronous upload consumes only the packed copies, never a shared
 * placement or an editable source.
 * @param {{shape:Prototype,avenue?:boolean}[]} entries @param {(s:PropGeometry)=>Owner} make */
export function uploadPropGeometry(entries,make) {
  /** @type {Map<Prototype,{mesh:Range,envelope:Shape|null}>} */
  const prototypes=new Map();
  let floats=0, elements=0;
  /** @param {Shape} source @returns {Span} */
  function reserve(source) {
    const offset=elements*4, count=source.indices.length;
    floats+=source.vertices.length;
    elements+=count;
    return {offset,count};
  }
  const meshes=entries.map(({shape,avenue})=>{
    const existing=prototypes.get(shape);
    if(existing) return existing.mesh;
    /** @type {Range} */
    const mesh=reserve(shape);
    const envelope=avenue ? canopyEnvelope(shape) : null;
    if(envelope) {
      if(shape.lodEllipsoids?.length) elements+=mesh.count;
      mesh.far=reserve(envelope);
    }
    prototypes.set(shape,{mesh,envelope});
    return mesh;
  });
  const vertices=new Float32Array(floats), indices=new Uint32Array(elements);
  let cursor=0;
  /** @param {Shape} source @param {Span} span */
  function write(source,span) {
    const base=cursor/11;
    vertices.set(source.vertices,cursor);
    cursor+=source.vertices.length;
    const first=span.offset/4;
    for(let i=0;i<span.count;i++) indices[first+i]=source.indices[i]+base;
    return base;
  }
  for(const [shape,{mesh,envelope}] of prototypes) {
    const base=write(shape,mesh);
    if(envelope && mesh.far) {
      if(shape.lodEllipsoids?.length) mesh.crown=splitCanopy(shape,base,indices,mesh.offset/4+mesh.count);
      write(envelope,mesh.far);
    }
  }
  try {
    const owner=entries.length ? make({vertices,indices}) : null;
    return { meshes, vao:owner?.vao, dispose() { owner?.dispose(); } };
  } finally {
    releaseStaging(vertices);
    releaseStaging(indices);
  }
}

/** @param {WebGL2RenderingContext} gl */
export function createPropStream(gl) {
  const multi = gl.getExtension('WEBGL_multi_draw');
  const capacity = gl.getParameter(gl.MAX_UNIFORM_BLOCK_SIZE)>=32768 ? 1024 : 512;
  const page = new Float32Array(capacity*8);
  const alignment = gl.getParameter(gl.UNIFORM_BUFFER_OFFSET_ALIGNMENT);
  const stride = Math.ceil(page.byteLength / alignment)*alignment;
  const begin = streetDetail.canopy[0]-visibilityMargin.travel;
  const end = streetDetail.canopy[1]+visibilityMargin.travel;
  function commandsForPage() {
    return { counts:new Int32Array(commands), offsets:new Int32Array(commands),
      starts:new Int32Array(commands), copies:new Int32Array(commands), n:0 };
  }
  /** @param {ReturnType<typeof commandsForPage>} group @param {WebGLUniformLocation} base */
  function submit({counts,starts,offsets,copies,n},base) {
    if(multi) {
      gl.uniform1iv(base,starts,0,n);
      multi.multiDrawElementsInstancedWEBGL(gl.TRIANGLES,counts,0,gl.UNSIGNED_INT,offsets,0,copies,0,n);
    } else {
      for(let i=0;i<n;i++) {
        gl.uniform1i(base,starts[i]);
        gl.drawElementsInstanced(gl.TRIANGLES,counts[i],gl.UNSIGNED_INT,offsets[i],copies[i]);
      }
    }
  }
  // Keep each view's transforms immutable until its conservative visibility
  // window expires. A later pass never overwrites data an earlier pass reads.
  function viewStream() {
    const buffer=gl.createBuffer();
    if (!buffer) throw Error('Cannot allocate prop transforms');
    const pages=[{...commandsForPage(),shell:commandsForPage()}];
    return { buffer, pages, bytes:0, length:0 };
  }
  const streams = { scene:viewStream(), near:viewStream(), far:viewStream() };
  return {
    /** @param {string} source */
    vertex(source) {
      const extension = multi ? '#extension GL_ANGLE_multi_draw : require\n#define MULTI_PROP\n' : '';
      return source.replace('precision highp float;',extension+'#define PROP_INSTANCES\nprecision highp float;\n'+propBlock(capacity));
    },
    /** @param {WebGLProgram} p */
    connect(p) {
      gl.uniformBlockBinding(p,gl.getUniformBlockIndex(p,'PropPage'),binding);
    },
    /** @param {keyof typeof streams} view @param {Batch[]} batches
     * @param {number[] | null} [eye] Null for shadow casters.
     * @param {number} [clip] Radius enclosing the near clip rectangle. */
    prepare(view,batches,eye=null,clip=Infinity) {
      const stream=streams[view], {buffer,pages}=stream;
      stream.length=0;
      if(!batches.length) return;
      // Every page is full or accounts for at least commands-1 new
      // prototype runs. Allow for both meshes of a transitioning tree.
      let total=0, ranges=0;
      for(let j=0;j<batches.length;j++) {
        const batch=batches[j], mesh=batch.mesh;
        const count=mesh.far && eye ? 2 : 1;
        total+=batch.visible*count;
        if(!j || mesh!==batches[j-1].mesh) ranges+=count+(eye && mesh.crown ? 1 : 0);
      }
      const bytes=(Math.ceil(total/capacity)+Math.floor((ranges-1)/(commands-1)))*stride;
      gl.bindBuffer(gl.UNIFORM_BUFFER,buffer);
      if(stream.bytes<bytes) {
        gl.bufferData(gl.UNIFORM_BUFFER,bytes,gl.DYNAMIC_DRAW);
        stream.bytes=bytes;
      }
      let used=0, cmd=pages[0];
      cmd.n=cmd.shell.n=0;
      function flush() {
        if(!cmd.n) return;
        gl.bufferSubData(gl.UNIFORM_BUFFER,stride*stream.length++,page,0,used*8);
        used=0;
      }
      for (let j=0; j<batches.length;) {
        const mesh=batches[j].mesh;
        let last=j+1;
        while(last<batches.length && batches[last].mesh===mesh) last++;
        const split = mesh.far && eye;
        const crown=split && mesh.crown;
        for (let side=0; side<=(crown ? 2 : split ? 1 : 0); side++) {
          const range = side===2 && crown ? crown.branches : side===1 && mesh.far ? mesh.far : mesh;
          for (let b=j;b<last;b++) {
            const {instances,visible,selected} = batches[b];
            for (let k=0; k<visible; k++) {
              const src = (selected ? selected[k] : k)*8;
              let flag=instances[src+7];
              if (split) {
                const x=instances[src]-split[0],z=instances[src+2]-split[2];
                const square=x*x+z*z;
                if (side===1 ? square<=begin*begin : square>=end*end) continue;
                if (crown && side!==1) {
                  // A clipped near plane could expose the inside of a crown.
                  const scale=instances[src+3], y=split[1]-instances[src+1];
                  const r=crown.radius*scale+visibilityMargin.travel+clip;
                  const outside=square>r*r || y<crown.low*scale-visibilityMargin.rise-clip || y>crown.high*scale+visibilityMargin.rise+clip;
                  if ((side===2)!==outside) continue;
                }
                flag = side===1 ? 4 : 3;
              }
              if (used===capacity || cmd.n===commands) {
                flush();
                cmd=pages[stream.length] ??= {...commandsForPage(),shell:commandsForPage()};
                cmd.n=cmd.shell.n=0;
              }
              const {counts,starts,offsets,copies,n}=cmd;
              const changed=!n || offsets[n-1]!==range.offset;
              if (changed) {
                starts[n]=used; offsets[n]=range.offset; counts[n]=range.count; copies[n]=0;cmd.n++;
              }
              if (side===2 && crown) {
                const shell=cmd.shell;
                if (changed) {
                  const k=shell.n++;
                  shell.starts[k]=used; shell.offsets[k]=crown.leaves.offset;
                  shell.counts[k]=crown.leaves.count; shell.copies[k]=0;
                }
                shell.copies[shell.n-1]++;
              }
              copies[cmd.n-1]++;
              const p=used++*8;
              for (let i=0; i<7; i++) page[p+i]=instances[src+i];
              page[p+7]=flag;
            }
          }
        }
        j=last;
      }
      flush();
    },
    /** @param {WebGLVertexArrayObject} vao @param {keyof typeof streams} view
     * @param {WebGLUniformLocation} base */
    draw(vao,view,base) {
      const {buffer,pages,length}=streams[view];
      gl.bindVertexArray(vao);
      for(let j=0;j<length;j++) {
        const current=pages[j];
        gl.bindBufferRange(gl.UNIFORM_BUFFER,binding,buffer,j*stride,page.byteLength);
        submit(current,base);
        if(current.shell.n) {
          gl.enable(gl.CULL_FACE);
          submit(current.shell,base);
          gl.disable(gl.CULL_FACE);
        }
      }
      gl.bindVertexArray(null);
    },
  };
}
