import { add, clamp, dot, headingVector, lerpPoint, mix, multiply, normalize, perspective, scale, subtract, unitRight, viewAt } from '../core/math.js';
import { roadsideReplay } from '../data/ride-presentation.js';
import { alternateCamera } from '../data/interface.js';
import { worldHorizon } from '../data/map-assets.js';
import { currentTerrainContact } from '../ride/terrain-contact.js';
import { treeBlocks } from '../world/collision-index.js';
import { along } from '../world/geometry.js';
import { buildingAt, cityWallAt, rideElevation, terrainMeshHeight } from '../world/query.js';

// A moving camera uses the same revision-bound probes as its rider. A
// replay tripod without a live query still follows the selected scene.
function cameraProbes(query) {
  const wall=query?.buildingAt ?? buildingAt, boundary=query?.cityWallAt ?? cityWallAt;
  const elevation=query?.rideElevation ?? rideElevation, mesh=query?.terrainMeshHeight ?? terrainMeshHeight;
  const blocked=(x,z,y)=>Boolean(wall(x,z,.3,y)) || boundary(x,z,y);
  const ground=(x,z)=>Math.max(elevation(x,z),mesh(x,z) ?? -Infinity);
  const terrain=(x,z,y)=>y<ground(x,z)+alternateCamera.terrainClearance;
  const obstacle=(x,z,y)=>blocked(x,z,y) || terrain(x,z,y);
  const sideObstacle=(x,z,y)=>obstacle(x,z,y) || query?.treeBlocks?.(x,z,alternateCamera.side.treeMargin);
  const aheadObstacle=(x,z,y)=>Boolean(wall(x,z,alternateCamera.side.obstacleMargin,y-alternateCamera.side.previewDrop)) || boundary(x,z,y) ||
    query?.treeBlocks?.(x,z,alternateCamera.side.obstacleMargin) || y<elevation(x,z)+alternateCamera.terrainClearance;
  return { blocked, ground, terrain, obstacle, sideObstacle, aheadObstacle };
}

const selectedScene = cameraProbes();
const boundProbes = new WeakMap();
function probesFor(query) {
  if (!query) return selectedScene;
  let cached=boundProbes.get(query);
  if (!cached) boundProbes.set(query,cached=cameraProbes(query));
  return cached;
}

// The two camera sweeps probe the same ray repeatedly. Only the final
// contact (if any) needs to survive the clearance test as a vector.
function probe(origin, eye, hit, t) {
  return hit(mix(origin[0], eye[0], t), mix(origin[2], eye[2], t), mix(origin[1], eye[1], t));
}

function avoidObstacle(origin, eye, hit) {
  const steps = 20;
  let clear = 0;
  for (let i = 1; i <= steps; i++) {
    const part = i / steps;
    if (probe(origin, eye, hit, part)) {
      let lo = clear, hi = part;
      for (let k = 0; k < 8; k++) {
        const mid = (lo + hi) * .5;
        if (probe(origin, eye, hit, mid)) hi = mid;
        else lo = mid;
      }
      return lerpPoint(origin, eye, Math.max(0, lo - .006));
    }
    clear = part;
  }
  return eye;
}

function cameraProjection(eye, target, aspect, fov, near, postcard, roll = 0) {
  const view = viewAt(eye, target, roll), tan = Math.tan(fov/2);
  return {...view,eye,target,postcard,tangent:[tan*aspect,tan],near,far:worldHorizon,
    vp:multiply(perspective(fov,aspect,near,worldHorizon),view.matrix)};
}

/** Fixed roadside eye. Try the other verge when a wall blocks the intended shot. */
function placeRoadsideCamera(anchor, side) {
  const right = unitRight(headingVector(anchor.heading));
  const origin = add(anchor.position, [0, roadsideReplay.eyeHeight, 0]);
  const distance = roadsideReplay.shoulder + Math.min(3.8, Math.abs(anchor.speed) * .23);
  const blocked = (x, z, y) => selectedScene.obstacle(x,z,y) || treeBlocks(x,z,1.15);
  const trySide = sign => {
    const p = add(origin, scale(right, sign * distance));
    p[1] = Math.max(p[1], selectedScene.ground(p[0],p[2]) + 1.15);
    return avoidObstacle(origin, p, blocked);
  };
  let eye = trySide(side);
  if (Math.hypot(eye[0]-origin[0], eye[2]-origin[2]) < distance * .7) {
    const other = trySide(-side);
    if (Math.hypot(other[0]-origin[0], other[2]-origin[2]) > Math.hypot(eye[0]-origin[0], eye[2]-origin[2])) eye = other;
  }
  return eye;
}

