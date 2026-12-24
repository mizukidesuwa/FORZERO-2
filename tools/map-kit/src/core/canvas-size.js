// @ts-check

/** Set shrinking dimensions first. Each assignment can allocate a backing
 * store, even if the other dimension changes in the same task.
 * @param {HTMLCanvasElement} canvas @param {number} width @param {number} height */
export function sizeCanvas(canvas, width, height) {
  if (height < canvas.height) canvas.height = height;
  if (width !== canvas.width) canvas.width = width;
  if (height !== canvas.height) canvas.height = height;
}

/** Reset the map painter's transforms, clips and styles without replacing
 * both dimensions on every pan. Older browsers can reset via one assignment.
 * @param {HTMLCanvasElement} canvas @param {number} width @param {number} height */
export function resetChart(canvas, width, height) {
  const unchanged = canvas.width === width && canvas.height === height;
  sizeCanvas(canvas, width, height);
  const ctx = canvas.getContext('2d');
  if (!ctx) return null;
  if (unchanged) {
    if (ctx.reset) ctx.reset();
    else canvas.width = width;
  }
  return ctx;
}
