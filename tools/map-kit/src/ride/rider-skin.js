// @ts-check
import { getStorage } from '../core/state.js';
import sharedRules from '../data/shared-rules.cjs';
import {
  defaultRiderSkin, riderSkinRules, skinAccessories, skinAnimationProfiles,
  skinBoundsRules, skinClasses, skinHeadModes, skinLimbModes, skinProportionRules,
  skinGeometryRules, skinVehicles,
} from '../data/rider-skins.js';

const { SKIN_CONSTANTS: { riderHip: RIDER_HIP }, computeSkinSpecHash, skinModelEnvelope } = sharedRules;

/**
 * @typedef {import('../data/shared-rules.cjs').SkinPrimitiveKind} SkinPrimitiveKind
 * @typedef {{ width: number, height: number, depth: number }} SkinBounds
 * @typedef {{ type: string, anchor: string, scale: number, color?: string }} SkinAccessory
 * @typedef {import('../data/shared-rules.cjs').SkinModelPrimitive} SkinModelPrimitive
 * @typedef {{ version: number, parts: readonly SkinModelPrimitive[] }} SkinModel
 * @typedef {object} SkinSpec
 * @property {number} schemaVersion
 * @property {string} id
 * @property {string} label
 * @property {string} class
 * @property {string} rig
 * @property {Readonly<Record<string, string>>} palette
 * @property {Readonly<SkinModel>} [model]
 * @property {Readonly<Record<string, number>>} proportions
 * @property {string} headMode
 * @property {string} limbMode
 * @property {string} animationProfile
 * @property {readonly SkinAccessory[]} accessories
 * @property {readonly string[]} allowedVehicles
 * @property {Readonly<SkinBounds>} bounds
 * @property {number} triangleBudget
 * @property {string | null} unlock
 * @typedef {{path: string, reason: string, legacyPath?: string}} SkinDiagnostic
 * @typedef {{ valid: boolean, spec: Readonly<SkinSpec> | null, errors: string[], diagnostics: SkinDiagnostic[] }} SkinValidationResult
 * @typedef {{ spec: Readonly<SkinSpec>, confidence: number, unresolved: readonly string[], previewNotes: readonly string[] }} SkinProposal
 * @typedef {{ valid: boolean, proposal: Readonly<SkinProposal> | null, errors: string[], diagnostics: SkinDiagnostic[] }} SkinProposalValidationResult
 * @typedef {{
 *   id: string,
 *   schemaVersion: number,
 *   paint: string,
 *   palette: Record<string, string>,
 *   proportions: Record<string, number>,
 *   model: SkinModel | null,
 *   accessories: SkinAccessory[],
 *   bounds: SkinBounds,
 *   triangleBudget: number,
 *   headMode: string,
 *   limbMode: string,
 *   animationProfile: string,
 * }} SkinAppearance
 */

/** @type {Readonly<Record<string, Readonly<SkinSpec>>>} */
const BUILTIN_SKINS = Object.freeze({ default: defaultRiderSkin });
const REMOVED_SKIN_IDS = new Set(sharedRules.SKIN_CONSTANTS.retiredIds);
export const CUSTOM_SKIN_KEY = 'forzero-rider-skins-v1';
export const DELETED_SKIN_KEY = 'forzero-deleted-rider-skins-v1';
/** @type {Readonly<Record<string, Readonly<SkinSpec>>>} */
let riderSkinRegistry = BUILTIN_SKINS;

/** @returns {Readonly<SkinSpec>[]} */
function readCustomSkinSpecs() {
  const storage = getStorage();
  if (!storage) return Object.values(riderSkinRegistry).filter(spec => spec.class === 'model');
  try {
    const deleted = mergeDeletedSkinIds(storage.getItem(DELETED_SKIN_KEY));
    return parseCustomSkinSpecs(storage.getItem(CUSTOM_SKIN_KEY)).filter(spec => !deleted.has(spec.id));
  } catch { return []; }
}

/**
 * @param {...(string | null | undefined)} records
 * @returns {Set<string>}
 */
export function mergeDeletedSkinIds(...records) {
  const ids = new Set();
  for (const raw of records) {
    try {
      const value = JSON.parse(raw ?? '[]');
      if (!Array.isArray(value)) continue;
      for (const id of value) {
        if (typeof id === 'string' && ID_PATTERN.test(id) && !Object.hasOwn(BUILTIN_SKINS, id)) ids.add(id);
      }
    } catch {}
  }
  return ids;
}

/**
 * @param {unknown} id
 * @returns {boolean}
 */
export function isDeletedLocalSkin(id) {
  if (typeof id !== 'string' || Object.hasOwn(BUILTIN_SKINS, id)) return false;
  try { return mergeDeletedSkinIds(getStorage()?.getItem(DELETED_SKIN_KEY)).has(id); } catch { return false; }
}

