// Run from the FORZERO-2 checkout. Never write to the sibling checkout.
import { createRideClip } from '../../../FORZERO-6/src/replay/ride-clip.js';
import { replayGapAt } from '../../../FORZERO-6/src/replay/map-replay.js';
import { writeFileSync } from 'node:fs';

const clip = createRideClip();
const samples = [];
for (let i=1;i<=1440;i++) {
    const speed=i<1200 ? 6 : 0;
    const lean=i<1200 ? .31 : Math.max(0, .31-(i-1200)*.01);
    if (clip.due(1/120,speed,lean>=.005)) {
        clip.push({position:[Math.min(1200,i)/20,3,8],speed,lean,vehicle:'bike',
            heading:i<800 ? 3.13 : -3.13,travel:i/20,steering:.12,
            pedalPhase:(i*.04)%(2*Math.PI),sceneTime:i/120,trafficTime:i/120+5,
            brakePitch:.08,vibration:0,stand:.2,tuck:.3,compression:0});
    }
    if (i%120===0) {
        const frame=clip.sample(clip.duration()*.55);
        samples.push([i,clip.duration(),frame.position[0],frame.heading,frame.pedalPhase,
            frame.sceneTime,frame.trafficTime,clip.sample(clip.duration()).lean]);
    }
}
const gap=[0,150,400,800,900].map(t=>[t,replayGapAt({splits:[0,400,800]},{splits:[0,500,1000]},t)]);
writeFileSync(new URL('./reference.json',import.meta.url),JSON.stringify({samples,gap})+'\n',{flag:'wx'});
