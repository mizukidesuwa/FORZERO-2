// @ts-check

/** Fields authored in a gameplay node and facts that its conditions may read. */
export const careerActions = Object.freeze({
  'time-trial': Object.freeze({ parameter: 'routeCode', facts: Object.freeze(['timeMs']) }),
  visit: Object.freeze({parameter:'landmarkId',facts:Object.freeze(['landmarkId','timeMs'])}),
  courier: Object.freeze({ parameter: 'landmarkId', facts: Object.freeze(['landmarkId', 'timeMs']) }),
  'campus-ride':Object.freeze({parameter:'task',facts:Object.freeze(['timeMs','arrived'])}),
  travel: Object.freeze({ parameter: null, facts: Object.freeze(['mapId']) }),
});

export const storyPackageRules = Object.freeze({
  format:'forzero-story', maxBytes:128_000, chapters:16, nodes:256, choices:12, branches:16, idLength:64, textLength:1200,
  previewSeconds:7, contacts:32, conversations:32, schedule:64, messages:96, maxLifetime:86400,
  visit:{radius:10,stop:1.15,hold:.65,saveEvery:4},
});
