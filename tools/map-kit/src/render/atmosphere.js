import { normalize } from '../core/math.js';
import { sizeCanvas } from '../core/canvas-size.js';
import { climateAt, rideWeather } from '../data/weather.js';
import { getActiveWeatherId } from '../world/weather.js';

export { knownWeather } from '../data/weather.js';
export { getActiveWeatherId, setActiveWeather } from '../world/weather.js';

export const SUN = normalize([-.55, .63, .54]);

export const weatherChoices = {
  day: {
    ...rideWeather.day,
    sun: SUN,
    sunColor: [2.24, 1.91, 1.41],
    fillLow: [.16, .191, .245],
    fillHigh: [.245, .408, .61],
    fog: [.184, .407, .60],
    sunScatter: [.91, .754, .50],
    fogDensity: .00108,
    fogHeight: .048,
    skyLow: [.365, .74, 1.06],
    skyHigh: [.019, .162, .495],
    cloudColor: [2.08, 1.93, 1.62],
    cloudAlpha: .92,
    sunGlow: [.64, .49, .285],
    cloudShadow: .28,
    exposure: 1.00,
    aoStrength: 0.44,
    headlight: 0,
  },
  sunset: {
    ...rideWeather.sunset,
    sun: normalize([.82, .34, .46]),
    sunColor: [2.30, 1.12, .50],
    fillLow: [.14, .14, .24],
    fillHigh: [.32, .24, .38],
    fog: [.44, .29, .30],
    sunScatter: [1.45, .66, .26],
    fogDensity: .00210,
    fogHeight: .075,
    skyLow: [.96, .44, .22],
    skyHigh: [.11, .16, .34],
    cloudColor: [1.32, .72, .44],
    cloudAlpha: .62,
    sunGlow: [1.48, .68, .22],
    cloudShadow: .20,
    exposure: 0.98,
    aoStrength: 0.48,
    headlight: .15,
  },
  night: {
    ...rideWeather.night,
    sun: normalize([-.35, .72, .60]),
    sunColor: [.17, .24, .42],
    fillLow: [.035, .052, .092],
    fillHigh: [.072, .112, .195],
    fog: [.025, .040, .078],
    sunScatter: [.15, .21, .38],
    fogDensity: .0028,
    fogHeight: .055,
    skyLow: [.045, .070, .128],
    skyHigh: [.010, .020, .048],
    cloudColor: [.12, .16, .25],
    cloudAlpha: .36,
    sunGlow: [.14, .20, .35],
    cloudShadow: .08,
    exposure: 1.15,
    aoStrength: 0.42,
    headlight: 1.0,
  },
  rain: {
    ...rideWeather.rain,
    sun: normalize([.36, .74, .56]),
    sunColor: [.24, .29, .33],
    fillLow: [.15, .20, .24],
    fillHigh: [.25, .33, .40],
    fog: [.23, .29, .34],
    sunScatter: [.24, .30, .35],
    fogDensity: .0046,
    fogHeight: .092,
    skyLow: [.25, .35, .43],
    skyHigh: [.072, .13, .22],
    cloudColor: [.38, .43, .47],
    cloudAlpha: .88,
    sunGlow: [.06, .08, .10],
    cloudShadow: .04,
    exposure: 0.90,
    aoStrength: 0.42,
    headlight: 0,
  },
};

