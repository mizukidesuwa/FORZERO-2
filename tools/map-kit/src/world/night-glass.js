// Untextured solid glass. The ordinary colour is used in daylight. The
// second component sets a steady lamp's brightness, or the rotating optic
// on a marine light. Keep all vertices of a triangle on the same setting.
/** @param {{vertices: {length:number,[index:number]:number}}} mesh
 * @param {number} level @param {()=>void} emit */
export function nightGlass(mesh, level, emit) {
  const start=mesh.vertices.length;
  emit();
  const vertices=mesh.vertices;
  for(let i=start;i<vertices.length;i+=11) {
    vertices[i+9]=-24;
    vertices[i+10]=level;
  }
}