/**
 * @param {string | null | undefined} raw
 * @returns {Readonly<SkinSpec>[]}
 */
function parseCustomSkinSpecs(raw) {
  try {
    const value = JSON.parse(raw ?? '[]');
    if (!Array.isArray(value)) return [];
    /** @type {Readonly<SkinSpec>[]} */
    const specs = [];
    for (const item of value) {
      const spec = normalizeSkinSpec(item);
      if (spec?.class === 'model' && !REMOVED_SKIN_IDS.has(spec.id) && !Object.hasOwn(BUILTIN_SKINS, spec.id)) specs.push(spec);
    }
    return specs;
  } catch { return []; }
}

/**
 * @param {readonly Readonly<SkinSpec>[]} [custom]
 * @returns {Readonly<Record<string, Readonly<SkinSpec>>>}
 */
function rebuildRegistry(custom = readCustomSkinSpecs()) {
  /** @type {Record<string, Readonly<SkinSpec>>} */
  const next = { ...BUILTIN_SKINS };
  for (const spec of custom) {
    if (spec?.id && !Object.hasOwn(BUILTIN_SKINS, spec.id)) next[spec.id] = spec;
  }
  riderSkinRegistry = Object.freeze(next);
  return riderSkinRegistry;
}

export { riderSkinRegistry };

/** @returns {Readonly<Record<string, string>>} */
export function riderSkinChoices() {
  return Object.freeze(Object.fromEntries(Object.entries(riderSkinRegistry).map(([id, spec]) => [id, spec.label])));
}

/**
 * @param {unknown} value
 * @returns {string}
 */
export function knownSkinId(value) {
  return typeof value === 'string' && Object.hasOwn(riderSkinRegistry, value) ? value : 'default';
}

/**
 * Resolve the effective SkinSpec for a local/Ghost/online rider profile.
 * @param {{ skinId?: unknown, skinSpec?: unknown } | null | undefined} profile
 * @param {boolean} [allowPalette] Include embedded palette/accessory appearances used in older ghosts.
 * @returns {Readonly<SkinSpec>}
 */
export function skinForProfile(profile, allowPalette = false) {
  const id = knownSkinId(profile?.skinId);
  const declared = normalizeSkinSpec(profile?.skinSpec);
  if (declared && (allowPalette || declared.class === 'model') && !REMOVED_SKIN_IDS.has(declared.id) && profile?.skinId === declared.id) return declared;
  return riderSkinRegistry[id] ?? defaultRiderSkin;
}

/**
 * Compute the deterministic `fnv1a-xxxxxxxx` hash for a validated SkinSpec.
 * @param {unknown} input
 * @returns {string | null}
 */
export function skinSpecHash(input) {
  const spec = normalizeSkinSpec(input);
  return spec ? computeSkinSpecHash(spec) : null;
}

export function refreshRiderSkinRegistry() {
  return rebuildRegistry();
}

/**
 * Merge a backed-up library and recover a selected model embedded in older saves.
 * @param {string | null | undefined} raw
 * @param {string | null | undefined} existing
 * @param {{skinId?: unknown, skinSpec?: unknown} | null} profile
 * @param {boolean} preferIncoming
 * @param {ReadonlySet<string>} [deleted]
 * @returns {string | null}
 */
export function restoredRiderSkinLibrary(raw, existing, profile, preferIncoming, deleted = new Set()) {
  const incoming = parseCustomSkinSpecs(raw);
  const embedded = skinForProfile(profile);
  const custom = new Map(parseCustomSkinSpecs(existing).map(spec => [spec.id, spec]));
  for (const spec of incoming) if (preferIncoming || !custom.has(spec.id)) custom.set(spec.id, spec);
  if (embedded.class === 'model' && embedded.id === profile?.skinId && !custom.has(embedded.id) && !Object.hasOwn(BUILTIN_SKINS, embedded.id)) {
    custom.set(embedded.id, embedded);
  }
  for (const id of deleted) custom.delete(id);
  return custom.size ? JSON.stringify([...custom.values()]) : null;
}

/**
 * @param {readonly Readonly<SkinSpec>[]} custom
 * @param {{id: string, deleted: boolean}} [deletion]
 * @returns {boolean}
 */