export function createRoadsideCamera() {
  let previousAnchor, tripod;
  return (anchor, sample, side, aspect) => {
    if (anchor !== previousAnchor) {
      tripod = placeRoadsideCamera(anchor, side);
      previousAnchor = anchor;
    }
    const subject = add(sample.position, [0, sample.vehicle === 'chair' ? .78 : 1.04, 0]);
    const eye = avoidObstacle(subject, tripod, (x,z,y) => selectedScene.obstacle(x,z,y) || treeBlocks(x,z,.40));
    const target = add(subject, scale(headingVector(sample.heading), .18));
    return cameraProjection(eye, target, aspect, aspect < 1 ? .83 : .69, .08, false);
  };
}

function sideComposition(p, f, right, lookAhead) {
  const rules = alternateCamera.side;
  return {
    eye: add(p,add(scale(f,rules.forward),add(scale(right,rules.distance),[0,rules.height,0]))),
    target: add(p,add(scale(f,lookAhead),add(scale(right,rules.across),[0,rules.lookHeight,0]))),
  };
}

// Check a short distance up the road before the full precision sweep reaches a
// trunk or building corner. Keep brief hits until the rider reaches the site.
function anticipateSideClearance(focus, eye, heading, speed, prior, dt, hit) {
  const rules = alternateCamera.side;
  const distance = Math.min(rules.advanceLimit, speed * rules.advanceSeconds);
  if (prior?.sideHeading === undefined || distance < .2) return {sideAhead:1, sideHold:0};
  const turn = heading - prior.sideHeading;
  const yawRate = dt > 0 ? clamp(Math.atan2(Math.sin(turn), Math.cos(turn)) / dt, -rules.maxTurnRate, rules.maxTurnRate) : 0;
  const time = distance / speed;
  const bend = yawRate * time;
  const origin = add(focus,scale(headingVector(heading + bend * .5),distance));
  const f = headingVector(heading + bend);
  const end = add(origin,add(scale(f,rules.forward),scale(unitRight(f),rules.distance)));
  end[1] = eye[1];
  let sideHold = Math.max(0,(prior.sideHold ?? 0)-dt);
  let sideAhead = sideHold ? prior.sideAhead : 1;
  const steps = 16;
  for (let i = 1; i <= steps; i++) {
    if (!probe(origin,end,hit,i/steps)) continue;
    const bound = Math.max(rules.previewMinArm,(i-1)/steps);
    if (bound <= sideAhead) {
      sideAhead = bound;
      sideHold = time;
    }
    break;
  }
  return {sideAhead,sideHold};
}

