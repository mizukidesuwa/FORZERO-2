// @ts-check
import {createMapPackageScene} from '../../src/world/map-package-scene.js';
import {mapColliderMargin} from '../../src/data/map-authoring.js';
import {withRandom} from '../../src/core/math.js';
import {readShapeGeometry} from '../../src/core/shape.js';
import {setActiveCampus} from '../../src/core/state.js';
import {clearWorldShapes,sceneLists,terrain,road,pavement,masonry,scenery,urban,
  foliage,water,treeSites,lampSites} from '../../src/world/geometry.js';
import {groundCoverPixels} from '../../src/render/ground-cover.js';
import {sculptFoliageShape} from '../../src/render/foliage-sculpt.js';
import {fixPalmTips} from '../../../roadside/palms.mjs';

import {encodeMesh,encodeWorld} from './formats.mjs';
import {packageWorld} from './package-world.mjs';


export function compileScene(pack,bike,options=undefined) {
  setActiveCampus(pack.id);
  clearWorldShapes();
  for(const items of sceneLists) items.length=0;
  const scene=createMapPackageScene(pack,options);
  const spawns=scene.provider.getSpawnPoints().map(({position:[x,,z],heading,name},i)=>
    ({id:i?'reset-'+i:'start',name,x,z,heading}));
  const data=packageWorld(pack,scene,mapColliderMargin,spawns,[]);
  const features=['strictHeight','sprintGold','roadRecovery'];
  const world=encodeWorld({...data,features,name:pack.name,rotation:pack.rotation},true);
  if(!bike) return {world,scene};
  // Preserve the binary64 road samples used for ground-cover rasterization.
  // Write visual-only layers directly in the scene file's float precision.
  const domain=scene.provider.groundCover;
  const {vertices,indices}=scene.authoring.roadCapacity;
  road.beginUpload(vertices,indices,!domain);
  terrain.beginUpload(0,0,true);
  scenery.beginUpload(0,true);
  withRandom(30986,()=>scene.provider.buildScene());
  foliage.expand?.();
  const leaves=sculptFoliageShape(foliage,true,true);
  const layers=[
    ['terrain',1,terrain],['road',2,road],['pavement',10,pavement],
    ['masonry',0,masonry],['scenery',0,scenery],['urban',0,urban],
    ['foliage',3,leaves.indices.length ? fixPalmTips(leaves)??leaves : leaves],['water',4,water]
  ];
  const entries=layers.filter(([, ,shape])=>shape.indices.length)
    .map(([name,materialId,shape])=>({name,materialId,shape}));
  const cover=domain ? {originX:domain.x,originZ:domain.z,size:domain.size,
    pixels:groundCoverPixels(domain,treeSites.map(t=>({...t,r:t.r??1.2})),readShapeGeometry(road))} : null;
  const mesh=encodeMesh({mapId:pack.id,mapRevision:pack.mapRevision,bounds:pack.bounds,
    entries:entries.concat(bike.entries),mounts:bike.mounts,lamps:lampSites,cover,worldCrc:world.crc});
  return {scene,mesh,world,entries,spawns,data};
}