// Calibrate the development renderer independently of the simulation weather.
if (import.meta.forzeroSix) {
  Object.assign(weatherChoices.rain, {
    sunColor:[.62,.495,.387], fillHigh:[.234,.354,.51], fillLow:[.061,.099,.163],
    fog:[.19,.32,.458], sunScatter:[.94,.61,.43], skyLow:[1.34,.91,.68],
    skyHigh:[.041,.099,.206], cloudColor:[.32,.48,.65], sunGlow:[.94,.61,.39],
    cloudAlpha:.96, exposure:1.12, fogDensity:.00335, aoStrength:.56, headlight:.29,
  });
  // A single daylight palette for the terrain, light volume and sky.
  Object.assign(weatherChoices.day,{
    fillLow:[.14,.116,.185], fillHigh:[.292,.39,.68], sunColor:[3.52,2.87,2.14],
    skyHigh:[.001,.24,.84], skyLow:[.94,1.88,2.3], sunGlow:[.94,.74,.47],
    fog:[.217,.57,.865], sunScatter:[1.16,1.02,.8], fogDensity:.0016, fogHeight:.035,
    cloudShadow:.59, aoStrength:.72, exposure:1.04,
  });
  Object.assign(weatherChoices.sunset,{skyLow:[1.19,.51,.21],sunGlow:[1.70,.72,.31],fog:[.42,.295,.38]});
  Object.assign(weatherChoices.night,{fillHigh:[.065,.103,.21],skyLow:[.047,.086,.163],exposure:1.21});
}

weatherChoices.cycle = { ...weatherChoices.day, ...rideWeather.cycle };
for (const id of ['cloudy','overcast','heavy']) {
  weatherChoices[id]={...weatherChoices[id==='heavy'?'rain':'day'], ...rideWeather[id]};
}
let cycleFrame = weatherChoices.cycle, sampledId='cycle', skyTick = -1, sunTick=-1;

function mixPalette(light,low,high,blend) {
  for (const [key, value] of Object.entries(low)) {
    if (key in light) continue;
    if (Array.isArray(value)) light[key] = value.map((v, i) => v + (high[key][i] - v) * blend);
    else if (typeof value === 'number') light[key] = value + (high[key] - value) * blend;
  }
}

// Apply cloud cover to the selected light, retaining headlamps and the
// dark palette at night. The old shower curve still supplies road saturation.
function timedLight(id,phase,weather) {
  const sun=climateAt(phase);
  const palette=key=>weatherChoices[key==='rain'?'day':key];
  const wet=id==='cycle'?weather:rideWeather[id];
  const precipitation=id==='cycle'?weather.precipitation:id==='heavy'?1:id==='rain'?.5:0;
  const storm=id==='cycle'?(weather.from==='rain'?1-weather.blend:0)+(weather.to==='rain'?weather.blend:0)
    :({cloudy:.28,overcast:.68,rain:.85,heavy:1}[id]??0);
  const light={...rideWeather[id],...wet,minute:sun.minute,precipitation,storm,rain:precipitation>.01};
  mixPalette(light,palette(sun.from),palette(sun.to),sun.blend);
  const cover=storm*Math.max(0,1-light.headlight);
  const rain=weatherChoices.rain;
  for(const key of ['sunColor','fillLow','fillHigh','fog','skyLow','skyHigh','sunGlow','sunScatter','cloudColor']){
    light[key]=light[key].map((v,i)=>(v+(rain[key][i]-v)*cover)*(1-.2*storm*light.headlight));
  }
  light.sun=normalize(light.sun);
  light.fogDensity+=(rain.fogDensity-light.fogDensity)*cover + (id==='heavy'?.0012:0);
  light.cloudAlpha+=(1-light.cloudAlpha)*storm;
  light.cloudShadow*=1-.9*storm;
  light.daylight=light.headlight<.1 && storm<.5;
  light.headlight=Math.max(light.headlight,precipitation*rain.headlight);
  light.noon=((palette(sun.from)===weatherChoices.day?1-sun.blend:0)+(palette(sun.to)===weatherChoices.day?sun.blend:0))*(1-storm);
  return light;
}

// Light injection, shadows and irradiance share one immutable sample. The
// tyre model evaluates the same curve at every physics tick, independent of FPS.
/** @param {number} seconds Rain timeline in simulation seconds.
 * @param {number|null} [phase] Independent lighting phase, null for a legacy preset. */