function trackingCamera(race, aspect, prior, dt, reducedMotion, probes) {
  const rules = alternateCamera.side, portrait = aspect < 1;
  // Track the same interpolated pose as the wheels. Damping a world-space
  // position would let a fast rider escape the frame on the outside of turns.
  const { position:p, heading } = race.interpolatedRiderPose?.() ?? race.rider;
  const lag = (prior?.sideHeading ?? heading) - heading;
  const decay = Math.exp(-dt * rules.turnResponse);
  const sideHeading = heading + clamp(Math.atan2(Math.sin(lag),Math.cos(lag)) * decay, -rules.maxLag, rules.maxLag);
  const forward = headingVector(sideHeading);
  const speed = clamp(race.rider.speed / rules.leadSpeed, 0, 1);
  const lead = reducedMotion ? 0 : mix(prior?.sideLead ?? speed, speed, 1 - decay);
  const look = portrait ? rules.portraitLookAhead + rules.portraitLead * lead : rules.lookAhead + rules.lead * lead;
  const frame = sideComposition(p, forward, unitRight(forward), look);
  const focus = add(p,[0,rules.focusHeight,0]);

  // Pull in on the same side of the road, preserving height and screen
  // direction. A second ray checks the raised view under decks and eaves.
  const clear = avoidObstacle(focus,frame.eye,probes.sideObstacle);
  const reach = clear === frame.eye ? 1 : Math.hypot(clear[0]-p[0],clear[2]-p[2]) / Math.hypot(rules.distance,rules.forward);
  const {sideAhead,sideHold} = anticipateSideClearance(focus,frame.eye,sideHeading,race.rider.speed,prior,dt,probes.aheadObstacle);
  const previous = prior?.sideArm ?? 1;
  const approach = Math.max(sideAhead,previous - dt * rules.approachRate);
  const arm = Math.min(reach,approach,mix(previous,1,1-Math.exp(-dt * rules.recovery)));
  let {eye,target} = frame;
  if (arm < 1) {
    const closer = lerpPoint(focus,eye,arm);
    closer[1] = eye[1] + (1-arm)**2 * (portrait ? rules.portraitLift : rules.clearanceLift);
    eye = avoidObstacle(focus,closer,probes.sideObstacle);
    target = lerpPoint(focus,target,arm * arm);
    if (eye[0] === target[0] && eye[2] === target[2]) {
      eye = closer;
      target = add(focus,scale(unitRight(forward),-.1));
    }
  }
  const fov = portrait ? rules.portraitFov : rules.fov;
  return { ...cameraProjection(eye,target,aspect,fov,.56,false), sideHeading, sideLead:lead, sideArm:arm, sideAhead, sideHold };
}

