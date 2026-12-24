// @ts-check

export const careerSaveKey = 'szu-litchi-career-1';
export const storyFileKey = 'szu-litchi-story-package-v1';

/** @typedef {import('./gameplay-session.js').GameplayResult} GameplayResult */
/** @typedef {{ id: string, nodeId: string, attemptId: string | null, simulated: boolean }} CareerTask */
/** @typedef {{ id: string, packageId: string, packageVersion: string, chapterId: string, nodeId: string,
 *  viewRevision: number, mail?:import('./story-mail.js').Journal, choices: Record<string, string>, variables: Record<string, import('./gameplay-session.js').GameplayValue>,
 *  completedChapters: string[], nextTask: CareerTask | null, lastAttemptId: string | null, finished: boolean }} CareerRun */
/** @typedef {{ packageId: string, chapterId: string, rewardId: string, attemptId: string | null }} RewardReceipt */
/** @typedef {{ packageId: string, packageVersion: string, fromNodeId: string, chapterId: string, nodeId: string,
 *  completedChapters: string[], finished: boolean, receipts: Record<string, RewardReceipt> }} CareerOutcome */
/** @typedef {GameplayResult & { outcome?: CareerOutcome }} CareerActivityResult */
/** @typedef {{ version: 1, runs: Record<string, CareerRun>, results: Record<string, CareerActivityResult>, receipts: Record<string, RewardReceipt> }} CareerProgress */

/** @param {string | null} raw @returns {CareerProgress | null} */
function readCareerProgress(raw) {
  if (!raw) return null;
  try {
    const value = JSON.parse(raw);
    if (value?.version !== 1) return null;
    for (const field of ['runs', 'results', 'receipts']) {
      if (!value[field] || typeof value[field] !== 'object' || Array.isArray(value[field])) return null;
    }
    return value;
  } catch { return null; }
}

/** @param {string | null} existing @param {string} incoming @returns {string | null} */
export function mergeCareerProgress(existing, incoming) {
  const local = readCareerProgress(existing);
  const imported = readCareerProgress(incoming);
  if (!imported) return existing;
  if (!local) return incoming;
  const runs = { ...local.runs };
  for (const [id, checkpoint] of Object.entries(imported.runs)) {
    const current = Object.hasOwn(runs, id) ? runs[id] : null;
    if (!current || (checkpoint?.packageId === current.packageId &&
        (checkpoint.viewRevision > current.viewRevision || (checkpoint.viewRevision === current.viewRevision &&
        !current.nextTask?.attemptId && checkpoint.nextTask?.attemptId)))) {
      Object.defineProperty(runs, id, { enumerable: true, writable: true, configurable: true, value: checkpoint });
    }
  }
  return JSON.stringify({ version: 1, runs, results: { ...imported.results, ...local.results }, receipts: { ...imported.receipts, ...local.receipts } });
}

/**
 * @param {import('../core/gameplay-profiles.js').GameplayProfile} profile
 * @param {(profileId: string) => void} [scheduleSave]
 */
export function createCareerStore(profile, scheduleSave = () => {}) {
  /** @type {CareerProgress} */
  let memory = { version: 1, runs: {}, results: {}, receipts: {} };

  function read() {
    const raw = profile.storage?.getItem(careerSaveKey);
    if (!raw) return structuredClone(memory);
    const data = readCareerProgress(raw);
    if (!data) throw new Error('生涯存档无法读取');
    return data;
  }

  return {
    profileId: profile.id,
    read,
    /** @param {(draft: CareerProgress) => boolean} update */
    transact(update) {
      const draft = read();
      if (!update(draft)) return false;
      if (profile.storage) profile.storage.setItem(careerSaveKey, JSON.stringify(draft));
      else memory = draft;
      scheduleSave(profile.id);
      return true;
    },
  };
}
