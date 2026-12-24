// @ts-check

/** @typedef {{mapId:string,mapRevision:string}} MapDependency */

/** Preserve shipped package and replay cache keys, including archived revisions.
 * @param {string} id @param {string} revision
 */
export function mapContentKey(id, revision) {
  return id + '@' + revision;
}

/** @param {MapDependency} expected @param {{id:string, mapRevision:string}|null|undefined} actual */
export function matchesMap({mapId, mapRevision}, actual) {
  return Boolean(actual && actual.id === mapId && actual.mapRevision === mapRevision);
}
