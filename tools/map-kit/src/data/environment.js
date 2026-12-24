// @ts-check
export const WEEKLY_SEED_PATTERN = /^[A-Z]\d-W\d{8}$/;
export const WIND_LABELS = ['偏西风', '西北风', '偏北风', '东北风', '偏东风', '东南风', '偏南风', '西南风'];
/** @satisfies {import('./weather.js').WeatherId[]} */
export const WEEKLY_WEATHERS = ['day', 'sunset', 'night', 'rain'];

/** @satisfies {Record<string, [course:string, ...fractions:number[]][]>} */
export const puddleCourseStations = {
  bloomsbury:[['quad',.15,.49,.83],['malet',.18,.44,.91],['fitzroy',.24,.59],['russell',.31,.65],
    ['euston',.16,.57,.79],['museum',.29,.73],['argyle',.17,.48],['holborn',.27,.84],
    ['woburn',.2,.53,.72],['oxford',.37,.72],['fields',.23,.82],['grays-inn',.32,.59,.85]],
  'tai-tam-tuk': [['tai-tam-endurance', .014, .18, .36, .52, .79, .92], ['parker-lmd-downhill', .24, .61]],
  yuehai:[['wenshan',.22,.48,.68,.89],['first-ride',.13,.41,.78],['shuttle-run',.19,.40],
    ['hill-trail',.21,.76],['dorm-run',.18,.45,.89],['park-loop',.23,.52,.78],['baishi',.14,.37,.61,.86],['endurance',.13,.24,.39,.79,.93]],
  whut:[['morning',.17,.47,.91],['lake-ring',.31,.77],['campus-link',.2,.46,.68],['night-return',.26,.6],['avenue',.24,.64],['bole',.32,.55]],
  gdut: [['gongyi',.13,.35,.54,.79],['tuanknot',.14,.41,.62],['dorm-express',.18,.57,.74],['cricket',.26,.55],['outer-ring',.62,.83]],
  zzu: [['yuanhe',.15,.34,.6,.89],['meihu',.11,.52],['four-gardens',.14,.36,.65,.81],['heyuan',.27,.61],['houshan',.22,.51,.8]],
  szu: [['libraries', .13, .32, .61, .83], ['lakes', .16, .39, .67], ['lixiang-park', .23, .49, .75]],
  ucl: [['quad-sprint', .18, .40, .69], ['square-circuit', .17, .38, .63, .86], ['store-museum-gp', .24, .49, .76]],
  shunde: [['qingyun-lake', .075, .18, .30, .42, .53, .66, .79, .91], ['shenbu-climb', .12], ['shenbu-descent', .90]],
  shunde2: [['shunde2-lake', .14, .27, .44, .56], ['shunde2-climb', .78]],
};

export const puddleRadius = { base: 1.06, spread: .12, repeats: 3 };
export const customWindLimits = { maxSpeed: 15, lastDirection: 7 };
