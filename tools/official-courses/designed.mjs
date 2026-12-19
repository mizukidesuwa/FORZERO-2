// @ts-check
import assert from 'node:assert/strict';
import { courseIsLoop } from '../../../FORZERO-6/src/race/course-rules.js';
import { buildCustomNetworkRoute } from '../../../FORZERO-6/src/world/route-builder.js';
import { resolveRouteRef } from '../../../FORZERO-6/src/world/route-resolver.js';
import { makeNetworkCourse, networkForCampus } from '../../../FORZERO-6/src/world/seed-courses.js';

// Author by junctions. The existing workshop selects road edges, rounds bends,
// places the approach and timing lines, and emits a shareable R1 route.
const designs = [
  {
    campus: 'bloomsbury', id: 'regent-sprint', name: '摄政街冲刺',
    // Accelerate down Great Portland Street, alternate turns through Hanson
    // Street and New Cavendish Street, sweep back out to Regent Street.
    nodes: '-779.6,-9.8 -745.9,177.8 -695.4,355.9 -553.3,314.8 -533,391.6 -490,379.2 -423.5,352.7 -413,512.1 -684,737.2 -622.2,967.3',
  },
  {
    campus: 'whut', id: 'xiongchu-tunnel', name: '雄楚穿湖环赛',
    // Tunnel descent, linked bends up to Jianhu, then the Xiongchu straight.
    nodes: 'portal mouth exit turn plaza bend jh main xSouth xLake xBend xGate round portal',
  },
  {
    campus: 'zzu', id: 'clocktower-bay', name: '钟楼与湖湾',
    // Technical north arc, flowing lakeside and a fast return past the library.
    nodes: 'towerE yuanN yuanNW core coreN eastHedgeE suiE shoreNW shoreN wen artsN artsS yu towerE',
  },
];

/** @param {string} campus @param {string} revision */
export function designedCourses(campus, revision) {
  return designs.filter(d => d.campus === campus).map(({ id, name, nodes }) => {
    const network = networkForCampus(campus, revision);
    assert.ok(network);
    const points = nodes.split(' ');
    const draft = buildCustomNetworkRoute(campus, points, network);
    assert.ok(draft.valid && draft.code, draft.error);
    const loop = points[0] === points.at(-1);
    // Reject hidden out-and-back spurs introduced between sparse waypoints.
    const visited = new Set();
    if (!loop) visited.add(points[0]);
    for (const edge of draft.edges) {
      const to = network.edgeById(edge.id, edge.direction).to;
      assert.ok(!visited.has(to), id + ' revisits ' + to);
      visited.add(to);
    }
    const ref = resolveRouteRef(draft.code, { networkFor: () => network, makeNetworkCourse });
    assert.ok(ref && ref.code === draft.code && ref.mapRevision === revision);
    assert.equal(courseIsLoop(ref.event), loop);
    ref.event.name = name;
    return { id, event: ref.event };
  });
}
