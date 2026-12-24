// @ts-check
import { getStorage } from './state.js';

/** @typedef {import('./browser-storage.js').PlayerStorage} PlayerStorage */
/** @typedef {Readonly<{ id: string, storage: PlayerStorage | null }>} GameplayProfile */

export const personalProfileId = 'personal';
const previewPrefix = 'szu-litchi-profile-1:';
const profileIdPattern = /^[a-z0-9][a-z0-9-]{0,47}$/;
let activeProfileId = personalProfileId;

/** @param {unknown} value @returns {value is string} */
export function isGameplayProfileId(value) {
  return typeof value === 'string' && profileIdPattern.test(value);
}

export function getGameplayProfileId() { return activeProfileId; }

/** @param {string} profileId */
export function setGameplayProfileId(profileId) {
  if (!isGameplayProfileId(profileId)) throw new Error('Invalid gameplay profile ID');
  activeProfileId = profileId;
}

/** @param {string} key */
export function gameplaySaveKeyOwner(key) {
  if (!key.startsWith(previewPrefix)) return { profileId: personalProfileId, key };
  const separator = key.indexOf(':', previewPrefix.length);
  if (separator < 0) return null;
  const profileId = key.slice(previewPrefix.length, separator);
  const localKey = key.slice(separator + 1);
  return isGameplayProfileId(profileId) && profileId !== personalProfileId && localKey ? { profileId, key: localKey } : null;
}

/**
 * @param {string} [id]
 * @param {PlayerStorage | null} [base]
 * @returns {GameplayProfile}
 */
export function bindGameplayProfile(id = activeProfileId, base = getStorage()) {
  if (!isGameplayProfileId(id)) throw new Error('Invalid gameplay profile ID');
  if (!base) return Object.freeze({ id, storage: null });
  const prefix = id === personalProfileId ? '' : `${previewPrefix}${id}:`;
  const keys = () => {
    const all = base.keys?.() ?? Array.from({ length: base.length }, (_, index) => base.key(index));
    return all.flatMap(key => {
      if (!key) return [];
      const owner = gameplaySaveKeyOwner(key);
      return owner?.profileId === id ? [owner.key] : [];
    });
  };
  const storage = Object.freeze({
    keys,
    get length() { return keys().length; },
    /** @param {number} index */
    key: index => keys()[index] ?? null,
    /** @param {string} key */
    getItem: key => base.getItem(prefix + key),
    /** @param {string} key @param {string} value */
    setItem: (key, value) => base.setItem(prefix + key, value),
    /** @param {string} key */
    removeItem: key => base.removeItem(prefix + key),
  });
  return Object.freeze({ id, storage });
}
