// @ts-check
// Road centre guides in the same east/south survey as the static geometry.
// Paired carriageways on Euston Road share an approximate axis, not a live feed.
// Real junction keys, in travel order. Keep the cones off the double-decker
// corridors and use the far end of the block when a side street splits it.
/** @type {import('./campus-events.js').EncounterDistrict} */
export const londonEncounters={
  leftHand:true,
  sites:[
    {via:'-702.8,1.7 -572.7,-33.6 -529.1,-52.2',allow:['works','stop'],fraction:.55}, // Euston Road west
    {via:'-315,-111.8 -198.1,-161.9',allow:['stop'],fraction:.5}, // west of Gower Street
    {via:'-390.9,-350.3 -390.1,-277.1 -386,-201.1 -383.8,-190.6 -376,-165.9',allow:['works'],fraction:.56}, // Hampstead Road
    {via:'931.5,-526 895.2,-601.3 854.3,-685 851.7,-689.7 826,-713.8',allow:['stop','works'],fraction:.6}, // Gray's Inn Road
    {via:'973.3,969.2 961.8,941.6 923.4,852.9 915.8,817.9 895.1,767.3',allow:['works','stop'],fraction:.37}, // Kingsway
    {via:'941.6,456.2 998,428.4 1067,400.9 1108.8,382.5',allow:['works','stop'],fraction:.53}, // Theobalds Road
  ],
  // The seven time bands follow the same clock as automatic traffic.
  trips:[
    ['135.7,-116.3 49.3,-243.8 -13.5,-208.3'],
    ['139.3,-111.1 198.3,-152.4 110.2,-280.8','139.3,-111.1 198.3,-152.4 242.1,-91.8'],
    ['358.6,233.4 428.8,338.5 342.5,399.7'],
    ['108.7,382.5 143.3,433.7 95.2,467.3','108.7,382.5 143.3,433.7 185.6,404.1'],
    ['-56,431.6 -109.9,465.2 -144.1,414.8'],
    ['198.3,-152.4 110.2,-280.8 49.3,-243.8','198.3,-152.4 110.2,-280.8 184.7,-325.7'],
    ['326.3,203.7 358.6,233.4 426.4,181.2','326.3,203.7 358.6,233.4 428.8,338.5'],
  ],
  gates:[
    ['-196,-28 -133.8,-67.3 -109.7,-32.3','-196,-28 -133.8,-67.3 -162.5,-110.1'],
    ['185.6,404.1 242.9,364 193.8,292','185.6,404.1 242.9,364 274,409.7'],
  ],
};

// mapPreset selects a model variant and cruising speed for the built-in
// player-map catalog. Do not infer these from the first line of each kind.
/** @typedef {'bus'|'cab'|'car'|'bike'} LondonKind
 * @typedef {{street:string,route?:number,kind:LondonKind,paint?:string,speed:number,lane:number,
 * counts:[number,number,number],stops:number[][],points:number[][],mapPreset?:boolean}} LondonLine */
