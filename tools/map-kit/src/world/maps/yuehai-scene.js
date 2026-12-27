// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { zebraCrossings } from '../../data/yuehai.js';
import { courseFrame, finishSolidModels, namedSign, offsetVertex, plate, road, scenery } from '../geometry.js';
import { elevation, emitLandscape } from './yuehai-terrain.js';
import { emitCity } from './yuehai-city.js';
import { emitAvenues } from './yuehai-avenues.js';
import { emitCampus } from './yuehai-campus.js';
import { emitYuehaiLife } from './yuehai-life.js';
import { emitDistrictBlock } from './yuehai-district.js';
import { emitGrove } from './yuehai-grove.js';
import { emitSouthLibrary } from './yuehai-library.js';
import { emitWenshan } from './yuehai-lakes.js';
import { emitWenshanBay } from './yuehai-bay.js';
import { emitCampusStreets } from './yuehai-streets.js';

/** @typedef {import('./yuehai-layout.js').Layout} Layout */

/** @param {Layout} layout */
function streetscape(layout) {
  for(const {path,half,kind,id} of layout.lines) {
    if(half<4 || kind!=='street') continue;
    for(let d=6;d<path.length-4;d+=9) {
      if(zebraCrossings[id]?.some(c=>Math.abs(c-d-1.55)<4)) continue;
      const a=courseFrame(path,d), b=courseFrame(path,d+3.1);
      if(layout.junctionAt(a.p[0],a.p[2],path,2)) continue;
      /** @param {typeof a} frame @param {number} offset */
      const edge=(frame,offset)=>{
        const [x,,z]=offsetVertex(frame,offset,0);
        return [x,elevation(x,z)+ROAD_Y+.024,z];
      };
      road.quad(edge(a,-.084),edge(a,.084),edge(b,.084),edge(b,-.084),'#e4e4d3');
    }
  }
}

/** @type {[string,string,number,number,number][]} */
const boards = [
  ['召南桥','ZHAONAN BRIDGE',174,195,-2.54],
  ['周南桥','ZHOUNAN BRIDGE',384,-119,-2.78],
];

/** @param {Layout} layout */
export function* buildYuehai(layout) {
  emitLandscape();
  for(const lot of layout.lots) if(lot.block.id!==237484981) {
    if(finishSolidModels())yield;
    emitDistrictBlock(lot);
  }
  yield;
  streetscape(layout);
  for(const [title,sub,x,z,yaw] of boards) {
    const y=elevation(x,z),w=5.2,skin='#23575c';
    scenery.box([x,y+1.55,z],[w,1.56,.18],skin,yaw);
    for(const side of [-1,1]) scenery.box([x+Math.cos(yaw)*side*w*.38,y+.36,z-Math.sin(yaw)*side*w*.38],[.14,1.12,.14],'#717b7b',yaw);
    plate(namedSign(title,sub,skin,'#fff7dc'),[x+Math.sin(yaw)*.11,y+1.55,z+Math.cos(yaw)*.11],w-.2,1.29,yaw);
  }
  layout.crossings.emit();
  emitSouthLibrary(layout);
  finishSolidModels();
  emitWenshan(layout);
  emitWenshanBay();
  finishSolidModels();
  yield;
  const sites=emitYuehaiLife(layout);
  emitCampus(layout,sites);
  finishSolidModels();
  yield;
  emitCity(layout,sites);
  finishSolidModels();
  emitCampusStreets(layout,sites);
  finishSolidModels();
  yield;
  emitGrove(layout,sites);
  emitAvenues(layout,sites);
}
