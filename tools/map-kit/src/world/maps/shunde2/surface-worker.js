// @ts-check
/** @typedef {import('../../../core/mesh-channels.js').ChannelMesh & {materials?: Float64Array}} SurfaceMesh */
/** @typedef {Pick<Worker, 'onmessage' | 'onerror' | 'onmessageerror' | 'postMessage' | 'terminate'>} SurfaceWorkerLike */
/** @typedef {new (url: string, options?: WorkerOptions) => SurfaceWorkerLike} SurfaceWorkerConstructor */
/**
 * @typedef {object} SurfaceWorkerOptions
 * @property {number} [timeoutMs]
 * @property {AbortSignal | null} [signal]
 * @property {SurfaceWorkerConstructor} [WorkerCtor]
 * @property {(blob: Blob) => string} [createUrl]
 * @property {(url: string) => void} [revokeUrl]
 */

export const SURFACE_WORKER_TIMEOUT_MS = 15_000;
const surfaceWorkerName = 'forzero-shunde2-surface';

/** Only the dedicated surface builder can skip eager course initialization. */
export function isSurfaceWorker() {
  return typeof document === 'undefined' && typeof self !== 'undefined' && self.name === surfaceWorkerName;
}

/** @type {(() => Blob) | undefined} */
let source;
let latestRequestId = 0;

/** @param {() => Blob} create */
export function setSurfaceWorkerSource(create) { source = create; }

/**
 * Request off-thread pre-generation of shunde2 surface meshes with timeout,
 * cancellation, and superseding-request safety.
 * @param {SurfaceWorkerOptions} [options]
 * @returns {Promise<SurfaceMesh[]> | null}
 */
export function requestSurfaceMeshes({
  timeoutMs = SURFACE_WORKER_TIMEOUT_MS,
  signal = null,
  WorkerCtor = typeof Worker === 'function' ? Worker : undefined,
  createUrl = URL.createObjectURL,
  revokeUrl = URL.revokeObjectURL,
} = {}) {
  if (!source || typeof WorkerCtor !== 'function') return null;
  if (signal?.aborted) return Promise.reject(new Error('Surface worker cancelled'));
  const requestId = ++latestRequestId;
  const url = createUrl(source());
  return new Promise((resolve, reject) => {
    /** @type {SurfaceWorkerLike | undefined} */
    let worker;
    /** @type {ReturnType<typeof setTimeout> | undefined} */
    let timer;
    let settled = false;

    const cleanup = () => {
      if (timer !== undefined) {
        clearTimeout(timer);
        timer = undefined;
      }
      if (signal) signal.removeEventListener('abort', onAbort);
      if (worker) {
        worker.onmessage = null;
        worker.onerror = null;
        worker.onmessageerror = null;
        try { worker.terminate(); } catch {}
        worker = undefined;
      }
      revokeUrl(url);
    };

    /** @param {boolean} ok @param {SurfaceMesh[] | Error} value */
    const finish = (ok, value) => {
      if (settled) return;
      settled = true;
      cleanup();
      if (ok) resolve(/** @type {SurfaceMesh[]} */ (value));
      else reject(/** @type {Error} */ (value));
    };

    const onAbort = () => finish(false, new Error('Surface worker cancelled'));

    try {
      worker = new WorkerCtor(url, { name: surfaceWorkerName });
    } catch (error) {
      settled = true;
      revokeUrl(url);
      reject(error);
      return;
    }

    if (signal) signal.addEventListener('abort', onAbort, { once: true });
    if (Number.isFinite(timeoutMs) && timeoutMs > 0) {
      timer = setTimeout(() => finish(false, new Error(`Surface worker timed out after ${timeoutMs} ms`)), timeoutMs);
    }

    worker.onmessage = ({ data }) => {
      if (requestId !== latestRequestId) {
        finish(false, new Error('Superseded surface worker response'));
        return;
      }
      if (Array.isArray(data) && data.length === 2) finish(true, data);
      else finish(false, new Error(data?.error ?? 'Invalid surface mesh'));
    };
    worker.onerror = worker.onmessageerror = () => finish(false, new Error('Surface worker failed'));
    try {
      worker.postMessage({ requestId });
    } catch (error) {
      finish(false, error instanceof Error ? error : new Error('Surface worker postMessage failed'));
    }
  });
}
