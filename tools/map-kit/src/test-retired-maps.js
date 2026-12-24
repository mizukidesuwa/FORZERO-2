// @ts-check
// Opt-in historical comparison entry. Register metadata before provider modules
// run, then refresh any catalogue a test imported before this fixture.
import './data/retired-maps.js';
import './world/maps/szu.js';
import './world/maps/ucl.js';
import { startingMapId } from './data/maps.js';
import { setActiveCampus } from './core/state.js';
import { refreshPlayableMaps } from './world/scene-builder.js';

setActiveCampus(startingMapId());
refreshPlayableMaps();
