// @ts-check
import { clamp, mix } from '../core/math.js';
import { terrainContactRules as rules, terrainStepRules } from '../data/surfaces.js';

/** @typedef {{x:number,z:number,dx:number,dz:number,halfWidth:number,length:number,profile:readonly number[]}} SpeedBump */
/** @typedef {{ x: number, z: number, height: number, dist: number }} SupportSample */

/** Interpolate the same sections as the mesh, once per axle.
 * @param {SpeedBump} bump @param {number} x @param {number} z @returns {number} */
function bumpHeight({x:cx,z:cz,dx,dz,length,halfWidth,profile},x,z) {
  const u=x-cx,v=z-cz;
  if(Math.abs(v*dx-u*dz)>halfWidth)return 0;
  const s=((u*dx+v*dz)/length+.5)*(profile.length-1);
  if(s<=0||s>=profile.length-1)return 0;
  const i=Math.floor(s);
  return mix(profile[i],profile[i+1],s-i);
}

/** A single swept chassis crossing gives one impulse in either direction.
 * @param {SpeedBump} bump @param {number[]} previous @param {number} x @param {number} z
 * @param {number} speed @param {number} dt @returns {number} */
function bumpLift({x:cx,z:cz,dx,dz,halfWidth},previous,x,z,speed,dt) {
  const a=(previous[0]-cx)*dx+(previous[2]-cz)*dz,b=(x-cx)*dx+(z-cz)*dz;
  if(!(a<0&&b>=0||a>0&&b<=0)||dt<=0)return 0;
  const t=a/(a-b);
  const lateral=(mix(previous[2],z,t)-cz)*dx-(mix(previous[0],x,t)-cx)*dz;
  if(Math.abs(lateral)>halfWidth)return 0;
  const normalSpeed=Math.min(Math.abs(speed),Math.abs(b-a)/dt);
  const {threshold,liftScale,maxLift}=rules.speedBump;
  return clamp((normalSpeed-threshold)*liftScale,0,maxLift);
}
/** @typedef {{ position: number[], pitch: number, verticalSpeed: number, floor: number,
 *   front: boolean, rear: boolean, overDeck: boolean, offset: number,
 *   frontGap:number, rearGap:number,
 *   centerSurface: string, frontSurface: string | null, rearSurface: string | null,
 *   awaitingLanding: boolean, landing: number, groundedSupport?: boolean,
 *   supportHistory?: SupportSample[], historyOverDeck?: boolean }} TerrainContact */

/** @param {{ position: number[], terrainContact?: TerrainContact }} rider */
export function currentTerrainContact(rider) {
  // The recovery, spawn and travel paths replace the position array.
  return rider.terrainContact?.position === rider.position ? rider.terrainContact : undefined;
}

/**
 * Compute smoothed terrain grade across recent valid ground support samples
 * to prevent 120 Hz micro-seam spikes from launching the vehicle upward.
 * Also extracts the pre-crest approach grade when traversing a convex lip.
 * @param {SupportSample[]} history
 * @param {number} x
 * @param {number} z
 * @param {number} center
 * @param {number} fallbackGrade
 */
function recentSupportGrade(history, x, z, center, fallbackGrade) {
  if (!history.length) return { grade: fallbackGrade, approachGrade: fallbackGrade, span: 0 };
  const last = history[history.length - 1];
  const stepDist = Math.hypot(x - last.x, z - last.z);
  const totalDist = last.dist + stepDist;
  let anchor = history[0];
  for (let i = history.length - 1; i >= 0; i--) {
    const sample = history[i];
    if (totalDist - sample.dist >= rules.slopeWindowMeters) {
      anchor = sample;
      break;
    }
  }
  const span = totalDist - anchor.dist;
  const maxSlope = Math.tan(rules.maxPitch);
  const grade = span >= .25 ? clamp((center - anchor.height) / span, -maxSlope, maxSlope) : fallbackGrade;

  // Find the highest recent support sample to measure the uphill approach before a crest.
  let peakIndex = history.length - 1;
  for (let i = history.length - 2; i >= 0; i--) {
    if (history[i].height > history[peakIndex].height) peakIndex = i;
  }
  const peak = history[peakIndex];
  let approachAnchor = history[0];
  for (let i = peakIndex - 1; i >= 0; i--) {
    if (peak.dist - history[i].dist >= rules.slopeWindowMeters) {
      approachAnchor = history[i];
      break;
    }
  }
  const approachSpan = peak.dist - approachAnchor.dist;
  const approachGrade = approachSpan >= rules.lipMinSpan
    ? clamp((peak.height - approachAnchor.height) / approachSpan, -maxSlope, maxSlope)
    : grade;
  return { grade, approachGrade, span: Math.max(span, approachSpan) };
}

