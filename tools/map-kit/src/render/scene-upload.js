import { createRadianceGrid } from './radiance-grid.js';
import { mapLod } from '../data/lighting-field.js';
import { IDENTITY } from '../core/math.js';
import { SceneShape, Shape, readShapeGeometry } from '../core/shape.js';
import { worldState } from '../core/state.js';
import { groundCover as coverLayout, groundMeshBatching } from '../data/map-assets.js';
import {
  trafficSources, clearWorldShapes, foliage, lampSites, masonry,
  pavement, road, scenery, signs, terrain, treeSites, urban, water,
} from '../world/geometry.js';
import { getCampusProvider } from '../world/registry.js';
import { releaseStaging } from './mesh-resources.js';
import { meshCells } from './bounds.js';
import { sculptFoliageShape } from './foliage-sculpt.js';
import { emitTrafficChevron } from '../world/assets/index.js';
import { buildRoadsideProps } from './roadside-props.js';
import { ridgelines } from './ridgelines.js';
import { collectWalls } from './wall-visibility.js';

function releaseShapes(...shapes) {
  for (const shape of shapes) {
    // Prepared layers can be shared between visits. SceneShape owns its storage.
    if (shape instanceof SceneShape) releaseStaging(shape.vertices);
    shape.clearGeometry();
    if (shape.lodEllipsoids) shape.lodEllipsoids.length = 0;
  }
}

function finish(steps) {
  let step;
  do { step = steps.next(); } while (!step.done);
  return step.value;
}

/** @param {(phase:string)=>void} [stage] */
export function uploadRidingScene(gpu, campus, stage = undefined, lighting = gpu.voxelLight) {
  return finish(uploadRidingLayers(gpu,campus,stage,lighting));
}

// Keep resources private until the entire scene has uploaded. Closing the
// iterator between layers has the same cleanup contract as a failed upload.
/** @param {(phase:string)=>void} [stage]
 * @param {ReturnType<typeof import('./solid-pages.js').createSolidPages>} [pages] */
export function* uploadRidingLayers(gpu, campus, stage = undefined, lighting = gpu.voxelLight, pages = undefined) {
  const owned = new Set();
  let complete = false;
  const retain = resource => {
    if (resource) owned.add(resource);
    return resource;
  };
  const staging = {
    finishPages: pages && (mountains => {
      const result=pages.finish(mountains);
      retain(result.owner);
      return result;
    }),
    Mesh: function (...args) { return retain(new gpu.Mesh(...args)); },
    labels: gpu.labels && (sources => gpu.labels(sources,retain)),
    rigMeshes: gpu.rigMeshes && (shapes => {
      const parts=gpu.rigMeshes(shapes);
      for(const part of parts) retain(part);
      return parts;
    }),
    hlod:gpu.hlod,
    radiance:lighting && gpu.voxelLight ? createRadianceGrid() : null,
    bake: casters => gpu.bake(casters),
    groundCover: (...args) => retain(gpu.groundCover?.(...args)),
    instanceMeshes: entries => retain(gpu.instanceMeshes(entries)),
  };
  try {
    const scene = yield* buildSceneResources(staging, campus, stage);
    // Deferred renderers must commit the scene buffers before travel can
    // dispose the previous world. The owner set is borrowed for this call.
    gpu.checkUpload?.(scene, owned);
    complete = true;
    return scene;
  } finally {
    if (!complete) {
      staging.radiance?.dispose();
      for (const resource of owned) resource.dispose?.();
      clearWorldShapes();
    }
  }
}

function* buildCasters(gpu, campus, stage, prepared) {
  // Only the main camera can select a far range. Keep the original topology
  // for contact, the light field, mirrors and both shadow views.
  const solids=gpu.hlod ? {model:IDENTITY,detail:mapLod.solid,solid:true} : null;
  const mountains = prepared ? prepared.mountains : ridgelines(campus);
  const layers = [masonry, scenery, urban];
  if (mountains) layers.push(mountains);
  const solid = prepared?.solid ?? meshCells(gpu, layers, 0, undefined, solids, true,mountains).map(mesh => [mesh, IDENTITY]);
  releaseShapes(masonry, scenery, urban);
  yield;
  stage?.('trees');
  foliage.expand();
  const sculptedFoliage = sculptFoliageShape(foliage, true);
  const detail = gpu.hlod ? { model: IDENTITY, detail:mapLod.foliage } : null;
  const foliageMeshes = meshCells(gpu, [sculptedFoliage], 6, undefined, detail, true).map(mesh => [mesh, IDENTITY]);
  releaseShapes(sculptedFoliage);
  gpu.radiance?.lamps(lampSites);
  gpu.radiance?.finish();
  // The panorama occupies the final range in the solid VAO. It can be
  // submitted alongside nearby buildings, but never casts a local shadow.
  const horizon = mountains && solid.at(-1);
  const shadowCasters = (horizon ? solid.slice(0,-1) : solid).concat(foliageMeshes);
  return { solid, foliageMeshes, horizon, shadowCasters };
}

