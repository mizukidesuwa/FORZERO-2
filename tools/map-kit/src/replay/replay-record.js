// @ts-check

/**
 * @typedef {null | boolean | number | string | readonly ReplayValue[] | { readonly [key: string]: ReplayValue }} ReplayValue
 * @typedef {Readonly<{ participantId: string, name: string }>} ReplayParticipant
 * @typedef {Readonly<{ tMs: number, x: number, y: number, z: number }>} ReplaySample
 * @typedef {Readonly<{ startMs: number, endMs: number }>} ReplayGap
 * @typedef {Readonly<{
 *   tMs: number, type: string, label: string, participantId?: string
 * }>} ReplayMarker
 * @typedef {Readonly<{
 *   participantId: string, timeBasis: 'match' | 'local', samples: readonly ReplaySample[], gaps: readonly ReplayGap[],
 *   timing?: ReplayValue
 * }>} ReplayTrack
 * @typedef {Readonly<{ participantId: string, reason: string }>} MissingReplayTrack
 * @typedef {Readonly<{
 *   segmentId: string, mapId: string, mapRevision: string, startMs: number, endMs: number,
 *   tracks: readonly ReplayTrack[], missingTracks: readonly MissingReplayTrack[],
 *   roles: Readonly<Record<string, string>>, markers: readonly ReplayMarker[], overlayIssue: string | null, combinedClockErrorMs?: number
 * }>} ReplaySegment
 * @typedef {Readonly<{
 *   schemaVersion: 1, matchId: string, mode: string, rulesRevision: string, participants: readonly ReplayParticipant[],
 *   segments: readonly ReplaySegment[], result: ReplayValue
 * }>} ReplayRecord
 */

/** @param {unknown} value @returns {Record<string, unknown> | null} */
function object(value) {
  return value && typeof value === 'object' && !Array.isArray(value)
    ? /** @type {Record<string, unknown>} */ (value) : null;
}

/** @param {unknown} value @returns {value is string} */
function text(value) {
  return typeof value === 'string' && value.trim().length > 0;
}

/** @param {unknown} value @returns {value is number} */
function ms(value) {
  return typeof value === 'number' && Number.isFinite(value) && value >= 0;
}

/** @param {unknown} value @returns {ReplayValue} */
function immutableValue(value) {
  if (value === null || typeof value === 'string' || typeof value === 'boolean') return value;
  if (typeof value === 'number' && Number.isFinite(value)) return value;
  if (Array.isArray(value)) return Object.freeze(value.map(immutableValue));
  const fields = object(value);
  if (!fields) throw new TypeError('复盘结果需要可保存的 JSON 值');
  return Object.freeze(Object.fromEntries(Object.entries(fields).map(([key, entry]) => [key, immutableValue(entry)])));
}

/**
 * @param {Record<string, unknown>} input @param {string} participantId
 * @param {number} startMs @param {number} endMs @returns {ReplayTrack | null}
 */
function readTrack(input, participantId, startMs, endMs) {
  const { timeBasis } = input;
  if (timeBasis !== 'match' && timeBasis !== 'local' || !Array.isArray(input.samples) || input.samples.length === 0 ||
      !Array.isArray(input.gaps)) return null;
  const min = timeBasis === 'match' ? startMs : 0;
  const max = timeBasis === 'match' ? endMs : input.samples.at(-1)?.tMs;
  if (!ms(max)) return null;
  /** @type {ReplaySample[]} */
  const samples = [];
  for (const value of input.samples) {
    const sample = object(value);
    if (!sample) return null;
    const { tMs, x, y, z } = sample;
    if (!ms(tMs) || tMs < min || tMs > max || tMs <= (samples.at(-1)?.tMs ?? -1) ||
        typeof x !== 'number' || !Number.isFinite(x) ||
        typeof y !== 'number' || !Number.isFinite(y) ||
        typeof z !== 'number' || !Number.isFinite(z)) return null;
    samples.push(Object.freeze({ tMs, x, y, z }));
  }
  if (timeBasis === 'local' && samples[0].tMs !== 0) return null;
  /** @type {ReplayGap[]} */
  const gaps = [];
  for (const value of input.gaps) {
    const gap = object(value);
    if (!gap || !ms(gap.startMs) || !ms(gap.endMs) || gap.startMs < min || gap.endMs > max ||
        gap.startMs >= gap.endMs || gap.startMs < (gaps.at(-1)?.endMs ?? 0)) return null;
    gaps.push(Object.freeze({ startMs: gap.startMs, endMs: gap.endMs }));
  }
  /** @type {ReplayValue | undefined} */
  let timing;
  try {
    if (input.timing !== undefined) timing = immutableValue(input.timing);
  } catch {
    return null;
  }
  return Object.freeze({
    participantId, timeBasis, samples: Object.freeze(samples), gaps: Object.freeze(gaps),
    ...(timing === undefined ? {} : { timing }),
  });
}

