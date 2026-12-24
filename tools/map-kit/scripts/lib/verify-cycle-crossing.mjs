import assert from 'node:assert/strict';
import { makeCyclist, moveCyclist } from '../../src/ride/physics.js';
import { stockBike } from '../../src/ride/vehicles.js';
import { ROAD_Y } from '../../src/core/math.js';

/** Place the stock bicycle at the test entrance once. All subsequent movement uses rider input.
 * @param {((rider: ReturnType<typeof makeCyclist>, dt: number) => void) | null} [onStep] */
export function rideStreetWaypoints(points, query, event, label, maxSeconds=100,onStep=null,cruise=4.6) {
  const rider=makeCyclist(event,stockBike,'bike',null,query);
  const [x,,z]=points[0], next=points[1];
  rider.position=[x,query.rideElevation(x,z)+ROAD_Y,z];
  rider.heading=Math.atan2(next[2]-z,next[0]-x);
  let index=1, highest=rider.position[1], lowest=highest;
  for(let tick=0;tick<120*maxSeconds;tick++){
    const [x,y,z]=rider.position, target=points[index];
    const distance=Math.hypot(x-target[0],z-target[2]);
    highest=Math.max(highest,y); lowest=Math.min(lowest,y);
    if(distance<.8){
      if(++index===points.length) return {highest,lowest,finish:y,meters:rider.travel,seconds:tick/120};
      continue;
    }
    const angle=Math.atan2(target[2]-z,target[0]-x)-rider.heading;
    const delta=Math.atan2(Math.sin(angle),Math.cos(angle));
    const speed=Math.min(cruise,1.9+distance*.30)/(1+Math.abs(delta)*.46);
    moveCyclist(rider,{
      gas:rider.speed<speed, brake:rider.speed>speed+.45,
      steering:Math.max(-1,Math.min(1,delta*2.3-rider.yawRate*.13)),
    },1/120,true,null,null,[],query);
    onStep?.(rider,1/120);
  }
  assert.fail(label+' stopped before waypoint '+index+' at '+rider.position.join(','));
}

export function verifyCycleCrossing(bridge, query, event) {
  const {half,run,top,point}=bridge;
  const over=[[-half,run+2],[-half,7],[-half,2],[-half+.55,.68],[-half+2,0],
    [half-2,0],[half-.55,.68],[half,2],[half,7],[half,run+2]].map(([u,v])=>point(u,0,v));
  const under=[-13,-2,3,15].map(v=>point(0,0,v));
  for(const reverse of [false,true]){
    const orient=points=>reverse?[...points].reverse():points;
    const ride=rideStreetWaypoints(orient(over),query,event,'cycle ramp');
    const [x,,z]=orient(over).at(-1);
    assert.ok(Math.abs(ride.highest-top)<.06 && Math.abs(ride.finish-query.rideElevation(x,z))<.09,
      'The stock bicycle must crest the span and descend to the opposite sidewalk');
    const road=rideStreetWaypoints(orient(under),query,event,'underpass');
    assert.ok(road.highest<top-3.8,'Ground traffic must stay below the deck');
    console.log('Cycle crossing '+(reverse?'reverse':'forward')+': '+ride.meters.toFixed(1)+' m, peak '+
      ride.highest.toFixed(2)+' m, exit '+ride.finish.toFixed(2)+' m; underpass '+road.highest.toFixed(2)+' m.');
  }
}
