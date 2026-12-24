// @ts-check
import { mapContentKey } from '../core/content-identity.js';
import { getActiveCampus, getStorage, worldState } from '../core/state.js';
import { mapAuthoringLimits as limits } from '../data/map-authoring.js';
import { mapDefinition, registerMapDefinition, selectMapRevision, unregisterMapDefinition } from '../data/maps.js';
import { MapPackageError, parseMapPackage, validateMapPackage } from './map-package-format.js';
import { createMapPackageScene } from './map-package-scene.js';
import { registerCampus, unregisterCampus } from './registry.js';
import { refreshPlayableMaps } from './scene-builder.js';

export const installedMapPackagesKey = 'szu-litchi-map-content-v1';
/** @typedef {import('./map-package-format.js').MapPackage} MapPackage */
/** Shipped revisions are independent of local storage and room lifetimes.
 * @type {Map<string, { mapRevision: string, text: string }>} */
const bundled = new Map();
/** @type {Map<string, string>} */
const installed = new Map();
/** @type {Map<string, { id: string, mapRevision: string, name: string }>} */
const installedMeta = new Map();
/** @type {Map<string, string>} */
const desired = new Map();
/** @type {Map<string, {id: string, revision: string, text: string}>} */
const temporary = new Map();
/** @type {Map<string, string | null>} */
const roomSelections = new Map();
/** A live scene can outlast its library entry. Keep its identity until departure.
 * @type {Map<string, {id: string, revision: string, text: string}>} */
const pendingUninstalled = new Map();

/** @param {MapPackage} pack */
const identity = pack => mapContentKey(pack.id, pack.mapRevision);

/** @param {string} id @param {string} revision */
export function installedMapPackageContent(id, revision) {
  const shipped = bundled.get(id);
  if (shipped?.mapRevision === revision) return shipped.text;
  return installed.get(mapContentKey(id, revision)) ?? null;
}

/**
 * List user-installed map packages persisted in local storage (excluding built-in and temporary room maps).
 * @returns {{ id: string, mapRevision: string, name: string, active: boolean }[]}
 */
export function listInstalledMapPackages() {
  const active = getActiveCampus();
  return Array.from(installedMeta.values(), entry => ({
    ...entry, active: entry.id === active && mapDefinition(active)?.mapRevision === entry.mapRevision,
  }));
}

/** Export only the validated, user-installed revision. Never include the save or a room's copy.
 * @param {string} id @param {string} revision
 * @returns {{filename: string, text: string}}
 */
export function exportMapPackage(id, revision) {
  const key = mapContentKey(id, revision);
  const text = installed.get(key);
  if (!text) throw new MapPackageError(key, 'map package is not installed');
  // Normalization fills in defaults. Apply the file import limit to the actual download.
  parseMapPackage(text);
  return { filename: id + '-' + revision + '.json', text };
}

export class MapRevisionConflict extends MapPackageError {}

/** Start with a fresh, editable revision. The registered scene and its records stay on the original.
 * @param {string} id @param {string} revision
 * @returns {{text: string, save: (draft: string) => ReturnType<typeof installMapPackage>}}
 */
export function beginMapPackageEdit(id, revision) {
  const { text } = exportMapPackage(id, revision);
  const pack = /** @type {MapPackage} */ (JSON.parse(text));
  const match = /^(.*?)(\d+)$/.exec(revision);
  let prefix = match?.[1] ?? revision + '-';
  let number = BigInt(match?.[2] ?? '0');
  do {
    number++;
    if (prefix.length + String(number).length > limits.revision) {
      prefix = 'edit-';
      number = 1n;
    }
    pack.mapRevision = prefix + number;
  } while (mapDefinition(id, pack.mapRevision));
  return {
    text: JSON.stringify(pack),
    save(draft) {
      const result = parseMapPackage(draft);
      // Another tab can write to the library while the editor is open.
      const library = storedPackages(getStorage()?.getItem(installedMapPackagesKey));
      const source = library.find(item => hasRevision(item, id, revision));
      if (!source || installed.get(mapContentKey(id, revision)) !== text || JSON.stringify(validateMapPackage(source)) !== text) {
        throw new MapPackageError(id, 'source revision changed');
      }
      if (mapDefinition(result.id, result.mapRevision) || library.some(item => hasRevision(item, result.id, result.mapRevision))) {
        throw new MapRevisionConflict(identity(result), 'choose a new map revision');
      }
      return installMapPackage(draft);
    },
  };
}