/** @param {unknown} input @param {ReadonlySet<string>} participants @returns {ReplaySegment} */
function readSegment(input, participants) {
  const value = object(input);
  if (!value) throw new TypeError('复盘阶段无效');
  const { segmentId, mapId, mapRevision, startMs, endMs } = value;
  if (!text(segmentId) || !text(mapId) || !text(mapRevision) || !ms(startMs) || !ms(endMs) || endMs < startMs ||
      !Array.isArray(value.tracks)) throw new TypeError('复盘阶段、地图修订或时间范围无效');

  /** @type {Map<string, ReplayTrack | null>} */
  const received = new Map();
  for (const rawTrack of value.tracks) {
    const track = object(rawTrack);
    if (!track || !text(track.participantId) || !participants.has(track.participantId)) continue;
    const { participantId } = track;
    received.set(participantId, received.has(participantId) ? null : readTrack(track, participantId, startMs, endMs));
  }
  const tracks = [];
  const missingTracks = [];
  const reportedMissing = new Map();
  if (Array.isArray(value.missingTracks)) {
    for (const input of value.missingTracks) {
      const entry = object(input);
      if (entry && text(entry.participantId) && participants.has(entry.participantId) && text(entry.reason)) {
        reportedMissing.set(entry.participantId, entry.reason);
      }
    }
  }
  for (const participantId of participants) {
    const track = received.get(participantId);
    if (track) tracks.push(track);
    else missingTracks.push(Object.freeze({
      participantId, reason: received.has(participantId) ? 'invalid-track' : reportedMissing.get(participantId) ?? 'track-not-received',
    }));
  }
  /** @type {ReplayMarker[]} */
  const markers = [];
  if (value.markers !== undefined && !Array.isArray(value.markers)) throw new TypeError(`复盘阶段 ${segmentId} 的事件无效`);
  for (const rawMarker of value.markers ?? []) {
    const marker = object(rawMarker);
    if (!marker) throw new TypeError(`复盘阶段 ${segmentId} 的事件无效`);
    const { tMs, type, label, participantId } = marker;
    if (!ms(tMs) || tMs < startMs || tMs > endMs || !text(type) || !text(label) ||
        participantId !== undefined && (!text(participantId) || !participants.has(participantId))) {
      throw new TypeError(`复盘阶段 ${segmentId} 的事件引用或时间无效`);
    }
    markers.push(Object.freeze({ tMs, type, label, ...(participantId === undefined ? {} : { participantId }) }));
  }
  const roles = Object.entries(object(value.roles) ?? {});
  if (roles.some(([id, role]) => !participants.has(id) || !text(role))) {
    throw new TypeError(`复盘阶段 ${segmentId} 的角色引用无效`);
  }
  return Object.freeze({
    segmentId, mapId, mapRevision, startMs, endMs, tracks: Object.freeze(tracks), missingTracks: Object.freeze(missingTracks),
    markers: Object.freeze(markers.sort((a, b) => a.tMs - b.tMs)),
    roles: /** @type {Readonly<Record<string, string>>} */ (Object.freeze(Object.fromEntries(roles))),
    overlayIssue: text(value.overlayIssue) ? value.overlayIssue : null,
    ...(ms(value.combinedClockErrorMs) && { combinedClockErrorMs: value.combinedClockErrorMs }),
  });
}

/** @param {unknown} input @returns {ReplayRecord} */
export function readReplayRecord(input) {
  const value = object(input);
  if (value?.schemaVersion !== 1) throw new TypeError('复盘格式版本不兼容');
  const { matchId, mode, rulesRevision } = value;
  if (!text(matchId) || !text(mode) || !text(rulesRevision) || !Array.isArray(value.participants) ||
      !value.participants.length || !Array.isArray(value.segments)) throw new TypeError('复盘对局信息无效');
  const ids = new Set();
  const participants = value.participants.map(input => {
    const { participantId, name } = object(input) ?? {};
    if (!text(participantId) || !text(name) || ids.has(participantId)) throw new TypeError('复盘参与者无效或重复');
    ids.add(participantId);
    return Object.freeze({ participantId, name });
  });
  const segmentIds = new Set();
  let previousEnd = 0;
  const segments = value.segments.map(input => {
    const segment = readSegment(input, ids);
    if (segmentIds.has(segment.segmentId) || segment.startMs < previousEnd) {
      throw new TypeError(`复盘阶段 ${segment.segmentId} 重复或重叠`);
    }
    previousEnd = segment.endMs;
    segmentIds.add(segment.segmentId);
    return segment;
  });
  return Object.freeze({
    schemaVersion: 1, matchId, mode, rulesRevision, participants: Object.freeze(participants),
    segments: Object.freeze(segments), result: immutableValue(value.result),
  });
}
