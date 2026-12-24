// @ts-check

/**
 * Static clients opt in before the game starts. A local HTTPS origin alone
 * does not grant access to desktop hosting, custom sounds or the save API.
 * @param {string | null} target
 */
export function platformCapabilities(target) {
  if (target !== null && target !== 'mobile-6' && target !== 'lab-6' && target !== 'desktop-6') {
    throw new Error('Unknown FORZERO platform');
  }
  return Object.freeze({
    storageId: target,
    localServices: target === null || target === 'desktop-6',
    saveFormat: target === null ? 'litchi-save' : 'forzero-6-save',
  });
}

export const platform = platformCapabilities(
  globalThis.document?.querySelector('meta[name="forzero-platform"]')?.getAttribute('content') ?? null,
);
