// @ts-check
import { poseJump } from './pose-jump.js';
import { readReplayRecord } from './replay-record.js';

/**
 * @typedef {import('./replay-record.js').ReplayGap} ReplayGap
 * @typedef {import('./replay-record.js').ReplaySample} ReplaySample
 * @typedef {import('../race/gameplay-session.js').GameplayResult} GameplayResult
 */

/**
 * The legacy track encodes the rider's height above the road. Convert it to
 * world coordinates only after the caller resolves the exact map revision.
 * @param {readonly (readonly number[])[]} frames
 * @param {number} timeMs
 * @param {(x: number, z: number) => number} elevationAt
 */
export function worldTrackFromPose(frames, timeMs, elevationAt) {
  /** @type {ReplaySample[]} */
  const samples = [];
  /** @type {ReplayGap[]} */
  const gaps = [];
  /** @type {readonly number[] | null} */
  let previous = null;
  for (const frame of frames) {
    const [packedTime, x, aboveGround, z] = frame;
    if (frame.length !== 8 || !frame.every(Number.isFinite) || packedTime < 0 || packedTime > timeMs + 0.0005) return null;
    // packPose rounds to a microsecond. The finish time remains unrounded.
    const tMs = Math.min(packedTime, timeMs);
    const y = Math.round((aboveGround + elevationAt(x, z)) * 1000) / 1000;
    const lastSample = samples.at(-1);
    if (!Number.isFinite(y) || lastSample && tMs <= lastSample.tMs) return null;
    if (lastSample && previous && poseJump(previous,frame,tMs-lastSample.tMs)) {
      gaps.push({ startMs: lastSample.tMs, endMs: tMs });
    }
    samples.push({ tMs, x, y, z });
    previous = frame;
  }
  return samples.length ? { samples, gaps } : null;
}

/**
 * @param {GameplayResult} attempt
 * @param {{ attemptId: string, frames: readonly (readonly number[])[] } | null} recording
 * @param {{ participantId: string, name: string }} participant
 * @param {(mapId: string, mapRevision: string) => {rideElevation?: (x: number, z: number) => number} | null} resolveMap
 */
export function replayFromTimedAttempt(attempt, recording, participant, resolveMap) {
  const { mapId, mapRevision, rulesRevision } = attempt.snapshot;
  const { timeMs, splitsMs } = attempt.facts;
  if (attempt.actionId !== 'time-trial' || attempt.status !== 'completed' ||
      typeof mapId !== 'string' || typeof mapRevision !== 'string' || typeof rulesRevision !== 'string' ||
      typeof timeMs !== 'number' || !Number.isFinite(timeMs) || timeMs <= 0 || !Array.isArray(splitsMs)) return null;
  const height = resolveMap(mapId, mapRevision)?.rideElevation;
  const track = height && recording?.attemptId === attempt.attemptId
    ? worldTrackFromPose(recording.frames, timeMs, height) : null;
  return readReplayRecord({
    schemaVersion: 1, matchId: attempt.attemptId, mode: 'time-trial', rulesRevision,
    participants: [participant],
    segments: [{
      segmentId: attempt.attemptId, mapId, mapRevision, startMs: 0, endMs: timeMs,
      tracks: track ? [{ ...track, participantId: participant.participantId, timeBasis: 'match' }] : [],
    }],
    result: { timeMs, splitsMs, completion: attempt.facts.completion ?? null },
  });
}