/** @param {MapPackage} pack */
function preparePackage(pack) {
  const key = identity(pack), text = JSON.stringify(pack);
  const existing = installedMapPackageContent(pack.id, pack.mapRevision) ?? temporary.get(key)?.text ?? pendingUninstalled.get(key)?.text;
  if (existing !== undefined) {
    if (text !== existing) throw new MapPackageError(key, 'revision is already installed with different content');
    return null;
  }
  if (mapDefinition(pack.id) && !desired.has(pack.id) && !roomSelections.has(pack.id)
      && !Array.from(pendingUninstalled.values()).some(entry => entry.id === pack.id)) {
    throw new MapPackageError(pack.id, 'this ID belongs to an installed game map');
  }
  return { key, text, scene: createMapPackageScene(pack) };
}

/** @param {MapPackage} pack @param {NonNullable<ReturnType<typeof preparePackage>>} prepared */
function registerPackage(pack, prepared) {
  const { key, scene } = prepared;
  registerMapDefinition({
    id: pack.id, mapRevision: pack.mapRevision,
    display: {
      name: pack.name, station: pack.station, arrival: scene.arrival.p, heading: scene.arrival.heading, bounds: pack.bounds,
    },
    labels: {
      title: pack.name, button: '地图', free: pack.name, zoom: '看全图', stationHint: pack.station, rotation: pack.rotation,
    },
    fixedCourses: pack.courses.map(course => course.id),
    online: ['fixed'],
    recordPrefix: key + ':', packageMap: true,
  }, { makeCurrent: !mapDefinition(pack.id) });
  registerCampus(pack.id, scene.provider, pack.mapRevision);
}

/**
 * Register the release copy before restoring player imports. Only the course
 * and query data are built here. Travel calls the provider's buildScene.
 * @param {unknown} source
 */
export function registerBundledMapPackage(source) {
  const pack = validateMapPackage(source);
  const prepared = preparePackage(pack);
  const shipped = bundled.get(pack.id);
  if (shipped) {
    if (shipped.mapRevision !== pack.mapRevision) throw new MapPackageError(pack.id, 'multiple bundled revisions');
    return;
  }
  if (prepared) registerPackage(pack, prepared);
  const key = identity(pack);
  bundled.set(pack.id, { mapRevision: pack.mapRevision, text: prepared?.text ?? JSON.stringify(pack) });
  installed.delete(key);
  installedMeta.delete(key);
  temporary.delete(key);
  pendingUninstalled.delete(key);
  desired.set(pack.id, pack.mapRevision);
  refreshInstalledMapRevisions();
  refreshPlayableMaps();
}

/** Select the revision verified by the room. Only explicit library imports write to storage.
 * @param {MapPackage} pack
 */
export function selectRoomMapPackage(pack) {
  const prepared = preparePackage(pack);
  const previous = mapDefinition(pack.id)?.mapRevision ?? null;
  if (prepared) {
    const bytes = [...temporary.values()].reduce((total, entry) => total + new TextEncoder().encode(entry.text).length, 0);
    if (temporary.size >= limits.installedRevisions || bytes + new TextEncoder().encode(prepared.text).length > limits.installedBytes) {
      throw new MapPackageError(pack.id, 'temporary room maps reached their storage limit');
    }
    registerPackage(pack, prepared);
    temporary.set(prepared.key, { id:pack.id, revision:pack.mapRevision, text:prepared.text });
  }
  if (previous !== pack.mapRevision) {
    if (!roomSelections.has(pack.id)) roomSelections.set(pack.id, previous);
    selectMapRevision(pack.id, pack.mapRevision);
    refreshPlayableMaps();
  }
}