export function sampleAtmosphere(seconds,phase=null) {
  const id=getActiveWeatherId();
  if(phase==null && (id==='cloudy'||id==='overcast'||id==='heavy'))phase=0;
  const tick=id==='cycle'?Math.floor(Math.max(0,seconds)*8):0;
  // Several consecutive night minutes may fall in one 1/8 s lighting tick.
  const sun=phase==null?-1:Math.floor(phase*8)*1440+climateAt(phase).minute;
  if (id===sampledId && tick===skyTick && sun===sunTick) return;
  sampledId=id;
  skyTick=tick;
  sunTick=sun;
  if(phase!=null){
    cycleFrame=timedLight(id,phase,id==='cycle'?climateAt(tick/8):null);
    return;
  }
  if(id!=='cycle'){
    cycleFrame=weatherChoices[id];
    return;
  }
  const state = climateAt(tick / 8);
  const {from, to, blend, precipitation} = state;
  const low = weatherChoices[from], high = weatherChoices[to];
  const light = { ...rideWeather.cycle, ...state };
  mixPalette(light,low,high,blend);
  light.sun = normalize(light.sun);
  light.storm = (from === 'rain' ? 1 - blend : 0) + (to === 'rain' ? blend : 0);
  light.noon = (from === 'day' ? 1 - blend : 0) + (to === 'day' ? blend : 0);
  light.rain = precipitation > .01;
  light.daylight = (from === 'day' || to === 'day') && light.headlight < .1;
  cycleFrame = light;
}

let grade, original, graded;
/** Development preview accepts numerical light multipliers only. */
export function previewLight(settings) {
  original = null;
  grade = settings && { ...settings };
}

export function currentWeather() {
  const id = getActiveWeatherId();
  const current = id === sampledId ? cycleFrame : weatherChoices[id];
  if (!grade) return current;
  if (original !== current) {
    const scale = (values, k) => values.map(v=>v*k);
    original = current;
    graded = { ...current, exposure:current.exposure*grade.exposure,
      fogDensity:current.fogDensity*grade.haze, sunColor:scale(current.sunColor,grade.sun),
      fillLow:scale(current.fillLow,grade.sky), fillHigh:scale(current.fillHigh,grade.sky),
      aoStrength:current.aoStrength*grade.occlusion };
  }
  return graded;
}

// Keep a sparse foreground layer for speed cues, independent of world drops.
const drops=Array.from({length:import.meta.forzeroSix?20:36},(_,i)=>{
  const seed=i*137.53;
  return [((Math.sin(seed)*43758.5453)%1+1)%1,((Math.cos(seed*1.7)*23421.631)%1+1)%1,1.25+(i%5)*.14];
});
export function drawRainOverlay(canvas, speed, now, reduced = false) {
  if (!canvas || canvas.hidden) return;
  // The 3D rain pass stays active. Avoid compositing a second full-screen layer under sustained load.
  const visibility = reduced ? 'hidden' : '';
  if (canvas.style.visibility !== visibility) canvas.style.visibility = visibility;
  if (reduced) return;
  const w = canvas.clientWidth, h = canvas.clientHeight;
  if (!w || !h) return;
  sizeCanvas(canvas, w, h);
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  ctx.clearRect(0, 0, w, h);
  ctx.globalAlpha = currentWeather().precipitation ?? 1;
  ctx.strokeStyle = 'rgba(218, 234, 244, 0.16)';
  ctx.lineWidth = 0.85;
  ctx.beginPath();
  const t = now * 0.001, streak = 14 + Math.min(18, Math.abs(speed) * 1.1), slant = -4.5;
  for(let i=0;i<drops.length;i++){
    const drop=drops[i],x=drop[0]*w,y=((drop[1]+t*drop[2])%1)*(h+streak)-streak;
    ctx.moveTo(x, y);
    ctx.lineTo(x + slant, y + streak);
  }
  ctx.stroke();
}
