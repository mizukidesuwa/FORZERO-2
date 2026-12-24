// @ts-check
import {randomSource} from '../core/math.js';

/** Independent streams keep changes in one activity from rerolling another.
 * @param {number} seed @param {number} day @param {number} stream */
export function dailyRandom(seed,day,stream){
  let key=seed^Math.imul(day+1,0x9e3779b9)^Math.imul(stream+1,0x85ebca6b);
  key=Math.imul(key^(key>>>16),0x7feb352d);
  return randomSource((key^(key>>>15))>>>0);
}

/** @template T
 * @param {readonly T[]} candidates @param {()=>number} random @param {(item:T)=>number} weight */
export function drawWeighted(candidates,random,weight){
  const weights=candidates.map(weight);
  const sum=weights.reduce((a,b)=>a+b,0);
  if(!Number.isFinite(sum)||sum<=0||weights.some(n=>n<0))return;
  let roll=random()*sum;
  for(let i=0;i<candidates.length;i++)if((roll-=weights[i])<0)return candidates[i];
}

/** @typedef {{id:string,weight:number,from:number,to:number,cooldown:number}} Slot */
/** Draw without replacement, in local game minutes. Return IDs only for save files.
 * @template {Slot} T
 * @param {readonly T[]} pool @param {number[]} times @param {Record<string,number>} history
 * @param {number} day @param {()=>number} random */
export function planEvents(pool,times,history,day,random){
  const seen=new Set();
  /** @type {{id:string,at:number,until:number}[]} */
  const plan=[];
  for(const at of times){
    const item=drawWeighted(pool.filter(e=>!seen.has(e.id)&&e.from<=at&&at<e.to&&
      !(day-history[e.id]<e.cooldown)),random,e=>e.weight);
    if(!item)continue;
    seen.add(item.id);
    plan.push({id:item.id,at,until:item.to});
  }
  return plan;
}

/** @param {number} minute @param {number} seconds @param {number[][]} segments Absolute end, rate in minutes per second. */
export function advanceClock(minute,seconds,segments){
  for(const [end,rate] of segments){
    if(minute>=end)continue;
    const step=Math.min(seconds,(end-minute)/rate);
    minute+=step*rate;
    seconds-=step;
    if(seconds<=0)break;
  }
  return minute;
}

/** @param {number} minute @param {number} opens @param {number} closes @param {number[]} lengths @param {number} normalEnd */
export function sessionEnds(minute,opens,closes,lengths,normalEnd){
  const start=Math.max(opens,Math.ceil(minute));
  const end=minute<normalEnd?normalEnd:closes;
  return [...new Set([...lengths.map(n=>start+n),end])].filter(t=>t<=closes&&t>=start+5).sort((a,b)=>a-b);
}

/** One reply per item per day. Keep only the last decision about each event.
 * @typedef {Record<string,{day:number,choice:string}>} Decisions
 * @param {Decisions} memory @param {number} day @param {string} id @param {string} choice */
export function rememberChoice(memory,day,id,choice){
  if(memory[id]?.day>=day)return false;
  memory[id]={day,choice};
  return true;
}

/** A scheduled session accepts late arrivals until its exclusive end.
 * @param {number} minute @param {{start:number,deadline:number,end:number}} slot
 * @param {boolean} attended @param {boolean} cancelled */
export function attendancePhase(minute,slot,attended,cancelled){
  if(cancelled&&(attended||minute>=slot.start))return 'cancelled';
  if(attended)return 'attended';
  if(minute>=slot.end)return 'absent';
  if(minute>slot.deadline+Number.EPSILON*slot.deadline)return 'late';
  return minute<slot.start?'upcoming':'roll';
}
