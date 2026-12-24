// Regression inputs only. The two timed paths share x/z at the bridge.
// Keep the third path for a cross-map delivery with an independent finish gate.
export const deckFixture = JSON.stringify({
  format: "forzero-map",
  schemaVersion: 2,
  assetVersion: 6,
  id: "fixture-deck",
  mapRevision: "1",
  name: "双层路网测试",
  station: "Station",
  bounds: {"minX":-108,"maxX":116,"minZ":-58,"maxZ":118},
  terrain: {"columns":5,"rows":5,"color":"#8b9f77","heights":[-3,0,0,0,-1,-3,0,0,0,-1,-3,0,0,0,1,-3,0,0,1,5,-3,0,0,2,7]},
  spawn: {"point":[16,56],"heading":-1.5707963267948966},
  resetPoints: [
    {"point":[0,-44],"heading":1.5707963267948966},
    {"point":[0,69],"heading":1.5707963267948966},
    {"point":[81,86],"heading":3.141592653589793},
  ],
  roads: [
    {"id":"lock-road","surface":"gravel","halfWidth":5,"points":[[0,-52],[0,0],[0,54],[0,94]]},
    {"id":"deck-approach","surface":"paved","halfWidth":1.5,"points":[[-16,64],[-16,7],[-16,2],[-15.45,0.68],[-14,0],[-10,0],[0,0],[10,0],[14,0],[15.45,0.68],[16,2],[16,7],[16,64]]},
    {"id":"station-road","surface":"paved","halfWidth":4.5,"points":[[-71,54],[-16,54],[0,54],[16,54],[41,54],[51,57],[59,64],[68,76],[81,86],[108,86]]},
    {"id":"terrace-cut","surface":"paved","halfWidth":3.2,"points":[[81,86],[87,92],[90,102],[91,112]]},
  ],
  courses: [
    {"id":"lock-gravel","name":"lock-gravel","description":"Regression fixture lock-gravel","sections":[{"road":"lock-road","start":0.12,"end":0.92}],"gates":[{"at":0,"name":"G0"},{"at":0.2952054794520548,"name":"G1","halfWidth":1.5},{"at":0.71,"name":"G2"},{"at":1,"name":"G3"}]},
    {"id":"fixture-flyover","name":"fixture-flyover","description":"Regression fixture fixture-flyover","flyover":true,"sections":[{"road":"deck-approach","start":0.038,"end":0.962}],"gates":[{"at":0,"name":"G0","halfWidth":1.5},{"at":0.5,"name":"G1","halfWidth":1.5},{"at":1,"name":"G2","halfWidth":1.5}]},
    {"id":"terrace-delivery","name":"terrace-delivery","description":"Regression fixture terrace-delivery","sections":[{"road":"station-road","start":0.08,"end":0.93}],"gates":[{"at":0,"name":"G0"},{"at":0.39,"name":"G1"},{"at":0.78,"name":"G2"},{"at":1,"name":"G3"}]},
  ],
  water: [
    {"minX":-99,"maxX":-55,"minZ":-47,"maxZ":40,"level":-0.4},
  ],
  cliffs: [
    {"minX":101,"maxX":115,"minZ":96,"maxZ":117},
  ],
  courierSites: [
    {"id":"lock-station","name":"桥南驿站投递点","district":"测试南堤","courseId":"lock-gravel","gateIndex":2},
    {"id":"terrace-pavilion","name":"望水亭投递点","district":"坡脚街","courseId":"terrace-delivery","gateIndex":3},
  ],
  assets: [
    {"id":"cycle-footbridge","x":0,"z":0,"span":32},
    {"id":"park-pavilion","x":96,"z":74},
    {"id":"flowering-tree","x":81,"z":72,"yaw":0.5},
    {"id":"flowering-tree","x":110,"z":76,"yaw":1.7},
    {"id":"flowering-tree","x":72,"z":94,"yaw":2.8},
    {"id":"reed-clump","x":-59,"z":-26,"yaw":0.4},
    {"id":"reed-clump","x":-60,"z":-7,"yaw":1.5},
    {"id":"reed-clump","x":-57,"z":12,"yaw":2.9},
  ],
});

export const deliveryStory = JSON.stringify({
  "format": "forzero-story",
  "schemaVersion": 1,
  "id": "fixture-dispatch",
  "version": "1",
  "chapters": [{
    "id": "late-delivery",
    "entry": "dispatcher",
    "nodes": [
      { "id": "dispatcher", "type": "dialogue", "speaker": "测试驿站", "text": "望水亭的灯还没点。你可以先试跑桥下碎石道，或者直接把灯芯送过去。", "next": "choose-route" },
      { "id": "choose-route", "type": "choice", "options": [
        { "optionId": "trial", "text": "用 ¥400 配装跑桥下计时", "next": "travel-for-trial" },
        { "optionId": "delivery", "text": "先去望水亭送灯芯", "next": "travel-for-delivery" }
      ] },
      { "id": "travel-for-trial", "type": "activity", "action": "travel", "next": "timed-gravel",
        "parameters": { "mapId": "fixture-deck", "mapRevision": "1" } },
      { "id": "travel-for-delivery", "type": "activity", "action": "travel", "next": "deliver-fuel",
        "parameters": { "mapId": "fixture-deck", "mapRevision": "1" } },
      { "id": "timed-gravel", "type": "activity", "action": "time-trial",
        "parameters": { "mapId": "fixture-deck", "mapRevision": "1", "routeCode": "R1.fixture-deck.f.lock-gravel.forward.1", "budget": 400 },
        "branches": [{ "status": "completed", "fact": "timeMs", "atMost": 19000, "next": "fast-run" }],
        "fallback": "retry-gravel" },
      { "id": "fast-run", "type": "dialogue", "speaker": "测试驿站", "text": "十九秒以内，碎石路跑熟了。灯芯在站里，顺坡脚街送到望水亭。", "next": "deliver-fuel" },
      { "id": "retry-gravel", "type": "choice", "options": [
        { "optionId": "retry", "text": "调整配装再试一次", "next": "timed-gravel" },
        { "optionId": "deliver", "text": "先完成投递", "next": "deliver-fuel" }
      ] },
      { "id": "deliver-fuel", "type": "activity", "action": "courier",
        "parameters": { "mapId": "fixture-deck", "mapRevision": "1", "landmarkId": "terrace-pavilion" },
        "branches": [{ "status": "completed", "fact": "landmarkId", "equals": "terrace-pavilion", "next": "light-the-lantern" }],
        "fallback": "deliver-fuel" },
      { "id": "light-the-lantern", "type": "dialogue", "speaker": "望水亭管理员", "text": "灯亮了。从亭子往下看，桥面和桥下的骑手正好错身。", "next": "delivery-complete" },
      { "id": "delivery-complete", "type": "end", "rewards": [{ "id": "fixture-stamp", "scope": "chapter" }] }
    ]
  }]
});
