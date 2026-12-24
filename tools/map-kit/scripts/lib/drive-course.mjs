import { readFileSync } from 'node:fs';
import { runInNewContext } from 'node:vm';
import { TimeTrial, along, clamp, subtract, plannedSpeed, MAX_SPRINT_SPEED, medalName } from '../../src/test-exports.js';

// Reuse the same stock bicycle driver as the ESM baseline checks.
export const rideCourse = runInNewContext(
  readFileSync(new URL('./drive-path.js', import.meta.url), 'utf8') + '\nrideTest;',
  { TimeTrial, along, clamp, subtract, plannedSpeed, MAX_SPRINT_SPEED, medalName },
);