/** @param {string} id */
export function roomMapNeedsRestore(id) {
  const previous = roomSelections.get(id);
  return previous !== undefined && (previous ?? desired.get(id)) !== mapDefinition(id)?.mapRevision;
}

/**
 * Prepare local revision when returning to a map ID that also exists locally (e.g. harbor@2 -> harbor@1).
 * Returns a rollback callback in case building the local revision fails.
 * @param {string} id
 */
export function prepareRoomMapReturn(id) {
  const previous = roomSelections.get(id);
  if (previous === undefined) return () => {};
  const currentRevision = mapDefinition(id)?.mapRevision ?? null;
  const targetRevision = previous ?? desired.get(id);
  if (!targetRevision || targetRevision === currentRevision) return () => {};
  selectMapRevision(id, targetRevision);
  refreshPlayableMaps();
  return () => {
    if (currentRevision) {
      selectMapRevision(id, currentRevision);
      refreshPlayableMaps();
    }
  };
}

/** Unregister installed packages removed during a save restore once they are no longer active.
 * @param {string | null} [preserveCampus]
 */
export function releaseDeferredMapPackages(preserveCampus = getActiveCampus()) {
  let released = false;
  for (const [key, { id, revision }] of pendingUninstalled) {
    if ((preserveCampus && id === preserveCampus) || roomSelections.has(id)) continue;
    pendingUninstalled.delete(key);
    if (installed.has(key) || temporary.has(key)) continue;
    unregisterCampus(id, revision);
    unregisterMapDefinition(id, revision);
    if (!mapDefinition(id) && desired.has(id) && mapDefinition(id, desired.get(id))) {
      selectMapRevision(id, /** @type {string} */ (desired.get(id)));
    }
    released = true;
  }
  if (released) refreshPlayableMaps();
  return released;
}

/** @param {{ preserveCampus?: string | null }} [options] */
export function releaseRoomMapPackages({ preserveCampus = null } = {}) {
  for (const [key, { id, revision }] of temporary) {
    if (preserveCampus && id === preserveCampus) continue;
    temporary.delete(key);
    if (installed.has(key)) continue;
    unregisterCampus(id, revision);
    unregisterMapDefinition(id, revision);
  }
  for (const [id, previous] of roomSelections) {
    if (preserveCampus && id === preserveCampus) continue;
    const revision = previous ?? desired.get(id);
    if (revision) selectMapRevision(id, revision);
    roomSelections.delete(id);
  }
  releaseDeferredMapPackages(preserveCampus ?? getActiveCampus());
  refreshPlayableMaps();
}

/** Activate newly installed revisions on maps that do not have a running scene. */
export function refreshInstalledMapRevisions() {
  const active = getActiveCampus();
  let updated = releaseDeferredMapPackages(active);
  for (const [id, revision] of desired) {
    if (id !== active && !roomSelections.has(id) && mapDefinition(id)?.mapRevision !== revision && selectMapRevision(id, revision)) updated = true;
  }
  if (updated) refreshPlayableMaps();
}

/** @param {unknown} item @param {string} id @param {string} revision */
function hasRevision(item, id, revision) {
  const entry = /** @type {Partial<MapPackage> | null} */ (item);
  return entry?.id === id && entry.mapRevision === revision;
}

/** @param {string | null | undefined} text @returns {unknown[]} */
function storedPackages(text) {
  if (!text || text.length > limits.installedBytes) return [];
  try {
    const data = JSON.parse(text);
    return Array.isArray(data) && data.length <= limits.installedRevisions ? data : [];
  } catch { return []; }
}

