import { startingMapId } from '../data/maps.js';

// Per-process scene construction state. No profiles, persistence or network sessions.
export const worldState = {
  activeCampus: startingMapId(),
  ridingObstacles: null,
  seededLayout: null,
  groundSurfaces: null,
  indexedRoads: null,
  trafficSceneRevision: 0,
  coursesByCampus: null,
  campuses: null,
};

export function getActiveCampus() {
  return worldState.activeCampus;
}

export function setActiveCampus(campus) {
  worldState.activeCampus = campus;
  return campus;
}