function persistCustomSkinSpecs(custom, deletion) {
  const storage = getStorage();
  if (storage) {
    let previous = null, changed = false;
    try {
      if (deletion) {
        previous = storage.getItem(DELETED_SKIN_KEY);
        const deleted = mergeDeletedSkinIds(previous);
        if (deletion.deleted !== deleted.has(deletion.id)) {
          if (deletion.deleted) deleted.add(deletion.id);
          else deleted.delete(deletion.id);
          if (deleted.size) storage.setItem(DELETED_SKIN_KEY, JSON.stringify([...deleted]));
          else storage.removeItem(DELETED_SKIN_KEY);
          changed = true;
        }
      }
      if (custom.length) storage.setItem(CUSTOM_SKIN_KEY, JSON.stringify(custom));
      else storage.removeItem(CUSTOM_SKIN_KEY);
    } catch {
      if (changed) {
        try {
          if (previous === null) storage.removeItem(DELETED_SKIN_KEY);
          else storage.setItem(DELETED_SKIN_KEY, previous);
        } catch { rebuildRegistry(); }
      }
      return false;
    }
  }
  rebuildRegistry(custom);
  return true;
}

/** @param {string} id @returns {boolean} */
export function reservedSkinId(id) {
  return REMOVED_SKIN_IDS.has(id) || Object.hasOwn(BUILTIN_SKINS,id);
}

/**
 * Validate and persist a custom model SkinSpec into localStorage and the active registry.
 * @param {unknown} input
 * @returns {Readonly<{ spec: Readonly<SkinSpec>, hash: string | null }> | null}
 */
export function registerSkinSpec(input) {
  const spec = normalizeSkinSpec(input);
  if (!spec || spec.class !== 'model' || reservedSkinId(spec.id)) return null;
  const custom = readCustomSkinSpecs().filter(item => item.id !== spec.id);
  custom.push(spec);
  if (!persistCustomSkinSpecs(custom, { id: spec.id, deleted: false })) return null;
  return Object.freeze({ spec, hash: skinSpecHash(spec) });
}

/**
 * Rename a saved custom skin and recompute its canonical hash.
 * @param {unknown} id
 * @param {unknown} label
 * @returns {Readonly<{ spec: Readonly<SkinSpec>, hash: string | null }> | null}
 */
export function renameSkinSpec(id, label) {
  if (typeof id !== 'string' || Object.hasOwn(BUILTIN_SKINS, id) || typeof label !== 'string') return null;
  const name = label.trim();
  if (!name || name.length > riderSkinRules.maxLabelLength) return null;
  const custom = readCustomSkinSpecs();
  const index = custom.findIndex(spec => spec.id === id);
  if (index === -1) return null;
  const spec = Object.freeze({ ...custom[index], label: name });
  custom[index] = spec;
  if (!persistCustomSkinSpecs(custom)) return null;
  return Object.freeze({ spec, hash: skinSpecHash(spec) });
}

/**
 * Remove a registered custom skin id from localStorage and the active registry.
 * @param {unknown} id
 * @returns {boolean}
 */
export function removeSkinSpec(id) {
  if (typeof id !== 'string' || Object.hasOwn(BUILTIN_SKINS, id)) return false;
  const custom = readCustomSkinSpecs();
  const remaining = custom.filter(spec => spec.id !== id);
  return remaining.length < custom.length && persistCustomSkinSpecs(remaining, { id, deleted: true });
}

const HEX_COLOR = /^#[0-9a-f]{6}$/i;
const ID_PATTERN = new RegExp(sharedRules.SKIN_CONSTANTS.skinIdPattern);
const ACCESSORY_ANCHORS = new Set(['body', 'head', 'back', 'leftHand', 'rightHand']);
const PROP_KEYS = Object.keys(skinProportionRules);
const BOUNDS_KEYS = Object.keys(skinBoundsRules);
const MODEL_PRIMITIVES = new Set(Object.keys(riderSkinRules.modelTriangleCosts));
const { SKIN_CONSTANTS: skinLimits } = sharedRules;
const MODEL_MATERIAL = new RegExp(skinLimits.materialPattern);
const MODEL_ID = new RegExp(skinLimits.partIdPattern);
const MODEL_ANCHORS = new Set(skinLimits.modelAnchors);
const FORBIDDEN_MODEL_PART = new RegExp(skinLimits.forbiddenPartPattern, 'i');

/**
 * @param {unknown} value
 * @param {readonly number[]} range
 * @returns {value is number}
 */
const numberIn = (value, [min, max]) => typeof value === 'number' && Number.isFinite(value) && value >= min && value <= max;
/** @template T @param {T} value @returns {T} */
const clone = value => JSON.parse(JSON.stringify(value));

/**
 * @param {string} path
 * @param {string} message
 * @param {string} [legacyPath]
 */
function error(path, message, legacyPath) { return { path, reason:message, ...(legacyPath && {legacyPath}) }; }

/** @param {SkinDiagnostic[]} diagnostics */
const formatDiagnostics = diagnostics => diagnostics.map(({ path, reason, legacyPath = path }) => legacyPath ? legacyPath + ': ' + reason : reason);

/**
 * @param {unknown} value
 * @param {SkinDiagnostic[]} errors
 * @returns {Record<string, string>}
 */
