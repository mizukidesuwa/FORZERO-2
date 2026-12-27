// Offline gate probes, including elevation and lateral extents on bridges.
import { ROAD_Y, dot, lerpPoint, subtract } from '../../src/core/math.js';
import { recordRules } from '../../src/data/race.js';

function crossesGate(gate, previous, next, margin = 0, baseY = gate.p[1]) {
  const a = dot(subtract(previous, gate.p), gate.f), b = dot(subtract(next, gate.p), gate.f);
  if (a > 0 || b <= 0) return null;
  const at = -a / (b - a), hit = lerpPoint(previous, next, at);
  if ((gate.rise ?? 0) > .4 && Math.abs(hit[1] - baseY - (gate.rise ?? 0)) > .85) return null;
  const offset = dot(subtract(hit, gate.p), gate.side);
  return offset >= (gate.minCross ?? -gate.half) - margin && offset <= (gate.maxCross ?? gate.half) + margin ? at : null;
}

export function crossesRaceLine(gate, previous, position, event, query) {
  const margin = gate.rise > .4 ? .6 : 1.6;
  const dx = position[0] - gate.p[0], dz = position[2] - gate.p[2];
  if (dx * dx + dz * dz > (gate.half + margin + .35) ** 2) return null;
  // A gate can already carry terrain height. Live poses always use the world road surface.
  const baseY = gate.rise > .4 ? query.rideElevation(gate.p[0], gate.p[2]) + ROAD_Y : gate.p[1];
  const crossed = crossesGate(gate, previous, position, margin, baseY);
  if (crossed === null) return null;
  const [x, y, z] = lerpPoint(previous, position, crossed);
  if (gate.rise > .4 && query.flyoverAt(x, z) === null) return null;
  const gateY = query.courseGround(event, [x, ROAD_Y, z], gate.rise)[1];
  return Math.abs(y - gateY) <= recordRules.checkpointHeightTolerance ? crossed : null;
}
