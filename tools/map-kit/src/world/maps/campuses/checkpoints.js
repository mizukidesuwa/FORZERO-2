// @ts-check
import { dot } from '../../../core/math.js';
import { campusGeometry } from '../../../data/campus-survey.js';
import { courseFrame } from '../../geometry.js';

const rule=campusGeometry.exitGate;
const straight=Math.cos(rule.minTurn*Math.PI/180);

/**
 * Keep both directions indexed by the original checkpoint. Reverse distances
 * are measured from the finish, so a reversed lap also crosses after the turn.
 * @param {ReturnType<typeof import('../../geometry.js').travelTable>} path
 * @param {number[]} anchors Ordered distances along the forward path, in metres.
 */
export function campusGateStations(path,anchors) {
  const forward=anchors.slice(),reverse=anchors.map(d=>path.length-d);
  /** @param {number} d */
  const tangent=d=>courseFrame(path,d).f;
  for(let i=1;i<anchors.length-1;i++) {
    const d=anchors[i];
    const radius=Math.min(rule.probe,d-anchors[i-1],anchors[i+1]-d);
    if(dot(tangent(d-radius),tangent(d+radius))>=straight) continue;
    for(const side of [1,-1]) {
      // Keep 12 m before the next checkpoint, or half a shorter sector.
      const gap=Math.abs(anchors[i+side]-d);
      const limit=Math.min(rule.setback,gap-Math.min(rule.gap,gap/2));
      // On winding trails prefer a straight exit. If there is none, use
      // the gentlest stretch clear of the original turn.
      let best=limit,alignment=-Infinity;
      for(let offset=limit;offset>=rule.clearance*2;offset--) {
        const at=d+side*offset;
        const score=dot(tangent(at-rule.clearance),tangent(at+rule.clearance));
        if(score>alignment) { best=offset; alignment=score; }
        if(score>=straight) break;
      }
      if(side===1) forward[i]+=best;
      else reverse[i]+=best;
    }
  }
  return {forward,reverse};
}
