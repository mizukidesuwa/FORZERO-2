// @ts-check

/** @typedef {{x:number, y:number, z:number, yaw?:number, width:number, height:number}} Opening */
/** @typedef {Pick<import('../../core/shape.js').Shape,'quad'|'triangle'|'box'>} FacadeMesh */

/** Make local +Z point out of the wall. The origin is the centre of its bottom edge.
 * @param {Opening} spec */
function frame({ x, y, z, yaw = 0 }) {
  const c = Math.cos(yaw),
    s = Math.sin(yaw);
  /** @param {number} u @param {number} h @param {number} v */
  const point = (u, h, v) => [x + c * u + s * v, y + h, z - s * u + c * v];
  return { point, normal: [s, 0, c] };
}

/**
 * Semi-circular Georgian fanlight. Origin is the head of the door.
 * @param {Opening & {stone:string}} spec
 * @param {{masonry:FacadeMesh}} sinks
 */
export function emitFanlight(spec, { masonry }) {
  const { point:p, normal:n } = frame(spec);
  const { width, height, stone } = spec;
  /** @param {number} i @param {number} trim @param {number} offset */
  const rim = (i,trim,offset) => {
    const a = Math.PI * i / 8;
    return p((width*.5 + trim) * Math.cos(a), (height + trim) * Math.sin(a), offset);
  };
  for(let k=0;k<8;k++) {
    masonry.triangle(p(0,0,0),rim(k,0,0),rim(k+1,0,0),'#44545e',n);
    masonry.quad(rim(k,0,.02),rim(k,.11,.02),rim(k+1,.11,.02),rim(k+1,0,.02),stone,n);
    if(k%2) masonry.triangle(p(0,0,.04),rim(k-.13,0,.04),rim(k+.13,0,.04),'#d6d2bc',n);
  }
}

/** A recessed sash, its stone reveal, meeting rail and projecting sill.
 * @param {Opening & {frame:string, glass:string, sill:string}} spec
 * @param {{masonry:FacadeMesh}} sinks */
export function emitSashWindow(spec, { masonry }) {
  const { width: w, height: h } = spec,
    { point: p, normal } = frame(spec);
  const edge = Math.min(w * 0.085, h * 0.055, 0.14),
    depth = edge * 1.7;
  /** @param {number} x0 @param {number} y0 @param {number} x1 @param {number} y1 @param {number} v @param {string} color */
  const pane = (x0, y0, x1, y1, v, color) =>
    masonry.quad(p(x0, y0, v), p(x1, y0, v), p(x1, y1, v), p(x0, y1, v), color, normal);
  pane(-w / 2, 0, w / 2, h, 0, spec.frame);
  pane(-w / 2 + edge, edge, w / 2 - edge, h - edge, 0.012, spec.glass);
  pane(-w / 2 + edge, h * 0.53 - edge * 0.27, w / 2 - edge, h * 0.53 + edge * 0.27, 0.023, spec.frame);
  pane(-edge * 0.23, edge, edge * 0.23, h - edge, 0.026, spec.frame);
  const half = w / 2 + edge;
  pane(-half, -edge, half, 0, depth, spec.sill);
  masonry.quad(p(-half, 0, 0), p(-half, 0, depth), p(half, 0, depth), p(half, 0, 0), spec.sill, [0, 1, 0]);
}

/** A projecting three-sided window bay with angled glass, apron and cornice.
 * @param {Opening & {projection:number, frame:string, glass:string, apron:string}} spec
 * @param {{masonry:FacadeMesh}} sinks */
export function emitCantedBay(spec, { masonry }) {
  const { width: w, height: h, projection: v, frame: trim, glass, apron } = spec,
    { point: p } = frame(spec);
  const corners = [
    [-w / 2, 0],
    [-w * 0.33, v],
    [w * 0.33, v],
    [w / 2, 0],
  ];
  for (let k = 0; k < 3; k++) {
    const [a, b] = corners[k],
      [c, d] = corners[k + 1];
    const len = Math.hypot(c - a, d - b),
      yaw = (spec.yaw ?? 0) - Math.atan2(d - b, c - a);
    const normal = [Math.sin(yaw), 0, Math.cos(yaw)];
    const point = (/** @type {number} */ t, /** @type {number} */ y) => p(a + (c - a) * t, y, b + (d - b) * t);
    masonry.quad(point(0, 0), point(1, 0), point(1, h), point(0, h), apron, normal);
    const gap = Math.min(0.1, 0.094 / len);
    const panel = (/** @type {number} */ t, /** @type {number} */ y, offset = 0.038) =>
      point(t, y).map((n, i) => n + normal[i] * offset);
    masonry.quad(
      panel(gap, 0.19 * h),
      panel(1 - gap, 0.19 * h),
      panel(1 - gap, 0.87 * h),
      panel(gap, 0.87 * h),
      glass,
      normal
    );
    masonry.quad(
      panel(gap, h * 0.69, 0.072),
      panel(1 - gap, h * 0.69, 0.072),
      panel(1 - gap, h * 0.72, 0.072),
      panel(gap, h * 0.72, 0.072),
      trim,
      normal
    );
    masonry.quad(panel(0, h - 0.13), panel(1, h - 0.13), panel(1, h), panel(0, h), trim, normal);
  }
  masonry.quad(p(-w / 2, h, 0), p(-w * 0.33, h, v), p(w * 0.33, h, v), p(w / 2, h, 0), trim, [0, 1, 0]);
}

/** A masonry gable with stepped shoulders and a recessed attic light.
 * @param {Opening & {wall:string, trim:string}} spec
 * @param {{masonry:FacadeMesh}} sinks */
export function emitSteppedGable(spec, { masonry }) {
  const { width: w, height: h, yaw = 0, wall, trim } = spec,
    { point: p, normal } = frame(spec);
  for (const [level, span] of [1, 0.79, 0.55].entries()) {
    const y = level * h * 0.22;
    masonry.box(p(0, y + h * 0.11, -0.3), [w * span, h * 0.22, 0.65], wall, yaw);
    masonry.box(p(0, y + h * 0.22, -0.29), [w * span + 0.12, 0.13, 0.76], trim, yaw);
  }
  masonry.triangle(p(-w * 0.27, h * 0.66, 0.06), p(w * 0.27, h * 0.66, 0.06), p(0, h, 0.06), wall, normal);
  masonry.triangle(
    p(w * 0.27, h * 0.66, -0.56),
    p(-w * 0.27, h * 0.66, -0.56),
    p(0, h, -0.56),
    wall,
    normal.map((n) => -n)
  );
  for (const sign of [-1, 1])
    masonry.quad(
      p(sign * w * 0.27, h * 0.66, 0.06),
      p(0, h, 0.06),
      p(0, h, -0.56),
      p(sign * w * 0.27, h * 0.66, -0.56),
      trim,
      [normal[2] * sign * 0.65, 0.76, -normal[0] * sign * 0.65]
    );
  masonry.box(p(0, h * 0.3, 0.05), [w * 0.15, h * 0.31, 0.13], '#413c37', yaw);
}