/** @type {LondonLine[]} */
export const londonLines = [
  {street:'Euston Road',route:390,kind:'bus',mapPreset:true,speed:10.8,lane:4.35,counts:[4,6,8],
    stops:[[0,-282],[427,-540],[580,-637]],
    points:[[-176,-189],[-136,-209],
      [-65,-247],[0,-282],[65,-318],[153,-368],[177,-382],[236,-418],[282,-446],
      [327,-475],[379,-510],[427,-540],[455,-556],[465,-562],[475,-569],[486,-575],[509,-593],[580,-637],[626,-668],[667,-700]]},
  {street:'Gower Street',kind:'cab',mapPreset:true,speed:9.2,lane:1.92,counts:[4,7,11],stops:[],
    points:[[-190,-151],[-169.8,-120.7],[-134,-67.3],[-85.8,4.2],[9.4,146.1],[25.8,170.2],[89.5,263.4],[118.2,304.6],[175.5,389.1],[227,466]]},
  {street:'Tottenham Court Road',kind:'bus',speed:9.5,lane:1.92,counts:[3,5,8],
    stops:[[-293,34],[-140,300],[55,610]],
    points:[[-334,-63],[-313,-11],[-294,33],[-252,110],[-209,186],[-175,241],[-141,300],[-109,352],
      [-54,436],[5,528],[61,617],[114,704],[154,769],[182,837]]},
  {street:'Malet Street',kind:'cab',speed:7.6,lane:1.58,counts:[2,3,5],stops:[],
    points:[[89,138],[112.4,172.2],[193.8,292],[242.9,364],[286.9,428.5]]},
  {street:'Bedford Way',kind:'cab',speed:8.2,lane:1.6,counts:[2,3,4],stops:[],
    points:[[301.3,-6.8],[426.4,181.2]]},
  // Two-way daytime traffic. Use the undivided sections only. The two-wheel
  // deliveries follow the cross-town cycling streets, clear of the new square.
  {street:'Eversholt Street',kind:'car',mapPreset:true,paint:'#467984',speed:8.8,lane:1.86,counts:[2,4,7],stops:[],
    points:[[-197.2,-886.7],[-162.2,-833.5],[-144.3,-805.2],[-102.7,-741],[-58.9,-673.6],[-42.5,-652.6],[-20.5,-621.2],
      [34.2,-542.9],[61.5,-502.5],[96.4,-451.6],[111.8,-429.1]]},
  {street:'Guilford Street',kind:'car',paint:'#c6ba9b',speed:8.4,lane:1.71,counts:[3,5,8],stops:[],
    points:[[557.8,205.4],[573.2,195.2],[603.2,174.3],[628.1,165.7],[706,136.5],[748.7,121.4],[773.9,111.8],[862,78.5],
      [927.4,55.8],[946.7,48.7],[961.8,42.6],[1028.2,18.2],[1103.3,-9.4],[1120.8,-16.4],[1163.7,-30.8],[1175,-36]]},
  {street:'Southampton Row',kind:'car',paint:'#90534d',speed:8.5,lane:1.88,counts:[1,3,5],stops:[],
    points:[[614.9,277.4],[625.6,289.9],[655.8,331.6],[678.3,360.2],[694.7,380.4],[747,451.5],[773,487.8],[790.3,510.9],[802.9,526.5]]},
  {street:'Great Portland Street',kind:'car',paint:'#69758a',speed:7.9,lane:1.49,counts:[3,6,10],stops:[],
    points:[[-773.9,83.4],[-761.3,127.7],[-745.9,177.8],[-743,183.6],[-742.5,190.1],[-739.5,200.6],[-736.2,205.6],
      [-732.9,217.3],[-733.3,224.3],[-712.9,300.6],[-695.4,355.9],[-674.9,432.9],[-648.3,524.8],[-644.7,532.2],
      [-642.9,542.3],[-642.3,547.3],[-642.1,551.6],[-637.4,567.4],[-633,579.9],[-607.7,672.8],[-600.4,703.2],[-598.2,711.9],
      [-583.9,764],[-569,816.2],[-551.7,876.8],[-543,909.4],[-540.6,923.1],[-535.5,941.4]]},
  {street:'Torrington Place',kind:'bike',mapPreset:true,paint:'#c44d31',speed:5.3,lane:1.68,counts:[2,4,7],stops:[],
    points:[[-150.8,282.4],[-136.2,273.5],[-112,258.5],[-89,244.2],[-65.7,229.5],[-43.5,215.7],[-34.8,210.7],
      [-16,198.4],[-4.8,191.3],[13.4,179.5],[16.4,176.3],[25.8,170.2],[49.8,155.2],[83.4,133.9],[102.8,121.4],[117.5,112.8]]},
  {street:'Tavistock Place',kind:'bike',paint:'#378675',speed:5.7,lane:1.61,counts:[2,4,6],stops:[],
    points:[[355,-77.8],[363.9,-83.5],[371,-85.9],[381,-93.8],[390.1,-100.4],[423.2,-122.1],[428.9,-126.9],
      [435.1,-130.2],[443.9,-136.3],[456.7,-146.5],[493.5,-171.9],[508.2,-181.7],[519,-187.3],[553.6,-198.6],[594.8,-214],[628,-227]]},
  {street:'Great Russell Street',kind:'bike',paint:'#df933a',speed:4.8,lane:1.81,counts:[2,4,7],stops:[],
    points:[[154,769.3],[207.8,749.3],[284.6,721.4],[329.3,705.6],[335.3,702],[365.2,691.3],[372.9,689],[383.3,686.8],
      [394.9,682.9],[417.6,673.8],[434.8,666.8],[456.2,654.6],[475,642.1],[502.4,623.7],[528.1,608.1],[569.6,581.1],[596.1,562.7],[637,534.6]]},
];

// Approximate kerb positions beside the three Euston Road dwell points.
// [east, south, heading along the approaching carriageway]
export const busFlags=[
  [-1.95,-293.21,.497],[.74,-271.61,.497+Math.PI],
  [423.98,-552.10,.557],[429.84,-526.74,.557+Math.PI],
  [576.78,-647.79,.556],[582.38,-624.36,.556+Math.PI],
];

// Seven-segment 390 shared by the vehicle display and the roadside flags.
/** @type {number[][]} */
export const routeNumber=[];
for(const [index,digit] of ['abcdg','abcdfg','abcdef'].entries()){
  const u=(index-1)*1.5;
  for(const [j,key] of ['a','g','d'].entries())if(digit.includes(key))
    routeNumber.push([u,1-j,1,.23]);
  for(const [j,key] of ['b','c','e','f'].entries())if(digit.includes(key))
    routeNumber.push([u+(j<2?.5:-.5),j===0||j===3?.5:-.5,.23,1]);
}
