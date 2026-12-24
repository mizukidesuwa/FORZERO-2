// @ts-check
// Preserve registered map names as translation keys.
/** @type {ReadonlyMap<string,string>} */
export const displayNames = new Map([
  ['从田径场东路上碎石坡，穿过文化活动中心南侧树林，滑降至环教路。', '从田径场东路上碎石坡，穿过文化活动中心南侧树林，下到环教路。'],
  ['香港 · 大潭笃水塘 & 柏架山道', '香港大潭笃水塘与柏架山道'],
  ['大潭笃水塘 · 百年抽水站', '大潭笃水塘百年抽水站'],
  ['深圳 · 粤海校区', '深圳粤海校区'],
  ['软件基地 · 白石路', '软件基地 白石路'],
  ['IOE · 西侧步道', 'IOE 西侧步道'],
  ['Heel’s · 商业街', 'Heel’s 商业街'],
  ['Root · 商业街北', 'Root 商业街北'],
  ['大英博物馆 · Montague', '大英博物馆 Montague'],
  ['粤剧大观园 · 游廊', '粤剧大观园游廊'],
  ['华润大厦 · 春笋', '华润大厦 春笋'],
  ['地铁 · Circle / Hammersmith & City / Metropolitan', '地铁 Circle / Hammersmith & City / Metropolitan'],
  ['碎石连弯 · 提前刹车', '碎石连弯 提前刹车'],
  ['深圳大学 · 粤海校区', '深圳大学粤海校区'],
  ['伦敦 · Bloomsbury', '伦敦 Bloomsbury'],
  ['伦敦 · UCL', '伦敦 UCL'],
  ['佛山顺德 · 顺峰山公园', '顺峰山公园'],
  ['华南 · 栖霭湖山道', '栖霭湖山道'],
  ['广东工业大学 · 大学城校区', '广东工业大学大学城校区'],
  ['郑州大学 · 主校区', '郑州大学主校区'],
  ['汇典楼 · 北馆', '汇典楼北馆'],
  ['荔香公园 · 南山明珠', '荔香公园'],
  ['UCL · Main Quad', 'UCL Main Quad'],
  ['汇智楼 · 南馆', '汇智楼南馆'],
  ['科技南楼 · 立德 A', '科技南楼 立德 A'],
  ['Southizzahut 大厦 · 深南大道', 'Southizzahut 大厦 深南大道'],
  ['IOE · Bedford Way', 'IOE Bedford Way'],
  ['British Museum · Montague', 'British Museum Montague'],
  ['UCLH · Euston Road', 'UCLH Euston Road'],
  ['UCL 医学区 · Huntley St', 'UCL 医学区 Huntley St'],
  ['SOAS · Brunei Gallery', 'SOAS Brunei Gallery'],
  ['大英博物馆 · Montague Pl', '大英博物馆 Montague Pl'],
]);

/** @type {ReadonlyMap<string,readonly [string,string]>} */
export const menuMapNames = new Map([
  ['tai-tam-tuk', ['香港', 'Hong Kong']],
  ['szu', ['深圳大学', 'Shenzhen University']], ['ucl', ['伦敦', 'London']],
  ['gdut', ['广东工业大学', 'GDUT']], ['zzu', ['郑州大学', 'ZZU']],
  ['whut', ['武汉理工大学', 'WHUT']], ['shunde2', ['栖霭湖山道', 'Mistperch Lake']],
]);

export const interfaceScale = Object.freeze({ min: 50, max: 150, step: 5, normal: 100 });
export const stickSizeRange = Object.freeze({ ...interfaceScale, max: 300 });
/** @param {unknown} value */
export function knownHudDetail(value) {
  return value==='compact'||value==='detailed'?value:'auto';
}
export const soundVolumeRange = Object.freeze({ min: 0, max: 100, step: 1, defaultValue: 100 });
export const preferredAudioSampleRate = 48000;

/** @param {unknown} value @returns {number} */
export function knownSoundVolume(value) {
  const { min, max, defaultValue } = soundVolumeRange;
  return typeof value === 'number' && Number.isFinite(value) ? Math.min(max, Math.max(min, Math.round(value))) : defaultValue;
}