/**
 * Advance the chassis in world space. Ground can support a loaded axle, but it
 * cannot pull an axle down when the road falls away underneath it.
 * @param {{ previous?: TerrainContact, position: number[], x: number, z: number, heading: number,
 *   speed: number, vehicle: string, center: number, initialOffset: number, overDeck: boolean, centerSurface: string, held: boolean, lift?: number,
 *   dt: number, bump?: SpeedBump, supportAt: (x: number, z: number) => { height: number, useDeck: boolean },
 *   materialAt: (x: number, z: number, useDeck: boolean) => string }} step
 * @returns {TerrainContact}
 */
export function stepTerrainContact({ previous, position, x, z, heading, speed, vehicle, center, initialOffset, overDeck,
  centerSurface, held, lift=0, bump, dt, supportAt, materialAt }) {
  const [rearAxle, frontAxle] = rules.axles[/** @type {keyof typeof rules.axles} */ (vehicle)] ?? rules.axles.bike;
  const dx = Math.cos(heading), dz = Math.sin(heading);
  const rearX = x + dx * rearAxle, rearZ = z + dz * rearAxle;
  const frontX = x + dx * frontAxle, frontZ = z + dz * frontAxle;
  const rear = supportAt(rearX, rearZ), front = supportAt(frontX, frontZ);
  // A wheel probe beyond an uphill face must leave the horizontal step test in charge.
  const maxRise = center + terrainStepRules.maxStepUp;
  const rearHeight = rear.height <= maxRise ? rear.height + (bump ? bumpHeight(bump,rearX,rearZ) : 0) : center;
  const frontHeight = front.height <= maxRise ? front.height + (bump ? bumpHeight(bump,frontX,frontZ) : 0) : center;
  const axleGrade = (frontHeight - rearHeight) / (frontAxle - rearAxle);
  const targetPitch = clamp(Math.atan(axleGrade), -rules.maxPitch, rules.maxPitch);
  const wasSupported = !previous || previous.front || previous.rear;
  const wasGrounded = !previous || (previous.groundedSupport ?? wasSupported);

  // Keep bridge-deck and ground-terrain slope histories strictly isolated.
  const baseHistory = previous && Boolean(previous.historyOverDeck) === overDeck
    ? (previous.supportHistory ?? [])
    : [];
  const { grade: windowGrade, approachGrade, span: windowSpan } = recentSupportGrade(baseHistory, x, z, center, axleGrade);

  const offset = held ? previous?.offset ?? initialOffset
    : mix(previous?.offset ?? clamp(initialOffset, rules.looseOffset, rules.pavedOffset),
      centerSurface === 'paved' ? rules.pavedOffset : rules.looseOffset, 1 - Math.exp(-rules.offsetRate * dt));
  const framePitch = previous?.pitch ?? targetPitch;
  // On the ground pitch tracks axle slope. When leaving the last support, pitch transitions smoothly.
  const groundedPitch = mix(framePitch, targetPitch, 1 - Math.exp(-rules.pitchRate * dt));
  const checkTangent = Math.tan(wasSupported ? groundedPitch : framePitch);
  const rearFloorCheck = rearHeight - rearAxle * checkTangent + offset;
  const frontFloorCheck = frontHeight - frontAxle * checkTangent + offset;
  const floorCheck = Math.max(frontFloorCheck, rearFloorCheck, center + offset - rules.chassisClearance);

  // Determine vertical launch velocity only when the chassis actually leaves support into flight.
  const prevAirSpeed = previous?.verticalSpeed ?? clamp(windowGrade * speed, -rules.maxSupportSpeed, rules.maxSupportSpeed);
  let airSpeed = prevAirSpeed;
  const leavingFloor = wasGrounded && (position[1] + prevAirSpeed * dt > floorCheck + rules.contactSlop);
  const frontOverCrest = front.height < center - .02 || axleGrade <= approachGrade - .04;
  if (leavingFloor && (frontOverCrest || !wasSupported)) {
    const isRealLip = windowSpan >= rules.lipMinSpan && approachGrade >= rules.lipMinGrade && frontOverCrest;
    airSpeed = isRealLip
      ? clamp(rules.lipSpeedScale * speed * approachGrade, 0, rules.lipMaxUpSpeed)
      : clamp(windowGrade * speed, -rules.maxSupportSpeed, rules.crestMaxUpSpeed);
  }

  if(bump&&wasSupported&&!previous?.awaitingLanding&&!held&&!lift) {
    const impulse=bumpLift(bump,position,x,z,speed,dt);
    if(impulse>0)airSpeed=Math.max(airSpeed,impulse);
  }
  if(lift>0 && wasSupported) airSpeed=Math.max(0,airSpeed)+lift;
  const gravitySpeed = airSpeed - rules.gravity * dt;
  const predicted = position[1] + (airSpeed + gravitySpeed) * .5 * dt;
  const ballisticPitch = clamp(Math.atan2(gravitySpeed, Math.max(Math.abs(speed), 4)), -rules.maxPitch, rules.maxPitch);
  const pitchDelta = mix(framePitch, ballisticPitch, 1 - Math.exp(-rules.airPitchRate * dt)) - framePitch;
  const maxStepPitch = rules.airPitchMaxRate * dt;
  const airbornePitch = framePitch + clamp(pitchDelta, -maxStepPitch, maxStepPitch);
  const pitch = wasSupported ? groundedPitch : airbornePitch;

  const tangent = Math.tan(pitch);
  const rearFloor = rearHeight - rearAxle * tangent + offset;
  const frontFloor = frontHeight - frontAxle * tangent + offset;
  const floor = Math.max(frontFloor, rearFloor, center + offset - rules.chassisClearance);
  const touching = predicted <= floor + rules.contactSlop;
  // With both wheels at rest the pitch filter can still move the computed
  // floor by sub-micron amounts. Keep the parked pose exact
  // while the suspension settles. Launches and new supports still resolve.
  const parked = held && !lift && touching && previous?.groundedSupport &&
    previous.overDeck === overDeck && Math.abs(floor - position[1]) <= rules.restHeightEpsilon;
  const y = parked ? position[1] : touching ? floor : predicted;
  const rearLoaded = y - rearFloor <= rules.contactTravel;
  const frontLoaded = y - frontFloor <= rules.contactTravel;
  const land = touching && (previous?.awaitingLanding || gravitySpeed < -rules.landingSpeed);
  const supportSpeed = clamp((floor - (previous?.floor ?? position[1])) / dt, -rules.maxSupportSpeed, rules.maxSupportSpeed);
  // Suppress upward micro-bump spikes while grounded so crest transitions stay flat-launched.
  const cleanSupportSpeed = supportSpeed > rules.crestMaxUpSpeed ? Math.min(supportSpeed, Math.max(0, windowGrade * speed)) : supportSpeed;
  const loadedVelocity = held ? 0 : mix(wasSupported && !land ? airSpeed : 0,
    cleanSupportSpeed, 1 - Math.exp(-rules.supportVelocityRate * dt));

  let supportHistory = baseHistory;
  if (touching || frontLoaded || rearLoaded) {
    const prevSample = baseHistory[baseHistory.length - 1];
    const move = prevSample ? Math.hypot(x - prevSample.x, z - prevSample.z) : 0;
    if (!prevSample || move >= .04) {
      const nextDist = prevSample ? prevSample.dist + move : 0;
      // Cumulative distances are monotone. Allocate only the retained suffix
      // and the new sample. Previous contacts may belong to a saved step.
      let first=Math.max(0,baseHistory.length-23);
      while (first<baseHistory.length && nextDist-baseHistory[first].dist>1.85) first++;
      const count=baseHistory.length-first;
      const trimmed=new Array(count+1);
      for(let i=0;i<count;i++) trimmed[i]=baseHistory[first+i];
      trimmed[count]={x,z,height:center,dist:nextDist};
      supportHistory = trimmed;
    }
  }

  return {
    position: [x, y, z],
    pitch, offset, floor, overDeck, front: frontLoaded, rear: rearLoaded,
    frontGap: Math.max(0, y - frontFloor), rearGap: Math.max(0, y - rearFloor),
    centerSurface,
    frontSurface: !frontLoaded ? null : front.height <= maxRise ? materialAt(frontX, frontZ, front.useDeck) : centerSurface,
    rearSurface: !rearLoaded ? null : rear.height <= maxRise ? materialAt(rearX, rearZ, rear.useDeck) : centerSurface,
    verticalSpeed: touching ? loadedVelocity : gravitySpeed,
    awaitingLanding: !touching && (!rearLoaded && !frontLoaded || Boolean(previous?.awaitingLanding)),
    landing: land ? clamp((supportSpeed - gravitySpeed) / rules.landingSpeed, 0, 1) : 0,
    groundedSupport: touching,
    supportHistory,
    historyOverDeck: overDeck,
  };
}