function normalizePalette(value, errors) {
  if (!value || typeof value !== 'object' || Array.isArray(value)) {
    errors.push(error('palette', '必须是颜色对象'));
    return {};
  }
  /** @type {Record<string, string>} */
  const palette = {};
  for (const [key, color] of Object.entries(value).slice(0, riderSkinRules.maxPaletteEntries)) {
    if (!MODEL_MATERIAL.test(key) || typeof color !== 'string' || !HEX_COLOR.test(color)) {
      errors.push(error(`palette.${key}`, '必须是 #RRGGBB 颜色'));
      continue;
    }
    palette[key] = color.toLowerCase();
  }
  if (Object.keys(value).length > riderSkinRules.maxPaletteEntries) errors.push(error('palette', '颜色项过多'));
  return palette;
}

/**
 * @param {unknown} value
 * @param {SkinDiagnostic[]} errors
 * @returns {Record<string, number> | null}
 */
function normalizeProportions(value, errors) {
  if (!value || typeof value !== 'object' || Array.isArray(value)) {
    errors.push(error('proportions', '必须是比例对象'));
    return null;
  }
  const raw = /** @type {Record<string, unknown>} */ (value);
  const rules = /** @type {Readonly<Record<string, readonly number[]>>} */ (skinProportionRules);
  const defaults = /** @type {Readonly<Record<string, number>>} */ (defaultRiderSkin.proportions);
  /** @type {Record<string, number>} */
  const proportions = {};
  for (const key of PROP_KEYS) {
    const fallback = defaults[key];
    const number = raw[key] ?? fallback;
    if (!numberIn(number, rules[key])) errors.push(error(`proportions.${key}`, '超出允许范围'));
    proportions[key] = /** @type {number} */ (number);
  }
  return proportions;
}

/**
 * @param {unknown} value
 * @param {SkinDiagnostic[]} errors
 * @returns {SkinBounds | null}
 */
function normalizeBounds(value, errors) {
  if (!value || typeof value !== 'object' || Array.isArray(value)) {
    errors.push(error('bounds', '必须是包围盒对象'));
    return null;
  }
  const raw = /** @type {Record<string, unknown>} */ (value);
  const rules = /** @type {Readonly<Record<string, readonly number[]>>} */ (skinBoundsRules);
  /** @type {Record<string, number>} */
  const bounds = {};
  for (const key of BOUNDS_KEYS) {
    const number = raw[key];
    if (!numberIn(number, rules[key])) errors.push(error(`bounds.${key}`, '超出允许范围'));
    bounds[key] = /** @type {number} */ (number);
  }
  return /** @type {SkinBounds} */ (bounds);
}

/**
 * @param {unknown} value
 * @param {number} index
 * @param {SkinDiagnostic[]} errors
 * @returns {SkinAccessory | null}
 */
function normalizeAccessory(value, index, errors) {
  const source = /** @type {Record<string, any>} */ (typeof value === 'string' ? { type: value } : value);
  if (!source || typeof source !== 'object' || Array.isArray(source) || typeof source.type !== 'string' || !skinAccessories.includes(source.type)) {
    errors.push(error(`accessories[${index}]`, '不是已登记的配饰类型'));
    return null;
  }
  const anchor = source.anchor ?? (source.type === 'eye' || source.type === 'antenna' ? 'head' : 'body');
  const scale = source.scale ?? 1;
  const color = source.color ?? null;
  if (typeof anchor !== 'string' || !ACCESSORY_ANCHORS.has(anchor)) errors.push(error(`accessories[${index}].anchor`, '挂点未登记'));
  if (!numberIn(scale, [0.5, 1.5])) errors.push(error(`accessories[${index}].scale`, '必须在 0.5–1.5'));
  if (color !== null && (typeof color !== 'string' || !HEX_COLOR.test(color))) errors.push(error(`accessories[${index}].color`, '必须是 #RRGGBB 颜色'));
  return { type: source.type, anchor, scale, ...(typeof color === 'string' && color ? { color: color.toLowerCase() } : {}) };
}

/**
 * @param {unknown} value
 * @param {SkinDiagnostic[]} errors
 * @returns {string[]}
 */
function normalizedVehicles(value, errors) {
  const vehicles = Array.isArray(value) ? [...new Set(value)] : [...skinVehicles];
  if (!vehicles.length || vehicles.some(vehicle => !skinVehicles.includes(vehicle))) errors.push(error('allowedVehicles', '包含未知车型或为空'));
  return vehicles;
}

/**
 * @param {unknown} value
 * @param {number} length
 * @param {string} path
 * @param {SkinDiagnostic[]} errors
 * @param {readonly number[]} [limits]
 * @returns {number[]}
 */