function* buildSceneResources(gpu, campus, stage) {
  stage?.('buildings');
  const prepared=gpu.finishPages?.(ridgelines(campus));
  const walls = prepared?.walls ?? collectWalls([masonry,urban]);
  const { solid, foliageMeshes, horizon, shadowCasters } = yield* buildCasters(gpu, campus, stage, prepared);
  gpu.bake(shadowCasters);
  yield;
  stage?.('ground');
  const labels = gpu.labels?.(signs) ?? signs.map(({ shape, canvas }) => [new gpu.Mesh(shape, 5, canvas), IDENTITY]);
  signs.length = 0;
  const provider = getCampusProvider(campus);
  // A compact mountain grid still has thousands of triangles behind the rider.
  // Keep one buffer and refine the visibility ranges within its small domain.
  const groundCellWidth = provider?.groundCover?.size === coverLayout.compactSize
    ? groundMeshBatching.compactCellWidth : groundMeshBatching.cellWidth;
  const land=gpu.hlod ? {model:IDENTITY,detail:mapLod.ground,terrainStep:'auto'} : null;
  const ground = (readShapeGeometry(terrain).indices.length >= groundMeshBatching.minTriangles * 3
    ? meshCells(gpu, [terrain], 1, groundCellWidth, land, true)
    : [new gpu.Mesh(terrain, 1)]).map(mesh => [mesh, IDENTITY]);
  releaseShapes(terrain);
  const layoutKey = worldState.seededLayout === provider ? provider : null;
  const roadsideProps = buildRoadsideProps(gpu, campus, treeSites, layoutKey);
  const groundCover = provider?.groundCover && gpu.groundCover?.(
    provider.groundCover, provider.groundCoverTrees?.() ?? treeSites, readShapeGeometry(road));
  yield;
  stage?.('roads');
  const surfaces = meshCells(gpu,[road,pavement,water],8,undefined,null,true).map(mesh=>[mesh,IDENTITY]);
  releaseShapes(road,pavement,water);
  const world = {
    radiance:gpu.radiance,
    walls,
    labels,
    solid,
    foliage: foliageMeshes,
    surfaces,
    horizon,
    mirrored: shadowCasters.concat(labels),
    shadowCasters,
    ground,
    groundCover,
    roadsideProps,
    lampSites: lampSites.slice(),
    hasWater: campus !== 'ucl',
    waterBounds: provider?.getReflectionBounds?.(),
    clearReflectionsOnly: provider?.clearReflectionsOnly === true,
  };
  clearWorldShapes();
  stage?.('traffic');
  const cars = new Map();
  for(const lateral of [true,false]) {
    const shape=new Shape();
    emitTrafficChevron({lateral},{shape});
    cars.set(lateral?'crossing':'closing',shape);
  }
  for (const actor of trafficSources()) {
    for(const mesh of actor.district?.meshes??[]) cars.set(mesh,mesh);
    cars.set(actor.model, actor.model);
    if (actor.pedalModel) cars.set(actor.pedalModel,actor.pedalModel);
    if (actor.lodModel) cars.set(actor.lodModel,actor.lodModel);
  }
  const models=Array.from(cars.values());
  const ranges=gpu.rigMeshes?.(models) ?? models.map(shape=>new gpu.Mesh(shape));
  let part=0;
  for (const key of cars.keys()) cars.set(key,ranges[part++]);
  return { world, cars };
}

export function disposeRidingScene(world, cars, routeMeshes) {
  const meshes = new Set(cars.values());
  for (const [mesh] of [
    ...world.solid, ...(world.foliage ?? []), ...world.surfaces, ...world.labels, ...(world.rainPuddles ?? []), ...world.ground,
  ]) meshes.add(mesh.owner ?? mesh);
  for (const { arrows, braking } of routeMeshes.values()) {
    for (const [mesh] of [...arrows, ...braking]) meshes.add(mesh.owner ?? mesh);
  }
  for (const mesh of meshes) mesh.dispose();
  world.radiance?.dispose();
  world.groundCover?.dispose();
  world.roadsideProps?.dispose?.();
  routeMeshes.clear();
}
