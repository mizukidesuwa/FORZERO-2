// @ts-check
import { clamp } from '../core/math.js';
import { contactMaterials, traction } from '../data/dynamics.js';
import { terrainContactRules } from '../data/surfaces.js';

/** @typedef {keyof typeof contactMaterials} Material
 * @typedef {{front:boolean,rear:boolean,frontSurface:string|null,rearSurface:string|null,overDeck:boolean}} Contact
 * @typedef {{position:number[], heading:number, speed:number, vehicle:keyof typeof terrainContactRules.axles,
 *   surfaceKind:string, wheelMaterials?: (Material|null)[], frontMaterialGrip?:number, rearMaterialGrip?:number,
 *   splitGrip?:number, contactRolling?:number, roughness?:number, edgeRoll?:number, travel:number}} Rider
 * @typedef {{surfaceKindAt:(x:number,z:number,exploring:boolean,onDeck:boolean)=>string,
 *  detailAt?:(x:number,z:number,kind:string,deck:boolean)=>string}} Query
 */
/** Sample left/right casters separately. Retain the broad map material for route
 * legality and the speed governor, independent of cosmetic pavement detailing.
 * @param {Rider} rider @param {Query} query @param {Contact|undefined} contact
 * @param {boolean} exploring @param {boolean} wet @param {number} dt */
export function wheelContact(rider, query, contact, exploring, wet, dt) {
  const chair = rider.vehicle === 'chair', width = chair ? traction.track / 2 : 0;
  const [x, , z] = rider.position, dx = Math.cos(rider.heading), dz = Math.sin(rider.heading);
  const deck = contact?.overDeck ?? false;
  const offsets = terrainContactRules.axles[rider.vehicle];
  const previous = rider.wheelMaterials;
  /** @type {(Material|null)[]} */
  const samples = [];
  let rolling = 0, vibration = 0, split = 0, impulse = 0, count = 0, tilt = 0;
  for (let axle = 0; axle < 2; ++axle) {
    const center = contact ? (axle ? contact.frontSurface : contact.rearSurface) : rider.surfaceKind;
    let grip = 0;
    for (let i = 0; i < (chair ? 2 : 1); ++i) {
      if (!center) { samples.push(null); continue; }
      const sign = i ? 1 : -1;
      const px = x + dx * offsets[axle] - sign * width * dz;
      const pz = z + dz * offsets[axle] + sign * width * dx;
      const kind = chair ? query.surfaceKindAt(px, pz, exploring, deck) : center;
      const fine = query.detailAt?.(px, pz, kind, deck);
      /** @type {Material} */
      const name = fine === 'tiles' || fine === 'curb' || fine === 'shoulder' || fine === 'mud' ? fine :
        kind === 'grass' ? wet ? 'mud' : 'grass' : kind === 'gravel' ? 'gravel' : 'road';
      const profile = contactMaterials[name];
      const scale = profile.grip * (wet ? profile.wet : 1);
      const base = kind === 'paved' ? 1 : kind === 'gravel' ? .81 : .61;
      grip += scale * (kind === center ? 1 : base);
      if (chair) split += sign * (1 - scale * base) / 2;
      const old = previous?.[samples.length];
      if (old && old !== name) {
        const hit = Math.max(profile.bump, contactMaterials[old].bump);
        impulse = Math.max(impulse, hit);
        if (chair) tilt += sign * hit;
      }
      rolling += profile.rolling;
      vibration += name === 'tiles' ? profile.vibration * (1 + .7 * Math.sin(rider.travel * 13)) : profile.vibration;
      samples.push(name);
      count++;
    }
    const value = center ? grip / (chair ? 2 : 1) : 1;
    if (axle) rider.frontMaterialGrip = value;
    else rider.rearMaterialGrip = value;
  }
  rider.edgeRoll = clamp((rider.edgeRoll ?? 0) * Math.exp(-14 * dt) + tilt * .085, -.09, .09);
  rider.wheelMaterials = samples;
  rider.contactRolling = count ? rolling / count : 1;
  rider.splitGrip = split;
  rider.roughness = count ? vibration / count : 0;
  return impulse * clamp(Math.abs(rider.speed) / 5, 0, 1);
}