export const desktopSaveTiming = Object.freeze({ debounceMs: 400, retryMs: 5000, timeoutMs: 8000, pendingConflictRetries: 3 });
export const mapWorkshopTiming = Object.freeze({ deleteConfirmMs: 5000, downloadRevokeMs: 1000 });

export const cameraViews = Object.freeze({
  third: { tag: '3P', label: '第三人称' },
  first: { tag: '1P', label: '第一人称' },
  second: { tag: '2P', label: '第二人称（前方回看）' },
  side: { tag: 'SIDE', label: '侧面跟拍' },
});

/** @param {unknown} value @returns {keyof typeof cameraViews} */
export function knownCameraView(value) {
  return typeof value === 'string' && Object.hasOwn(cameraViews, value) ? /** @type {keyof typeof cameraViews} */ (value) : 'third';
}

export const alternateCamera = Object.freeze({
  // Lens height above the rider position in world meters.
  first: Object.freeze({
    eye: { bike: 1.78, ebike: 1.72, trail: 1.82, chair: 1.42 },
    forward: .18, look: 14, near: .20, fov: 1.02, portraitFov: 1.15,
    // Aim at the road, in radians. Keep the horizon level through turns.
    gazeDown: 6 * Math.PI / 180, slopeWeight: .82, maxSlope: 13 * Math.PI / 180,
    leadSeconds: .11, maxLead: 5 * Math.PI / 180, leadSpeed: 7,
    tuckDrop: .12, standRise: .05, response: 10,
  }),
  second: { forward: 6, side: .7, height: 2.65, lookHeight: 1.30 },
  // The opening still and the tracking shot share one landscape composition.
  side: Object.freeze({
    forward: 2.35, distance: 8.9, height: 4.15, lookHeight: 1.64, across: -3.12,
    lookAhead: -1.05, portraitLookAhead: -.80, fov: .81, portraitFov: .88,
    lead: 1.32, portraitLead: .33, leadSpeed: 12,
    turnResponse: 7, maxLag: .28, recovery: 3.2, focusHeight: 1.02, treeMargin: .31,
    clearanceLift: .8, portraitLift: 2.7,
    advanceSeconds: .4, advanceLimit: 6, approachRate: 1.85, obstacleMargin: .85,
    previewDrop: .56, previewMinArm: .40, maxTurnRate: 1.5,
  }),
  third: Object.freeze({
    distance: 6.3, portraitDistance: 6.7, height: 3.05, shoulder: .94,
    lookAhead: 5.0, lookHeight: 1.82,
    apexOffset: .85,
    apexSteeringWeight: .36,
    apexSpeed: 9,
    maxRoll: .75 * Math.PI / 180,
    maxElasticOffset: .30,
    elasticAcceleration: 5,
    motionResponse: 5.5,
  }),
  terrainClearance: .12,
});

/** @type {Readonly<Record<string, number>>} */
const previousTouchSizes = { compact: 80, standard: 100, large: 110 };

/** @template T @param {unknown} value @param {T} fallback @param {number} [max] @returns {number | T} */
function normaliseScale(value, fallback, max = interfaceScale.max) {
  if (typeof value === 'string' && /^\d+$/.test(value)) value = Number(value);
  if (typeof value !== 'number' || !Number.isFinite(value)) return fallback;
  const { min, step } = interfaceScale;
  return Math.max(min, Math.min(max, Math.round(value / step) * step));
}

/** @param {unknown} value @returns {number} */
export function knownStickSize(value) {
  return normaliseScale(value, stickSizeRange.normal, stickSizeRange.max);
}

/** @param {unknown} value @returns {number | 'auto'} */
export function knownHudScale(value) {
  return normaliseScale(value, 'auto');
}

/** @param {unknown} value @returns {number} */
export function knownTouchSize(value) {
  const legacy = typeof value === 'string' && Object.hasOwn(previousTouchSizes, value);
  return normaliseScale(legacy ? previousTouchSizes[value] : value, interfaceScale.normal);
}
