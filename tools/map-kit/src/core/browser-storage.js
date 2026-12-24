// @ts-check
import { platform } from './platform.js';

const installId = platform.localServices && globalThis.document?.querySelector('meta[name="forzero-installation"]')?.getAttribute('content');
export const desktopInstallId = installId && /^[a-f0-9]{64}$/.test(installId) ? installId : null;
export const storageId = platform.storageId === 'desktop-6' && desktopInstallId
  ? 'desktop-6-' + desktopInstallId : platform.storageId ?? desktopInstallId;

/** @typedef {Pick<Storage, 'length' | 'key' | 'getItem' | 'setItem' | 'removeItem'> & { keys?: () => string[] }} PlayerStorage */

/** @param {string | null} id */
export function installStoragePrefix(id) {
  return id ? `forzero-install:${id}:` : '';
}

/**
 * Wrap a raw Storage implementation with installation-scoped key prefixing.
 * @param {Storage | null | undefined} storage
 * @param {string | null} id
 * @returns {PlayerStorage | null}
 */
export function createPrefixedStorage(storage, id) {
  if (!storage || !id) return storage ?? null;
  const prefix = installStoragePrefix(id);
  const keys = () => {
    const own = [];
    for (let i = 0; i < storage.length; i++) {
      const key = storage.key(i);
      if (key?.startsWith(prefix)) own.push(key.slice(prefix.length));
    }
    return own;
  };
  return {
    keys,
    get length() { return keys().length; },
    key: index => keys()[index] ?? null,
    getItem: key => storage.getItem(prefix + key),
    setItem: (key, value) => storage.setItem(prefix + key, value),
    removeItem: key => storage.removeItem(prefix + key),
  };
}

/** @returns {PlayerStorage | null} */
export function browserPlayerStorage() {
  let storage;
  try { storage = globalThis.localStorage; } catch { return null; }
  return createPrefixedStorage(storage, storageId);
}
