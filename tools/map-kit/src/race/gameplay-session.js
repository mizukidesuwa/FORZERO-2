// @ts-check

/** @typedef {null | boolean | number | string | readonly GameplayValue[] | { readonly [name: string]: GameplayValue }} GameplayValue */
/** @typedef {{ readonly [name: string]: GameplayValue }} GameplayFields */
/** @typedef {Readonly<{ attemptId: string, actionId: string, profileId: string, snapshot: GameplayFields }>} GameplayAttempt */
const terminalStatuses = /** @type {const} */ (['completed', 'failed', 'cancelled']);
/** @typedef {typeof terminalStatuses[number]} GameplayStatus */
/** @typedef {Readonly<GameplayAttempt & { status: GameplayStatus, facts: GameplayFields }>} GameplayResult */
/** @typedef {'unknown-action' | 'request-rejected' | 'game-not-ready' | 'online-room-active' | 'activity-active' |
 *  'map-revision-unavailable' | 'wrong-map' | 'route-unavailable' | 'landmark-unavailable' |
 *  'environment-mismatch' | 'budget-exceeded' | 'story-illegal-parts' | 'invalid-challenge' |
 *  'preview-requires-rehearsal' | 'view-unavailable' | 'task-pending'} GameplayStartReason */
/** @typedef {Readonly<{ reason: GameplayStartReason }>} GameplayStartRejection */
/** @typedef {GameplayAttempt | GameplayStartRejection} GameplayLaunchResult */
/** @typedef {{
 *   profileId: string,
 *   snapshot: GameplayFields,
 *   start: (attempt: GameplayAttempt) => void,
 *   setPaused?: (paused: boolean) => void,
 *   settle?: (result: GameplayResult) => void,
 *   release?: (result: GameplayResult) => void,
 * }} PreparedGameplay */
/** @typedef {(request: unknown) => PreparedGameplay | GameplayStartRejection | null} PrepareGameplay */
/** @typedef {{ beforeStart?: (attempt: GameplayAttempt) => void }} LaunchCallbacks */

/** @param {GameplayValue} value @returns {GameplayValue} */
function freezeValue(value) {
  if (value === null || typeof value !== 'object') return value;
  if (Array.isArray(value)) return Object.freeze(value.map(freezeValue));
  return Object.freeze(Object.fromEntries(Object.entries(value).map(([key, item]) => [key, freezeValue(item)])));
}

export function createGameplayId() {
  const bytes = globalThis.crypto.getRandomValues(new Uint32Array(4));
  return Array.from(bytes, number => number.toString(16).padStart(8, '0')).join('');
}

export const MAX_RETAINED_RESULTS = 128;

/** @param {{ createId?: () => string, maxRetainedResults?: number }} [options] */
export function createGameplaySession({ createId = createGameplayId, maxRetainedResults = MAX_RETAINED_RESULTS } = {}) {
  if (!Number.isInteger(maxRetainedResults) || maxRetainedResults < 1) {
    throw new RangeError(`maxRetainedResults must be a positive integer, got ${maxRetainedResults}`);
  }
  /** @type {Map<string, PrepareGameplay>} */
  const actions = new Map();
  /** @type {Map<string, GameplayResult>} */
  const results = new Map();
  /** @type {Set<(result: GameplayResult) => void>} */
  const listeners = new Set();
  /** @type {{ attempt: GameplayAttempt, prepared: PreparedGameplay, paused: boolean } | null} */
  let active = null;
  let launches = 0;

  /** @param {string} attemptId @param {GameplayStatus} status @param {GameplayFields} facts */
  function finish(attemptId, status, facts) {
    const previous = results.get(attemptId);
    if (previous) return previous;
    if (!active || active.attempt.attemptId !== attemptId || !terminalStatuses.includes(status)) return null;
    const { attempt, prepared } = active;
    const result = Object.freeze({ ...attempt, status, facts: /** @type {GameplayFields} */ (freezeValue(facts)) });
    active = null;
    results.set(attemptId, result);
    while (results.size > maxRetainedResults) {
      const oldest = results.keys().next().value;
      if (oldest === undefined) break;
      results.delete(oldest);
    }
    try {
      prepared.settle?.(result);
    } finally {
      try {
        prepared.release?.(result);
      } finally {
        for (const listener of listeners) listener(result);
      }
    }
    return result;
  }

  /**
   * @param {string} actionId @param {unknown} request @param {LaunchCallbacks} [callbacks]
   * @returns {GameplayLaunchResult}
   */
  function requestWithReason(actionId, request, { beforeStart } = {}) {
    const prepare = actions.get(actionId);
    if (!prepare) return { reason: 'unknown-action' };
    const generation = launches;
    const prepared = prepare(request);
    if (!prepared) return { reason: 'request-rejected' };
    if ('reason' in prepared) return prepared;
    if (typeof prepared.start !== 'function' || !prepared.snapshot || typeof prepared.snapshot !== 'object' ||
        Array.isArray(prepared.snapshot) || [prepared.setPaused, prepared.settle, prepared.release].some(
          callback => callback != null && typeof callback !== 'function')) return { reason: 'request-rejected' };
    const attemptId = createId();
    if (active?.attempt.attemptId === attemptId || results.has(attemptId)) throw new Error('Duplicate gameplay attempt ID');
    const attempt = Object.freeze({
      attemptId, actionId, profileId: prepared.profileId,
      snapshot: /** @type {GameplayFields} */ (freezeValue({ ...prepared.snapshot, attemptId })),
    });
    // A listener may start (and even finish) its own activity during replacement.
    if (generation !== launches) return { reason: 'activity-active' };
    if (active) finish(active.attempt.attemptId, 'cancelled', { reason: 'replaced' });
    if (generation !== launches) return { reason: 'activity-active' };
    launches++;
    active = { attempt, prepared, paused: false };
    try {
      beforeStart?.(attempt);
      if (active?.attempt !== attempt) return { reason: 'request-rejected' };
      prepared.start(attempt);
    } catch (error) {
      finish(attemptId, 'failed', { reason: 'start-failed' });
      throw error;
    }
    return attempt;
  }

  return {
    /** @param {string} actionId @param {PrepareGameplay} prepare */
    register(actionId, prepare) {
      if (actions.has(actionId)) throw new Error(`Gameplay action already registered: ${actionId}`);
      actions.set(actionId, prepare);
    },
    requestWithReason,
    /** @param {string} actionId @param {unknown} request @param {LaunchCallbacks} [callbacks] */
    request(actionId, request, callbacks) {
      const result = requestWithReason(actionId, request, callbacks);
      return 'reason' in result ? null : result;
    },
    finish,
    /** @param {string} attemptId @param {string} reason */
    cancel(attemptId, reason) {
      return finish(attemptId, 'cancelled', { reason });
    },
    /** @param {string} attemptId @param {boolean} paused */
    setPaused(attemptId, paused) {
      if (typeof paused !== 'boolean' || !active || active.attempt.attemptId !== attemptId || !active.prepared.setPaused) return false;
      active.paused = paused;
      active.prepared.setPaused(paused);
      return true;
    },
    get active() { return active?.attempt ?? null; },
    /** @param {(result: GameplayResult) => void} listener */
    subscribe(listener) {
      listeners.add(listener);
      return () => listeners.delete(listener);
    },
    /** @param {string} attemptId */
    getResult(attemptId) { return results.get(attemptId) ?? null; },
  };
}