function finiteVector(value, length, path, errors, limits = skinLimits.coordinateRange) {
  if (!Array.isArray(value) || value.length !== length) {
    errors.push(error(path, `必须是 ${length} 个数字`));
    return Array(length).fill(0);
  }
  return value.map((item, index) => {
    if (!numberIn(item, limits)) {
      errors.push(error(`${path}[${index}]`, `必须是 ${limits[0]}–${limits[1]} 范围内的数字`));
      return typeof item === 'number' && Number.isFinite(item) ? item : 0;
    }
    return item;
  });
}

/**
 * @param {unknown} value
 * @param {SkinDiagnostic[]} errors
 * @returns {(SkinModel & {sourceIndexes: number[]}) | null}
 */
function normalizeModel(value, errors) {
  if (value == null) return null;
  if (!value || typeof value !== 'object' || Array.isArray(value)) {
    errors.push(error('model', '必须是声明式模型对象'));
    return null;
  }
  const raw = /** @type {Record<string, any>} */ (value);
  const version = raw.version ?? 1;
  if (version !== 1) errors.push(error('model.version', '模型版本不支持'));
  if (!Array.isArray(raw.parts) || raw.parts.length < 2 || raw.parts.length > riderSkinRules.maxModelParts) {
    errors.push(error('model.parts', `必须包含 2–${riderSkinRules.maxModelParts} 个白名单图元`));
    return null;
  }
  /** @type {Set<string>} */
  const ids = new Set();
  /** @type {SkinModelPrimitive[]} */
  const parts = [];
  const sourceIndexes = [];
  for (const [index, source] of raw.parts.entries()) {
    const path = `model.parts[${index}]`;
    if (!source || typeof source !== 'object' || Array.isArray(source)) { errors.push(error(path, '图元格式无效')); continue; }
    const id = typeof source.id === 'string' && MODEL_ID.test(source.id) ? source.id : '';
    const primitive = source.primitive;
    const material = typeof source.material === 'string' && MODEL_MATERIAL.test(source.material) ? source.material : '';
    const anchor = source.anchor == null ? null : source.anchor;
    if (!id || ids.has(id) || FORBIDDEN_MODEL_PART.test(id)) errors.push(error(`${path}.id`, '图元 id 无效、重复或包含禁用的头盔/背包部件'));
    if (!MODEL_PRIMITIVES.has(primitive)) errors.push(error(`${path}.primitive`, '图元类型未登记'));
    if (!material) errors.push(error(`${path}.material`, '材质名无效'));
    if (anchor !== null && !MODEL_ANCHORS.has(anchor)) errors.push(error(`${path}.anchor`, '挂点未登记'));
    ids.add(id);
    /** @type {SkinModelPrimitive} */
    const part = { id, primitive, material, yaw: 0, roll: 0, ...(anchor ? { anchor } : {}) };
    if (primitive === 'tube') {
      part.from = finiteVector(source.from, 3, `${path}.from`, errors);
      part.to = finiteVector(source.to, 3, `${path}.to`, errors);
      part.radius = source.radius;
      part.radius2 = source.radius2 ?? part.radius;
      if (!numberIn(part.radius, skinLimits.radiusRange)) errors.push(error(path + '.radius', '半径必须在 0.004–0.45'));
      if (source.radius2 != null && !numberIn(part.radius2, skinLimits.radiusRange)) errors.push(error(path + '.radius2', '半径必须在 0.004–0.45'));
    } else {
      part.center = finiteVector(source.center, 3, `${path}.center`, errors);
      part.size = finiteVector(source.size ?? source.radii, 3, `${path}.${source.size == null && source.radii != null ? 'radii' : 'size'}`, errors, skinLimits.sizeRange);
    }
    part.yaw = source.yaw ?? 0;
    part.roll = source.roll ?? 0;
    for (const axis of /** @type {const} */ (['yaw','roll'])) {
      if (!numberIn(part[axis], [-Math.PI * 4,Math.PI * 4])) errors.push(error(path + '.' + axis, '旋转必须是有限数字且绝对值不超过 4π'));
    }
    sourceIndexes.push(index);
    parts.push(part);
  }
  for (const required of ['body', 'head']) if (!ids.has(required)) errors.push(error('model.parts', `缺少 ${required} 图元`));
  return { version, parts, sourceIndexes };
}

/**
 * @param {SkinModel & {sourceIndexes:number[]}} model
 * @param {Record<string, number>} proportions
 * @param {SkinBounds} bounds
 * @param {SkinDiagnostic[]} errors
 */
