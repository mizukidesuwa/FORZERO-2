// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import { dot3, sub3 } from './pose-geometry.mjs';
import { makeCamera, projectPoint } from './generate-sweep.mjs';

function origProjectPoint(cam, p) {
  const rel = sub3(p, cam.eye);
  const cx = dot3(rel, cam.right);
  const cy = dot3(rel, cam.up);
  const cz = dot3(rel, cam.back);
  const depth = -cz;
  if (depth <= 0.15) return null;
  const ndcX = cx / (depth * cam.tanX);
  const ndcY = cy / (depth * cam.tanY);
  return {
    x: (ndcX * 0.5 + 0.5) * cam.width,
    y: (0.5 - ndcY * 0.5) * cam.height,
    depth,
    inView: ndcX >= -1 && ndcX <= 1 && ndcY >= -1 && ndcY <= 1,
  };
}

function origProjectToFB(cam, fb, p) {
  const rel = sub3(p, cam.eye);
  const cx = dot3(rel, cam.right);
  const cy = dot3(rel, cam.up);
  const cz = dot3(rel, cam.back);
  const depth = -cz;
  if (depth <= 0.12) return null;
  const ndcX = cx / (depth * cam.tanX);
  const ndcY = cy / (depth * cam.tanY);
  return {
    x: (ndcX * 0.5 + 0.5) * fb.width,
    y: (0.5 - ndcY * 0.5) * fb.height,
    depth,
  };
}

test('projectPoint preserves distinct near-clip planes (0.15 vs 0.12) and FB scaling', () => {
  const cam = makeCamera([0, 0, 0], [0, 0, -1], 0.96, 1280, 720);
  const fb = { width: 1600, height: 900 };
  const pts = [
    [0, 0, 1.0],     // behind camera
    [0, 0, -0.11],   // clipped by both
    [0, 0, -0.12],   // clipped by both (<= 0.12)
    [0, 0, -0.13],   // visible in FB (0.12), clipped in default (0.15)
    [0, 0, -0.15],   // visible in FB (0.12), clipped in default (0.15)
    [0, 0, -0.16],   // visible in both
    [0.5, 0.25, -5], // inside view
    [20, 0, -5],     // outside horizontal bound
  ];

  for (const p of pts) {
    assert.deepEqual(projectPoint(cam, p), origProjectPoint(cam, p));
    const fbRaw = projectPoint(cam, p, { width: fb.width, height: fb.height, near: 0.12 });
    const fbGot = fbRaw ? { x: fbRaw.x, y: fbRaw.y, depth: fbRaw.depth } : null;
    assert.deepEqual(fbGot, origProjectToFB(cam, fb, p));
  }
  assert.equal(projectPoint(cam, [0, 0, -0.13]), null);
  assert.ok(projectPoint(cam, [0, 0, -0.13], { width: fb.width, height: fb.height, near: 0.12 }) !== null);
});
