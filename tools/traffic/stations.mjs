// Select existing district trips or commute lines by an unambiguous chain of
// graph nodes. Only the exporter knows these names. Phases are service seconds.
export const plans = {
  whut: { stations: [
    { source:'trip', out:'dorm nh west', back:'west nh dorm', cross:'canteen west boW',
      stop:'nh', junction:'west', phase:0 },
  ] },
  gdut: { stations: [
    { source:'commute', out:'arts library teach', back:'teach library arts', cross:'bookN library square',
      stop:'return-dwell', junction:'library', phase:8 },
  ] },
  zzu: { slowNodes:['lingE'] },
};