function validateModelEnvelope(model, proportions, bounds, errors) {
  const envelope = skinModelEnvelope(model.parts, proportions);
  const [minX, minY, minZ] = envelope.low, [maxX, maxY, maxZ] = envelope.high;
  /** @type {Record<keyof SkinBounds, number>} */
  const actual = { depth: maxX - minX, height: maxY - minY, width: maxZ - minZ };
  const rules = /** @type {Record<string, any>} */ (skinGeometryRules);
  for (const key of /** @type {const} */ (['depth', 'height', 'width'])) {
    if (!numberIn(actual[key], rules[key])) errors.push(error(`model.envelope.${key}`, '超出骑手安全外包络范围'));
    if (actual[key] > bounds[key]) errors.push(error(`model.envelope.${key}`, '超过 bounds 声明的最终尺寸'));
  }
  const body = envelope.partBounds.get('body'), head = envelope.partBounds.get('head');
  const partPath = (/** @type {string} */ id) => 'model.parts[' + model.sourceIndexes[model.parts.findIndex(part => part.id === id)] + ']';
  /** @type {Array<[string, SkinModelPrimitive | undefined]>} */
  const coreParts = [
    ['body', model.parts.find(item => item.id === 'body')],
    ['head', model.parts.find(item => item.id === 'head')],
  ];
  for (const [id, part] of coreParts) {
    if (!part) continue;
    if (part.primitive === 'tube') {
      errors.push(error(partPath(id), '主体和头部必须使用 ellipsoid、box 或 bevel-box 图元', `model.parts.${id}`));
      continue;
    }
    const rule = rules[`${id}${part.primitive === 'ellipsoid' ? 'Ellipsoid' : 'Box'}`];
    if (rule && part.size) {
      part.size.forEach((value, axis) => {
        if (!numberIn(value, rule[axis])) errors.push(error(`${partPath(id)}.size[${axis}]`, '主体或头部尺寸超出安全范围', `model.parts.${id}.size[${axis}]`));
      });
    }
    const centerRule = rules[`${id}Center`];
    part.center?.forEach((value, axis) => {
      if (!numberIn(value, centerRule[axis])) errors.push(error(`${partPath(id)}.center[${axis}]`, '主体或头部中心超出安全范围', `model.parts.${id}.center[${axis}]`));
    });
  }
  if (body) {
    const span = Math.max(...body.high.map((value, axis) => value - body.low[axis]));
    if (!numberIn(span, skinGeometryRules.bodySpan)) errors.push(error(partPath('body'), '主体尺寸过大或过小', 'model.parts.body'));
  }
  if (head) {
    const span = Math.max(...head.high.map((value, axis) => value - head.low[axis]));
    if (!numberIn(span, skinGeometryRules.headSpan)) errors.push(error(partPath('head'), '头部尺寸过大或过小', 'model.parts.head'));
  }
  const offset = skinGeometryRules.hipOffset;
  const depthLimit = Math.max(bounds.depth * offset.xFactor, offset.xMinimum);
  const widthLimit = bounds.width * offset.zFactor, heightLimit = bounds.height * offset.yFactor;
  if (Math.max(Math.abs(minX - RIDER_HIP[0]), Math.abs(maxX - RIDER_HIP[0])) > depthLimit) errors.push(error('model.envelope.x', '主体偏离座位髋部'));
  if (Math.max(Math.abs(minY - RIDER_HIP[1]), Math.abs(maxY - RIDER_HIP[1])) > heightLimit) errors.push(error('model.envelope.y', '主体高度偏离共享骑手范围'));
  if (Math.max(Math.abs(minZ), Math.abs(maxZ)) > widthLimit) errors.push(error('model.envelope.z', '主体横向宽度偏离共享骑手范围'));
}

/**
 * @param {unknown} input
 * @returns {{ spec: Readonly<SkinSpec> | null, errors: SkinDiagnostic[] }}
 */
