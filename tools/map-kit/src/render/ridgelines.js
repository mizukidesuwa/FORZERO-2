// @ts-check
import { TAU, cross, normalize, subtract } from '../core/math.js';
import { Shape } from '../core/shape.js';
import { reservoirRanges, ridgeProfiles } from '../data/map-assets.js';
import { mapDefinition } from '../data/maps.js';

/** Two folded slopes anchored outside the survey. Moving around the map
 * changes their relative bearing and reveals the valleys between them.
 * No gameplay mesh, world random stream, shadow or collision registration.
 * @param {string} campus
 * @param {boolean} [native]
 * @returns {Shape | null} */
export function ridgelines(campus, native = false) {
  const profile = ridgeProfiles[campus];
  const map = mapDefinition(campus);
  const bounds = map?.display.bounds;
  const reservoir = native && campus === 'tai-tam-tuk' && (map?.mapRevision === '4' || map?.mapRevision === '5');
  if ((!profile && !reservoir) || !bounds) return null;
  const { minX,maxX,minZ,maxZ } = bounds;
  const x=(maxX+minX)/2,z=(maxZ+minZ)/2;
  const radius=Math.hypot(maxX-minX,maxZ-minZ)/2;
  const shape=new Shape(), steps=176;
  /** @param {number[]} a @param {number[]} b @param {number[]} c @param {string} color */
  const face=(a,b,c,color)=>shape.triangle(a,b,c,color,normalize(cross(subtract(b,a),subtract(c,a))));
  for (let band=0;band<2;band++) {
    const coast = reservoir ? reservoirRanges[band] : null;
    const phase=coast?.phase ?? (profile?.phase ?? 0)+band*1.94;
    const r=radius+(coast?.reach ?? (band ? 1520 : 780));
    const h=coast?.height ?? (profile?.height ?? 0)*(band ? 1.22 : .58);
    const dark=coast?.foot ?? (band ? '#465976' : '#305354'), light=coast?.crest ?? (band ? '#849097' : '#667f70');
    const foot=[],fold=[],crest=[];
    for (let i=0;i<steps;i++) {
      const a=i*TAU/steps, c=Math.cos(a), s=Math.sin(a);
      let height=h*(.61+.19*Math.sin(3*a+phase)+.14*Math.cos(7*a-2*phase)
        +.086*Math.cos(15*a+phase)+.048*Math.sin(33*a+phase)+.029*Math.cos(71*a-phase));
      if (coast) {
        // Stagger the headlands across the strait and leave open water between
        // them. A single angular sweep joins the two sides of the panorama.
        const chain = .51+.36*Math.cos(3*(a-phase))+.29*Math.cos(5*a+phase)
          +.23*Math.cos(2*a-.93*phase)+.1*Math.sin(11*a+phase);
        const mouth = Math.max(0, 1-Math.abs(a-coast.inlet)/coast.span);
        const saddle = Math.max(0, 1-Math.abs(a-.54)/.13);
        height = Math.max(-18,height*.54+h*(chain*.77-(band ? .19 : .32)-mouth*1.04-saddle*.26));
      }
      const run=r+97*Math.sin(5*a+phase)+43*Math.cos(13*a-phase);
      const ridge=run-123-49*Math.sin(17*a+phase);
      crest.push([x+run*c,height,z+run*s]);
      fold.push([x+ridge*c,height*(.54+.16*Math.sin(a*19-phase)),z+ridge*s]);
      foot.push([x+(r-340)*c,-68,z+(r-340)*s]);
    }
    for(let i=0;i<steps;i++) {
      const j=(i+1)%steps;
      face(foot[i],fold[j],fold[i],dark);
      face(foot[i],foot[j],fold[j],dark);
      face(fold[i],crest[j],crest[i],light);
      face(fold[i],fold[j],crest[j],light);
    }
  }
  return shape;
}