/** Reconcile in-memory installed map revisions against storage, deferring teardown only for the active map. */
export function restoreInstalledMapPackages() {
  const storage = getStorage();
  let raw;
  try { raw = storedPackages(storage?.getItem(installedMapPackagesKey)); }
  catch { return { changed: false, added: /** @type {string[]} */ ([]), removed: /** @type {string[]} */ ([]), deferred: /** @type {string[]} */ ([]) }; }

  /** @type {Map<string, { pack: MapPackage, text: string }>} */
  const incoming = new Map();
  /** @type {Map<string, string>} */
  const incomingDesired = new Map();
  for (const item of raw) {
    try {
      const pack = validateMapPackage(item);
      // A formerly downloaded copy may still be present in a 5.0.0 save.
      // Never replace the shipped provider or rewrite the save on restore.
      if (bundled.get(pack.id)?.mapRevision === pack.mapRevision) continue;
      const key = identity(pack);
      incoming.set(key, { pack, text: JSON.stringify(pack) });
      incomingDesired.set(pack.id, pack.mapRevision);
    } catch (error) {
      if (!(error instanceof MapPackageError)) throw error;
    }
  }

  const active = getActiveCampus();
  /** @type {string[]} */
  const added = [];
  /** @type {string[]} */
  const removed = [];
  /** @type {string[]} */
  const deferred = [];
  let changed = false;

  for (const [key, text] of installed) {
    if (incoming.has(key)) continue;
    installed.delete(key);
    installedMeta.delete(key);
    removed.push(key);
    changed = true;
    const split = key.lastIndexOf('@');
    const id = key.slice(0, split);
    const revision = key.slice(split + 1);
    if (temporary.has(key)) continue;
    if (id === active || roomSelections.has(id)) {
      pendingUninstalled.set(key, { id, revision, text });
      deferred.push(key);
    } else {
      pendingUninstalled.delete(key);
      unregisterCampus(id, revision);
      unregisterMapDefinition(id, revision);
    }
  }

  for (const [id, previousRevision] of [...desired.entries()]) {
    if (!incomingDesired.has(id)) {
      const shipped = bundled.get(id);
      if (shipped) desired.set(id, shipped.mapRevision);
      else desired.delete(id);
      if (roomSelections.get(id) === previousRevision) roomSelections.set(id, shipped?.mapRevision ?? null);
    }
  }

  for (const [key, { pack, text }] of incoming) {
    try {
      const prepared = preparePackage(pack);
      pendingUninstalled.delete(key);
      if (prepared) {
        registerPackage(pack, prepared);
        added.push(key);
        changed = true;
      }
      temporary.delete(key);
      if (installed.get(key) !== text) changed = true;
      installed.set(key, text);
      installedMeta.set(key, { id: pack.id, mapRevision: pack.mapRevision, name: pack.name });
      const preferred = bundled.get(pack.id)?.mapRevision ?? pack.mapRevision;
      if (desired.get(pack.id) !== preferred) {
        desired.set(pack.id, preferred);
        changed = true;
      }
    } catch (error) {
      if (!(error instanceof MapPackageError)) throw error;
    }
  }

  for (const [id, revision] of desired) {
    if (id !== active && !roomSelections.has(id) && mapDefinition(id)?.mapRevision !== revision) {
      if (selectMapRevision(id, revision)) changed = true;
    }
  }
  refreshInstalledMapRevisions();
  refreshPlayableMaps();
  return { changed, added, removed, deferred };
}