function parseSkinSpec(input) {
  if (!input || typeof input !== 'object' || Array.isArray(input)) {
    return { spec: null, errors: [error('', 'SkinSpec 必须是 JSON 对象')] };
  }
  const raw = /** @type {Record<string, any>} */ (input);
  /** @type {SkinDiagnostic[]} */
  const errors = [];
  if (raw.schemaVersion===2) return sharedRules.parseSkinV2(raw);
  const schemaVersion = raw.schemaVersion ?? riderSkinRules.schemaVersion;
  if (schemaVersion !== riderSkinRules.schemaVersion) errors.push(error('schemaVersion', '版本不支持'));
  const id = typeof raw.id === 'string' ? raw.id.trim().toLowerCase() : '';
  if (!ID_PATTERN.test(id)) errors.push(error('id', '格式不合法'));
  // Keep imported labels and their canonical hashes compatible with the LAN protocol.
  const label = typeof raw.label === 'string' && raw.label.trim().length <= riderSkinRules.maxModelLabelLength
    ? raw.label.trim() : id;
  const skinClass = raw.class;
  if (!skinClasses.includes(skinClass)) errors.push(error('class', '类型不支持'));
  if (raw.rig !== riderSkinRules.rig) errors.push(error('rig', '动作骨架不支持'));
  const palette = normalizePalette(raw.palette, errors);
  const modelStart = errors.length;
  const model = normalizeModel(raw.model, errors);
  const validParts = errors.length === modelStart;
  if (skinClass === 'model' && !model) errors.push(error('model', 'model 类型必须包含声明式模型'));
  if (model) {
    for (const [index, part] of model.parts.entries()) {
      if (!Object.hasOwn(palette, part.material)) errors.push(error(`model.parts[${model.sourceIndexes[index]}].material`, '材质必须引用 palette 中的颜色'));
    }
  }
  const scaleStart = errors.length;
  const proportions = normalizeProportions(raw.proportions, errors);
  const bounds = normalizeBounds(raw.bounds, errors);
  const validScale = errors.length === scaleStart;
  const headMode = raw.headMode;
  const limbMode = raw.limbMode;
  const animationProfile = raw.animationProfile;
  if (!skinHeadModes.includes(headMode)) errors.push(error('headMode', '模式不支持'));
  if (!skinLimbModes.includes(limbMode)) errors.push(error('limbMode', '模式不支持'));
  if (!skinAnimationProfiles.includes(animationProfile)) errors.push(error('animationProfile', '动作不支持'));
  const accessoriesInput = raw.accessories ?? [];
  if (!Array.isArray(accessoriesInput) || accessoriesInput.length > riderSkinRules.maxAccessories) errors.push(error('accessories', '配饰数量超限'));
  /** @type {SkinAccessory[]} */
  const accessories = Array.isArray(accessoriesInput)
    ? /** @type {SkinAccessory[]} */ (accessoriesInput.slice(0, riderSkinRules.maxAccessories).map((item, index) => normalizeAccessory(item, index, errors)).filter(Boolean))
    : [];
  const allowedVehicles = normalizedVehicles(raw.allowedVehicles, errors);
  const triangleBudget = raw.triangleBudget;
  if (!Number.isInteger(triangleBudget) || triangleBudget < 1 || triangleBudget > riderSkinRules.maxTriangleBudget) errors.push(error('triangleBudget', '面数预算超限'));
  const modelTriangles = model && validParts ? sharedRules.skinTriangleCount(model.parts) : 0;
  if (model && Number.isInteger(triangleBudget) && modelTriangles > triangleBudget) {
    errors.push(error('model.parts', `声明式图元预计 ${modelTriangles} 三角面，超过 triangleBudget ${triangleBudget}`));
  }
  if (model && validParts && validScale && proportions && bounds) validateModelEnvelope(model, proportions, bounds, errors);
  const unlock = raw.unlock == null ? null : typeof raw.unlock === 'string' && raw.unlock.length <= 80 ? raw.unlock : null;
  if (raw.unlock != null && unlock === null) errors.push(error('unlock', '解锁条件格式不合法'));
  if (errors.length || !proportions || !bounds) return { spec: null, errors };
  return {
    spec: Object.freeze({
      schemaVersion,
      id,
      label,
      class: skinClass,
      rig: riderSkinRules.rig,
      palette: Object.freeze(palette),
      ...(model ? { model: Object.freeze({ version: model.version, parts: Object.freeze(model.parts.map(part => Object.freeze(part))) }) } : {}),
      proportions: Object.freeze(proportions),
      headMode,
      limbMode,
      animationProfile,
      accessories: Object.freeze(accessories),
      allowedVehicles: Object.freeze(allowedVehicles),
      bounds: Object.freeze(bounds),
      triangleBudget,
      unlock,
    }),
    errors: [],
  };
}

/**
 * Normalize and validate a declarative SkinSpec. Returns null for unsafe data.
 * @param {unknown} input
 * @returns {Readonly<SkinSpec> | null}
 */
export function normalizeSkinSpec(input) {
  return parseSkinSpec(input).spec;
}

/**
 * Validate a SkinSpec and return field-level validation errors.
 * @param {unknown} input
 * @returns {SkinValidationResult}
 */
export function validateSkinSpec(input) {
  const { spec, errors } = parseSkinSpec(input);
  return { valid: spec !== null, spec, errors:formatDiagnostics(errors), diagnostics:errors };
}

/**
 * Validate the JSON envelope produced by an offline AI SkinModelSpec tool.
 * @param {unknown} input
 * @returns {SkinProposalValidationResult}
 */
