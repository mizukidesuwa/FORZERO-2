import { createRadianceGrid } from './radiance-grid.js';
import { mapLod } from '../data/lighting-field.js';
import { IDENTITY, ROAD_Y, add, scale } from '../core/math.js';
import { SceneShape, Shape, readShapeGeometry } from '../core/shape.js';
import { worldState } from '../core/state.js';
import { groundCover as coverLayout, groundMeshBatching } from '../data/map-assets.js';
import { brakingPaint } from '../race/records.js';
import {
  trafficSources, clearWorldShapes, courseFrame, foliage, lampSites, masonry, offsetVertex,
  pavement, plannedSpeed, ribbon, road, scenery, signs, terrain, trackBanner, treeSites, urban, water,
} from '../world/geometry.js';
import { getCampusProvider } from '../world/registry.js';
import { courseDeckRiseAt } from '../world/query.js';
import { releaseStaging } from './mesh-resources.js';
import { meshCells } from './bounds.js';
import { sculptFoliageShape } from './foliage-sculpt.js';
import { emitTrafficChevron } from '../world/assets/index.js';
import { buildRoadsideProps } from './roadside-props.js';
import { ridgelines } from './ridgelines.js';
import { collectWalls } from './wall-visibility.js';

export function courseDecor(gpu, event, stage) {
  const paint = new Shape(), arches = new Shape(), decals = [];
  const from = stage?.from ?? 0, to = Math.min(event.length, (stage?.to ?? event.length) + 12);
  for (let d = Math.max(5.5, from); d < Math.min(event.length - 3, to); d += 6.65) {
    const frame = courseFrame(event.path, d);
    const bend = plannedSpeed(event, d) <= 9.02;
    for (const side of [-1, 1]) {
      const p = offsetVertex(frame, side * .47, ROAD_Y + .0108);
      const tip = add(offsetVertex(frame, 0, ROAD_Y + .0108), scale(frame.f, .65));
      paint.quad(add(p, scale(frame.f, -.02)), add(p, scale(frame.f, .135)),
        add(tip, scale(frame.f, .135)), tip, bend ? '#f2b35e' : stage?.color ?? '#dcec9f');
    }
  }
  const provider = getCampusProvider(event.campus, event.mapRevision);
  const gateBanner = provider?.gateBanner;
  for (const gate of event.gates) {
    if (gate.distance < from || gate.distance > to || (event.hasPhysicalStartGate && gate.index === 0)) continue;
    if (gateBanner) gateBanner(gate, arches, decals);
    else trackBanner(gate, arches, decals, event.gates.length);
  }
  if (event.shortcut) {
    const path = event.shortcut.path;
    for (let d = .5; d < path.length - .4; d += 1.86) {
      ribbon(arches, path, -.12, .12, ROAD_Y + .023, '#f0d990', d, Math.min(d + 1.1, path.length));
    }
  }
  for (const cut of event.londonLines ?? []) {
    if (cut.from < from - 2 || cut.to > to) continue;
    for (let d = 1.4; d < cut.path.length - 1.2; d += 2.1) {
      ribbon(arches, cut.path, -.105, .105, ROAD_Y + .046, '#e9ba72', d, Math.min(d + 1.05, cut.path.length - .8));
    }
  }
  const braking = brakingPaint(event, from, to);
  if (event.flyover) {
    for (const shape of [paint, braking]) {
      const { vertices } = shape;
      // The first edge of each arrow half and braking ribbon follows travel.
      // A single workshop course can use both levels at the same XZ crossing.
      const stride=11;
      for (let v=0;v<vertices.length;v+=4*stride) {
        if (provider?.deckAligned && !provider.deckAligned([
          vertices[v+stride]-vertices[v],0,vertices[v+stride+2]-vertices[v+2],
        ],vertices[v],vertices[v+2])) continue;
        for(let i=v;i<v+4*stride;i+=stride)
          vertices[i+1]+=courseDeckRiseAt(provider,[vertices[i],0,vertices[i+2]],event);
      }
    }
  }
  const raiseMesh = provider?.raiseMesh;
  if (raiseMesh) {
    for (const shape of [paint, arches, braking, ...decals.map(decal => decal.shape)]) raiseMesh(shape);
  }
  const marks = [...meshCells(gpu, [arches]), ...decals.map(({ shape, canvas }) => new gpu.Mesh(shape, 5, canvas))];
  const placed = meshes => meshes.map(mesh => [mesh, IDENTITY]);
  return {
    arrows: placed(marks.concat(meshCells(gpu, [paint]))),
    braking: placed(marks.concat(meshCells(gpu, [braking]))),
  };
}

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

// A quality upgrade needs the original triangle order and sculpted trees.
// Re-emit with the same seed, without replacing a single live mesh or actor.
export function syncRidingLight(world, campus, enabled, rebuild) {
  if (!enabled) {
    world.radiance?.dispose();
    world.radiance = null;
  } else if (!world.radiance) {
    const radiance = createRadianceGrid();
    try {
      rebuild();
      finish(buildCasters({radiance, radianceOnly:true}, campus));
      world.radiance = radiance;
    } catch (error) {
      radiance.dispose();
      throw error;
    } finally {
      clearWorldShapes();
    }
  }
}

function* buildCasters(gpu, campus, stage, prepared) {
  // Only the main camera can select a far range. Keep the original topology
  // for contact, the light field, mirrors and both shadow views.
  const solids=gpu.hlod ? {model:IDENTITY,detail:mapLod.solid,solid:true} : null;
  const mountains = prepared ? prepared.mountains : ridgelines(campus, !!import.meta.forzeroSix);
  const layers = [masonry, scenery, urban];
  if (mountains) layers.push(mountains);
  const solid = prepared?.solid ?? meshCells(gpu, layers, 0, undefined, solids, true,mountains).map(mesh => [mesh, IDENTITY]);
  releaseShapes(masonry, scenery, urban);
  yield;
  stage?.('trees');
  foliage.expand();
  const sculptedFoliage = sculptFoliageShape(foliage, true, !!import.meta.forzeroSix);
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
  const prepared=gpu.finishPages?.(ridgelines(campus,!!import.meta.forzeroSix));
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