/** Validate and persist a complete map before exposing it to route, travel, and replay lookups. @param {string} text */
export function installMapPackage(text) {
  const pack = parseMapPackage(text);
  const prepared = preparePackage(pack);
  if (bundled.get(pack.id)?.mapRevision === pack.mapRevision) {
    desired.set(pack.id, pack.mapRevision);
    refreshInstalledMapRevisions();
    return {
      id: pack.id, mapRevision: pack.mapRevision, name: pack.name,
      deferred: mapDefinition(pack.id)?.mapRevision !== pack.mapRevision,
    };
  }
  const storage = getStorage();
  if (!storage) throw new MapPackageError(identity(pack), 'local map storage is unavailable');
  const saved = storedPackages(storage.getItem(installedMapPackagesKey)).filter(item => !hasRevision(item, pack.id, pack.mapRevision));
  const combined = JSON.stringify([...saved, pack]);
  if (saved.length >= limits.installedRevisions || new TextEncoder().encode(combined).length > limits.installedBytes) {
    throw new MapPackageError(identity(pack), 'installed map library reached its storage limit');
  }
  try { storage.setItem(installedMapPackagesKey, combined); }
  catch { throw new MapPackageError(identity(pack), 'could not save the map on this installation'); }
  pendingUninstalled.delete(identity(pack));
  if (prepared) registerPackage(pack, prepared);
  temporary.delete(identity(pack));
  installed.set(identity(pack), JSON.stringify(pack));
  installedMeta.set(identity(pack), { id: pack.id, mapRevision: pack.mapRevision, name: pack.name });
  desired.set(pack.id, pack.mapRevision);
  refreshInstalledMapRevisions();
  refreshPlayableMaps();
  worldState.hooks.scheduleSave?.();
  return {
    id: pack.id, mapRevision: pack.mapRevision, name: pack.name,
    deferred: mapDefinition(pack.id)?.mapRevision !== pack.mapRevision,
  };
}

/**
 * Remove a persisted user-imported map package from local storage and unregister it when inactive.
 * @param {string} id
 * @param {string} revision
 */
export function uninstallMapPackage(id, revision) {
  const key = mapContentKey(id, revision);
  const meta = installedMeta.get(key);
  const text = installed.get(key);
  if (!text || !meta) {
    throw new MapPackageError(key, 'map package is not installed');
  }
  const storage = getStorage();
  if (!storage) throw new MapPackageError(key, 'local map storage is unavailable');
  const library = storedPackages(storage.getItem(installedMapPackagesKey));
  const saved = library.filter(item => {
    if (!hasRevision(item, id, revision)) return true;
    if (JSON.stringify(validateMapPackage(item)) !== text) throw new MapPackageError(key, 'stored revision changed');
    return false;
  });
  if (saved.length === library.length) throw new MapPackageError(key, 'map package is no longer in storage');
  try { storage.setItem(installedMapPackagesKey, JSON.stringify(saved)); }
  catch { throw new MapPackageError(key, 'could not update installed map storage'); }

  installed.delete(key);
  installedMeta.delete(key);

  let fallbackRevision = null;
  for (const entry of installedMeta.values()) {
    if (entry.id === id) fallbackRevision = entry.mapRevision;
  }
  fallbackRevision = bundled.get(id)?.mapRevision ?? fallbackRevision;
  if (fallbackRevision !== null) desired.set(id, fallbackRevision);
  else desired.delete(id);
  if (roomSelections.get(id) === revision) roomSelections.set(id, fallbackRevision);

  const active = getActiveCampus();
  let deferred = false;
  if (!temporary.has(key)) {
    if ((id === active && mapDefinition(id)?.mapRevision === revision) || roomSelections.has(id)) {
      pendingUninstalled.set(key, { id, revision, text });
      deferred = true;
    } else {
      pendingUninstalled.delete(key);
      unregisterCampus(id, revision);
      unregisterMapDefinition(id, revision);
      if (id !== active && fallbackRevision !== null && mapDefinition(id, fallbackRevision)) {
        selectMapRevision(id, fallbackRevision);
      }
      refreshInstalledMapRevisions();
      refreshPlayableMaps();
    }
  }
  worldState.hooks.scheduleSave?.();
  return { id, mapRevision: revision, name: meta.name, deferred };
}