export function validateSkinProposal(input) {
  if (!input || typeof input !== 'object' || Array.isArray(input)) {
    const diagnostics = [error('', 'SkinProposal 必须是 JSON 对象')];
    return { valid: false, proposal: null, errors:formatDiagnostics(diagnostics), diagnostics };
  }
  const raw = /** @type {Record<string, any>} */ (input);
  /** @type {SkinDiagnostic[]} */
  const errors = [];
  const confidence = raw.confidence;
  if (typeof confidence !== 'number' || !Number.isFinite(confidence) || confidence < 0 || confidence > 1) {
    errors.push(error('confidence', '必须在 0–1'));
  }
  const { spec, errors: specErrors } = parseSkinSpec(raw.spec);
  errors.push(...specErrors.map(issue => error(issue.path ? 'spec.' + issue.path : 'spec', issue.reason, issue.legacyPath ?? issue.path)));
  if (errors.length || !spec) {
    return { valid: false, proposal: null, errors:formatDiagnostics(errors), diagnostics:errors };
  }
  const unresolved = Array.isArray(raw.unresolved) ? raw.unresolved.filter(item => typeof item === 'string').slice(0, riderSkinRules.maxUnresolvedEntries) : [];
  const previewNotes = Array.isArray(raw.previewNotes) ? raw.previewNotes.filter(item => typeof item === 'string').slice(0, riderSkinRules.maxUnresolvedEntries) : [];
  return {
    valid: true,
    proposal: Object.freeze({ spec, confidence, unresolved: Object.freeze(unresolved), previewNotes: Object.freeze(previewNotes) }),
    errors: [], diagnostics: [],
  };
}

/**
 * @param {unknown} input
 * @returns {Readonly<SkinProposal> | null}
 */
export function normalizeSkinProposal(input) {
  return validateSkinProposal(input).proposal;
}

/**
 * @param {unknown} input
 * @returns {boolean}
 */
export function isSkinSpec(input) {
  return normalizeSkinSpec(input) !== null;
}

/**
 * Build a cache key including schema version, spec digest, and render quality tier.
 * @param {unknown} input
 * @param {string} [quality]
 * @returns {string | null}
 */
export function skinCacheKey(input, quality = 'default') {
  const spec = normalizeSkinSpec(input);
  return spec ? `${spec.id}@${spec.schemaVersion}:${skinSpecHash(spec)}:${String(quality).slice(0, 16)}` : null;
}

/**
 * Project a validated SkinSpec into mutable plain objects consumed by 3D mesh builders.
 * @param {unknown} input
 * @returns {SkinAppearance | null}
 */
export function skinAppearance(input) {
  const spec = normalizeSkinSpec(input);
  if (!spec) return null;
  return {
    id: spec.id,
    schemaVersion: spec.schemaVersion,
    paint: spec.palette.body ?? defaultRiderSkin.palette.body,
    palette: { ...spec.palette },
    proportions: clone(spec.proportions),
    model: spec.model ? clone(spec.model) : null,
    accessories: clone(/** @type {SkinAccessory[]} */ (spec.accessories)),
    bounds: clone(spec.bounds),
    triangleBudget: spec.triangleBudget,
    headMode: spec.headMode,
    limbMode: spec.limbMode,
    animationProfile: spec.animationProfile,
  };
}

/**
 * Strip markdown fences, zero-width chars, and escaped newlines before JSON.parse.
 * @param {unknown} raw
 * @returns {string}
 */
export function extractSkinJsonText(raw) {
  if (typeof raw !== 'string') return '';
  const trimmed = raw.trim();
  if (!trimmed) return '';
  try {
    JSON.parse(trimmed);
    return trimmed;
  } catch {}
  const cleaned = trimmed
    .replace(/^\uFEFF/, '')
    .replace(/[\u200B-\u200D\u2060]/g, '')
    .replace(/\u00A0/g, ' ')
    .replace(/^(?:```[a-zA-Z0-9_-]*[ \t]*\r?\n)/, '')
    .replace(/\r?\n```[ \t]*$/, '')
    .replace(/&#x20;|&#32;|&nbsp;/gi, ' ')
    .replace(/[ \t]*\\[ \t]*(\r?\n)/g, '$1')
    .trim();
  try {
    JSON.parse(cleaned);
    return cleaned;
  } catch {}
  const start = cleaned.indexOf('{');
  const end = cleaned.lastIndexOf('}');
  if (start >= 0 && end > start) return cleaned.slice(start, end + 1).trim();
  return cleaned;
}

/**
 * @param {Readonly<SkinSpec> | null | undefined} skin
 * @param {string} vehicle
 * @returns {boolean}
 */
export function skinAllowedOnVehicle(skin, vehicle) {
  return Boolean(skin && skin.id !== 'default' && (!Array.isArray(skin.allowedVehicles) || skin.allowedVehicles.includes(vehicle)));
}

export { ACCESSORY_ANCHORS, MODEL_ANCHORS, MODEL_PRIMITIVES };

// A saved library goes through the same validator as an imported skin.
rebuildRegistry();
