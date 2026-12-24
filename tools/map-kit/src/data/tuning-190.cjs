// @ts-check
/** @typedef {{mode:'open'} | {mode:'fixed', limit:number} | {mode:'random', min:number, max:number}} RoomBudgetRule */
const tuning190=(()=>{
  const prices={
    bike:{
      tyres:{stock:0,race:280,traction:180,usedSlick:60,glue:380},
      gears:{stock:0,short:140,long:220},brakes:{stock:0,control:160,power:210},
      frame:{stock:0,aero:360,agile:280,usedFrame:80,gravity:400},
      sprint:{stock:0,burst:260,endurance:200,rocket:400,capacitor:360}
    },
    trail:{
      tyres:{stock:0,road:220,mud:180,usedSlick:60,glue:380},
      gears:{stock:0,climb:160,speed:220,rocket:400,capacitor:360},
      suspension:{stock:0,stiff:230,soft:210,usedFrame:80,gravity:400},
      brakes:{stock:0,frontDisc:160,linked:220},
      traction:{stock:0,quickEngage:180,longDrive:240}
    },
    ebike:{
      tyres:{stock:0,slick:160,grip:180,usedSlick:60,glue:380},
      motor:{stock:0,standard:120,torque:230,smooth:190,rocket:400,capacitor:360},
      brakes:{stock:0,disc:220,combo:170},
      geometry:{stock:0,shortWheelbase:150,stableWheelbase:210},
      thermal:{stock:0,quickCooling:190,regenTuning:240}
    },
    chair:{
      wheels:{stock:0,indoor:150,outdoor:180,usedSlick:60,glue:380},
      motor:{stock:0,climb:210,cruise:170,rocket:400,capacitor:360},
      caster:{stock:0,agile:160,steady:220,usedFrame:80,gravity:400},
      brakes:{stock:0,power:150,progressive:210},
      motorSplit:{stock:0,hillPulse:170,sustained:230}
    }
  };
  const illegalParts=new Set(['rocket','glue','gravity','capacitor']);
  /** @type {Record<string, number | null>} */
  const budgetPolicies={400:400,700:700,party:null};
  const blindBudgetTiers=[300,400,500,600,700];
  const maxRoomBudget=0x7fffffff;
  const defaultRandomTuningSeconds=30;
  /** @param {unknown} value */
  const normalizeBudget=value=>Object.hasOwn(budgetPolicies,String(value))?String(value):'open';
  /** @param {unknown} value */
  const budgetLimit=value=>budgetPolicies[normalizeBudget(value)]??null;

  /** @param {unknown} value @returns {value is number} */
  const validRoomAmount=value=>typeof value==='number'&&Number.isInteger(value)&&value>=0&&value<=maxRoomBudget;

  /** @param {unknown} input @returns {RoomBudgetRule | null} */
  function roomBudgetRule(input) {
    if (!input || typeof input!=='object') return null;
    const {mode,limit,min,max}=/** @type {{mode?:unknown,limit?:unknown,min?:unknown,max?:unknown}} */ (input);
    if (mode==='open') return {mode};
    if (mode==='fixed'&&validRoomAmount(limit)) return {mode,limit};
    if (mode==='random'&&validRoomAmount(min)&&validRoomAmount(max)&&min<=max) return {mode,min,max};
    return null;
  }

  /** @param {{budgetRule?: unknown, budget?: unknown, blind?: boolean}} state @returns {RoomBudgetRule} */
  function roomBudgetSelection(state) {
    const rule=roomBudgetRule(state.budgetRule);
    if (rule) return rule;
    const limit=budgetLimit(state.budget);
    if (state.blind) return {mode:'random',min:blindBudgetTiers[0],max:limit??blindBudgetTiers[blindBudgetTiers.length-1]};
    return limit===null?{mode:'open'}:{mode:'fixed',limit};
  }

  /** @param {Parameters<typeof roomBudgetSelection>[0] & {allowIllegalParts?: boolean}} state */
  const roomAllowsIllegal=state=>state.allowIllegalParts??normalizeBudget(state.budget)==='party';

  /** @param {Parameters<typeof roomBudgetSelection>[0] & {phase?:string,tuning?:{budget:number|null}|null,round?:{budget:number|null}|null}} state */
  function currentRoomBudget(state) {
    if (state.tuning) return state.tuning.budget;
    if (state.phase==='race'&&state.round) return state.round.budget;
    const rule=roomBudgetSelection(state);
    return rule.mode==='fixed'?rule.limit:null;
  }

  /** @param {string} vehicle @returns {Record<string, Record<string, number>>} */
  const catalogFor=vehicle=>prices[/** @type {keyof typeof prices} */ (vehicle)]??prices.bike;

  /** @param {string} vehicle @param {unknown} parts */
  function sanitize(vehicle,parts) {
    const selection=parts&&typeof parts==='object'?/** @type {Record<string, unknown>} */ (parts):null;
    return Object.fromEntries(Object.entries(catalogFor(vehicle)).map(([slot,options])=>{
      const key=selection?.[slot];
      return [slot,typeof key==='string'&&Object.hasOwn(options,key)?key:'stock'];
    }));
  }
  /** @param {string} vehicle @param {Parameters<typeof sanitize>[1]} parts */
  function summarize(vehicle,parts) {
    const clean=sanitize(vehicle,parts), catalog=catalogFor(vehicle);
    const items=Object.entries(clean).map(([slot,key])=>({slot,key,price:catalog[slot][key],illegal:illegalParts.has(key)}));
    return {items,total:items.reduce((sum,item)=>sum+item.price,0),illegal:items.some(item=>item.illegal)};
  }
  /** @param {string} vehicle @param {unknown} parts @param {number|null} limit @param {boolean} allowIllegal */
  function roomBuildViolation(vehicle,parts,limit,allowIllegal) {
    const build=summarize(vehicle,parts);
    if(build.illegal&&!allowIllegal) return '装有违禁魔改件';
    if(limit!==null&&build.total>limit) return `超预算 ¥${build.total-limit}`;
    return '';
  }
  /** @param {string} vehicle @param {Parameters<typeof sanitize>[1]} parts @param {unknown} policy */
  function violation(vehicle,parts,policy,limit=budgetLimit(policy)) {
    return roomBuildViolation(vehicle,parts,limit,normalizeBudget(policy)==='party');
  }
  return {protocol:9,prices,illegalParts,blindBudgetTiers,maxRoomBudget,defaultRandomTuningSeconds,
    normalizeBudget,budgetLimit,roomBudgetRule,roomBudgetSelection,roomAllowsIllegal,currentRoomBudget,
    sanitize,summarize,violation,roomBuildViolation};
})();

if(typeof module!=='undefined'&&module.exports) module.exports=tuning190;
