import { trafficRules } from '../data/traffic.js';
import { startingMapId } from '../data/maps.js';
import { browserPlayerStorage } from './browser-storage.js';

export const worldState = {
  activeCampus: startingMapId(),
  ridingObstacles: null,
  seededLayout: null,
  groundSurfaces: null,
  indexedRoads: null,
  trafficSceneRevision: 0,
  coursesByCampus: null,
  campuses: null,
  seedCourses: Object.create(null),
  customCourses: Object.create(null),
  preferences: {
    weather: 'day',
    sky: /** @type {import('../data/weather.js').SkySetting | null} */ (null),
    traffic: 'sparse',
    collision: trafficRules.collision.enabledByDefault,
    windSpeed: 0,
    windDir: 0,
    windMode: 'gust',
    rideMode: 'standard',
    soloBudget: 'open',
  },
  vehicleTunings: null,
  driverProfile: null,
  onlineRoom: null,
  race: null,
  storage: browserPlayerStorage(),
  ui: null,
  hooks: {
    playSound: null,
    scheduleSave: /** @type {(() => void) | null} */ (null),
    onlineDraftingAt: null,
    onlineRiderPoses: null,
    sendOnlineRiderContact: null,
    openCourseDialog: null,
    refreshBicycleModels: null,
    setPendingCampus: null,
    getPendingCampus: null,
    makeSeedCourse: null,
    onlineRoundBuild: null,
  },
};

export function getActiveCampus() {
  return worldState.activeCampus;
}

export function setActiveCampus(campus) {
  worldState.activeCampus = campus;
  return campus;
}

export function getStorage() {
  return worldState.storage ?? browserPlayerStorage();
}

export function setStorage(store) {
  worldState.storage = store ?? null;
}

export function getPreferences() {
  return worldState.preferences;
}

export function setPreferences(prefs) {
  worldState.preferences = prefs;
  return prefs;
}