export function rideCamera(race, aspect, prior, dt, mode, reducedMotion, cameraMotion = false, motion) {
  const rider = race.rider;
  const settle = reducedMotion ? 0 : clamp((motion?.frontTravel ?? 0) * .55 + (motion?.rearTravel ?? 0) * .35 +
    (motion?.brakePitch ?? 0) * .40, -.045, .06);
  const probes = probesFor(race.worldQuery);
  if (mode === 'side') return trackingCamera(race, aspect, prior, dt, reducedMotion, probes);
  const f = headingVector(rider.heading), s = unitRight(f), p = rider.position;
  const portrait = aspect < 1, postcard = mode === 'third' && race.phase === 'free' && !race.moved;
  if (mode === 'first') {
    const rules = alternateCamera.first;
    const { eye: heights, forward, look, near } = rules;
    // Follow the surface under the wheels. A distant height probe can pick up
    // a hillside beside a bend or the road underneath a bridge.
    const pitch = currentTerrainContact(rider)?.pitch ?? 0;
    const slope = clamp(pitch * rules.slopeWeight, -rules.maxSlope, rules.maxSlope);
    const response = 1 - Math.exp(-rules.response * dt);
    const gaze = mix(prior?.gaze ?? slope, slope, response);
    const turning = clamp((rider.yawRate ?? 0) * rules.leadSeconds, -rules.maxLead, rules.maxLead);
    const lead = reducedMotion ? 0 : mix(prior?.lead ?? 0, turning * clamp(rider.speed / rules.leadSpeed, 0, 1), response);
    const posture = (rider.stand ?? 0) * rules.standRise - (rider.tuck ?? 0) * rules.tuckDrop - settle;
    const lift = reducedMotion ? 0 : mix(prior?.lift ?? 0, posture, response);
    const origin = add(p, [0, (heights[rider.vehicle] ?? heights.bike) + lift, 0]);
    const eye = avoidObstacle(origin, add(origin, scale(f, forward)),probes.obstacle);
    const drift = clamp((rider.slideAngle ?? 0) * .35, -.23, .23);
    const travel = reducedMotion ? 0 : mix(prior?.travel ?? drift, drift, response);
    const target = add(eye, scale(headingVector(rider.heading + lead + travel), look));
    target[1] += Math.tan(gaze - rules.gazeDown) * look;
    return { ...cameraProjection(eye, target, aspect, portrait ? rules.portraitFov : rules.fov, near, false), gaze, lead, lift, travel };
  }
  let eye, target, roll = 0, elastic = 0;
  if (mode === 'second') {
    const { forward, side, height, lookHeight } = alternateCamera.second;
    eye = add(p, add(scale(f, forward), add(scale(s, side), [0, height, 0])));
    target = add(p, [0, lookHeight, 0]);
  } else if (postcard) {
    ({eye,target} = sideComposition(p, f, s, portrait ? 0 : alternateCamera.side.lookAhead));
  } else {
    const rules = alternateCamera.third;
    const distance = portrait ? rules.portraitDistance : rules.distance;
    eye = add(p,add(scale(f,-distance),add(scale(s,portrait ? .6 : rules.shoulder),[0,rules.height,0])));
    target=add(p,add(scale(f,rules.lookAhead+Math.max(0,rider.speed)*.087),[0,rules.lookHeight,0]));
    if(race.phase==='race'&&race.onGuide&&race.nextGate>0) {
      const ahead = along(race.event.path, race.progressEstimate + 9.5 + Math.max(0, rider.speed) * .23);
      const look=normalize(subtract(ahead,p));
      if(dot(f,look)>.72) target=lerpPoint(target,[ahead[0],p[1]+rules.lookHeight,ahead[2]],.145);
    }
    if (!reducedMotion && rider.slideAngle) {
      const follow = clamp(rider.slideAngle * .52, -.32, .32);
      eye = add(eye,scale(s,-distance * Math.sin(follow)));
      target = add(target,scale(s,rules.lookAhead * Math.sin(follow)));
    }
    if (cameraMotion && !reducedMotion) {
      const turn = clamp(mix(rider.yawRate ?? 0, rider.steering ?? 0, rules.apexSteeringWeight), -1, 1) *
        clamp(rider.speed / rules.apexSpeed, 0, 1);
      const acceleration = prior?.speed !== undefined && dt > 0 ? (rider.speed - prior.speed) / dt : 0;
      const response = 1 - Math.exp(-rules.motionResponse * dt);
      roll = mix(prior?.roll ?? 0, -turn * rules.maxRoll, response);
      elastic = mix(prior?.elastic ?? 0, clamp(acceleration / rules.elasticAcceleration, -1, 1) * rules.maxElasticOffset, response);
      eye = add(eye, scale(f, -elastic));
      eye[1] -= settle * .68;
      target[1] -= settle * .85;
      target = add(target, scale(s, turn * rules.apexOffset));
    }
  }
  const level=race.worldQuery?.trafficElevation;
  const ground=level?(x,z)=>level(x,z,f):rideElevation;
  target[1]+=ground(target[0],target[2])-ground(p[0],p[2]);
  let origin = add(p,add(scale(f,-.57),[0,2.7,0]));
  if (probes.blocked(origin[0],origin[2],origin[1])) origin = [p[0],p[1]+2.15,p[2]];
  const riderFocus = add(p, [0, alternateCamera.second.lookHeight, 0]);
  const placeEye = position => {
    position[1] = Math.max(position[1], probes.ground(position[0], position[2]) + 1.45);
    const outsideWall = avoidObstacle(origin, position, probes.blocked);
    const aboveTerrain = avoidObstacle(riderFocus, outsideWall, probes.terrain);
    return aboveTerrain === outsideWall ? outsideWall : avoidObstacle(riderFocus, aboveTerrain, probes.blocked);
  };
  eye = placeEye(eye);
  if (prior && !reducedMotion) {
    const smooth = 1 - Math.exp(-dt * (prior.postcard === postcard ? 7.85 : 4.9));
    eye = placeEye(lerpPoint(prior.eye, eye, smooth));
    target = lerpPoint(prior.target,target,smooth);
  }
  if (eye[0] === target[0] && eye[2] === target[2]) {
    target = add(target, scale(f, mode === 'second' ? -1 : 1));
  }
  const fov = postcard ? (portrait ? alternateCamera.side.portraitFov : alternateCamera.side.fov) : (portrait ? 1.01 : .96);
  return { ...cameraProjection(eye, target, aspect, fov, .56, postcard, roll), roll, elastic, speed: rider.speed };
}

