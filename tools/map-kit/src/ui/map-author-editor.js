import { showAssetPreview } from './asset-preview.js';
import {
  evaluateMapCandidate,
  findUnsupportedMapFields,
  formatUnsupportedFieldsMessage,
  inspectPlacement,
  parseEditorMapPackage,
  stripUtf8Bom,
} from './asset-inspection.js';
import { initialPlacement, starter } from '../data/asset-examples.js';
import {
  mapAuthoringLimits as limits,
  mapPackageVersion,
  mapTrafficBarrierTypes,
  mapTrafficDirections,
  mapTrafficVehicleKinds,
  trafficMapPackageVersion,
} from '../data/map-authoring.js';
import { footprintCorners, pointDistance } from '../world/geometry.js';
import { parseMapPackage } from '../world/map-package-format.js';
import { createMapPackageScene } from '../world/map-package-scene.js';

export {
  evaluateMapCandidate,
  findUnsupportedMapFields,
  formatUnsupportedFieldsMessage,
  parseEditorMapPackage,
  stripUtf8Bom,
};

function initEditor() {
const byId = id => document.getElementById(id);
const canvas = byId('canvas'), ctx = canvas.getContext('2d');
const inspector = byId('inspector'), viewport = byId('viewport');
const selection = { type:'map', index:0, sub:0 };
const typeLabel = { map:'地图', roads:'道路', assets:'资产', courses:'赛线', spawn:'出生点',
  resetPoints:'复位点', terrain:'高度节点', water:'水域', cliffs:'落崖区', courierSites:'闪送地标',
  trafficRoutes:'交通路线', trafficWorks:'施工点' };
const vehicleKindLabel = {
  bike:'自行车 bike', shared:'共享单车 shared', ebike:'电动车 ebike', shuttle:'校车 shuttle',
  car:'轿车 car', service:'施工车 service', cab:'出租车 cab', bus:'大巴 bus',
};
const directionLabel = { both:'双向 both', forward:'正向 forward', reverse:'反向 reverse' };
const barrierTypeLabel = { panel:'红白轻围挡 panel', ballast:'黄黑配重板 ballast' };
const groups = ['roads','assets','courses','resetPoints','water','cliffs','courierSites'];
const modes = document.querySelectorAll('[data-mode]');
const snap = value => Math.round(value * 10) / 10;
let catalog = JSON.parse(byId('asset-catalog').textContent);
let draft = starter(), preview, checked, pendingCheck, drag, previous = [], next = [];
let hasEditableDraft = false;
let blockedMessage = null;
let pendingRepair = null;
let openRequestId = 0;
let mode = 'select', placement = null;
let view = { x:0, z:0, scale:1, width:1, height:1 };
let terrainCanvas, terrainCtx, cachedTerrainVersion = -1, terrainVersion = 0;

function element(tag, text) {
  const item = document.createElement(tag);
  if (text !== undefined) item.textContent = text;
  return item;
}

function button(label, click, attributes = {}) {
  const item = element('button', label);
  item.type = 'button';
  item.addEventListener('click', click);
  for (const [name, value] of Object.entries(attributes)) item.setAttribute(name, value);
  return item;
}

function remember() {
  previous.push(structuredClone(draft));
  if (previous.length > 50) previous.shift();
  next = [];
  editAvailability();
}

function editAvailability() {
  byId('undo').disabled = !previous.length;
  byId('redo').disabled = !next.length;
}

function clearPendingRepair() {
  pendingRepair = null;
  byId('repair-prompt').hidden = true;
}

function showPendingRepair(candidate) {
  pendingRepair = candidate;
  byId('repair-prompt').hidden = false;
  byId('repair-dismiss').hidden = candidate.fromInitial;
}

function restore(from, to) {
  if (!hasEditableDraft || !from.length) return;
  clearPendingRepair();
  to.push(draft);
  draft = from.pop();
  terrainVersion++;
  select('map');
  check();
  editAvailability();
}

function replaceDraft(value, { recordHistory = true, prechecked = null } = {}) {
  clearPendingRepair();
  blockedMessage = null;
  if (recordHistory && hasEditableDraft) remember();
  else if (!recordHistory) {
    previous = [];
    next = [];
    editAvailability();
  }
  hasEditableDraft = true;
  draft = value;
  terrainVersion++;
  select('map');
  fit();
  if (prechecked) {
    clearTimeout(pendingCheck);
    pendingCheck = null;
    checked = prechecked.pack;
    preview = prechecked.scene;
    byId('export-map').disabled = false;
    reportCapacity(checked, preview);
    paint();
  } else {
    check();
  }
}

function change(apply, rebuild = true) {
  if (!hasEditableDraft) return;
  clearPendingRepair();
  remember();
  apply();
  if (rebuild) renderInspector();
  renderObjects();
  scheduleCheck();
}

function select(type, index = 0, sub = 0) {
  placement = null;
  Object.assign(selection, {type,index,sub});
  renderInspector();
  renderObjects();
  paint();
}

function setMode(value) {
  mode = value;
  placement = null;
  canvas.style.cursor = value === 'pan' ? 'grab' : 'crosshair';
  for (const item of modes) item.setAttribute('aria-pressed', item.dataset.mode === mode);
}

function scheduleCheck() {
  checked = null;
  preview = null;
  byId('export-map').disabled = true;
  paint();
  clearTimeout(pendingCheck);
  pendingCheck = setTimeout(check, 80);
}

function report(text, invalid = false) {
  const status = byId('validation');
  status.textContent = text;
  status.classList.toggle('invalid', invalid);
}

function reportCapacity(pack, scene) {
  const distance = scene.authoring.lanes.reduce((sum, lane) => sum + lane.path.length, 0);
  const nodes = pack.roads.reduce((sum, road) => sum + road.points.length, 0);
  const gates = pack.courses.reduce((sum, course) => sum + course.gates.length, 0);
  const forwardOnly = scene.events.filter(event => event.supportsReverse === false).map(event => event.id);
  report(`${pack.name} · ${pack.mapRevision} · 校验通过 · ${(distance/1000).toFixed(2)} km · ${nodes} 节点 · ${pack.assets.length} 物件 · ${gates} 门`
    + (forwardOnly.length ? ` · 仅正向(${forwardOnly.join('、')})` : ''));
}

function syncDraftStateSilent() {
  clearTimeout(pendingCheck);
  pendingCheck = null;
  if (!hasEditableDraft || blockedMessage) {
    checked = null;
    preview = null;
    byId('export-map').disabled = true;
    return;
  }
  try {
    const pack = parseMapPackage(JSON.stringify(draft));
    const unsupported = findUnsupportedMapFields(draft, pack);
    if (unsupported.length) throw new Error(formatUnsupportedFieldsMessage(unsupported));
    preview = createMapPackageScene(pack);
    checked = pack;
    byId('export-map').disabled = false;
  } catch {
    checked = null;
    preview = null;
    byId('export-map').disabled = true;
  }
}

function reportRejection(message) {
  syncDraftStateSilent();
  report(message, true);
  paint();
}

function check() {
  clearTimeout(pendingCheck);
  pendingCheck = null;
  if (!hasEditableDraft || blockedMessage) {
    checked = null;
    preview = null;
    byId('export-map').disabled = true;
    if (blockedMessage) report(blockedMessage, true);
    paint();
    return;
  }
  try {
    const pack = parseMapPackage(JSON.stringify(draft));
    const unsupported = findUnsupportedMapFields(draft, pack);
    if (unsupported.length) throw new Error(formatUnsupportedFieldsMessage(unsupported));
    preview = createMapPackageScene(pack);
    checked = pack;
    byId('export-map').disabled = false;
    reportCapacity(pack, preview);
  } catch (error) {
    checked = null;
    preview = null;
    byId('export-map').disabled = true;
    report(error.message, true);
  }
  paint();
}

function selected() {
  const {type,index} = selection;
  if (type === 'trafficRoutes') return draft.traffic?.routes?.[index];
  if (type === 'trafficWorks') return draft.traffic?.works?.[index];
  return groups.includes(type) ? draft[type]?.[index] : draft[type];
}

function renderAssets() {
  byId('catalog-version').textContent = 'v' + catalog.version;
  byId('assets').replaceChildren(...Object.entries(catalog.assets).map(([id, asset]) => {
    const item = button(asset.name, () => {
      setMode('select');
      placement = { type:'assets', id };
      report('点击地图放置 ' + asset.name);
    }, { draggable:'true', title:asset.description });
    item.append(element('small', id + ' · v' + asset.since));
    item.addEventListener('dragstart', event => event.dataTransfer.setData('application/x-forzero-asset', id));
    return item;
  }));
}

function renderObjects() {
  const items = [button('地图属性', () => select('map')), button('出生点', () => select('spawn'))];
  for (const type of groups) for (const [index, item] of (draft[type] ?? []).entries()) {
    items.push(button(typeLabel[type] + ' · ' + (item.id ?? index + 1), () => select(type,index),
      { 'aria-pressed':String(selection.type === type && selection.index === index) }));
  }
  if (draft.traffic) {
    for (const [index, item] of (draft.traffic.routes ?? []).entries()) {
      items.push(button(typeLabel.trafficRoutes + ' · ' + item.id, () => select('trafficRoutes', index),
        { 'aria-pressed':String(selection.type === 'trafficRoutes' && selection.index === index) }));
    }
    for (const [index, item] of (draft.traffic.works ?? []).entries()) {
      items.push(button(typeLabel.trafficWorks + ' · ' + item.id, () => select('trafficWorks', index),
        { 'aria-pressed':String(selection.type === 'trafficWorks' && selection.index === index) }));
    }
  }
  byId('objects').replaceChildren(...items);
}

function field(label, value, update, choices = null) {
  const wrap = element('label', label), input = element(choices ? 'select' : 'input');
  wrap.className = 'field';
  if (choices) {
    for (const choice of choices) input.add(new Option(String(choice), String(choice)));
    input.value = String(value ?? '');
  } else if (typeof value === 'boolean') {
    input.type = 'checkbox';
    input.checked = value;
  } else {
    input.type = typeof value === 'number' ? 'number' : 'text';
    if (input.type === 'number') input.step = 'any';
    input.value = value ?? '';
  }
  let current = value;
  input.addEventListener('change', () => {
    const updated = typeof value === 'boolean' ? (choices ? input.value === 'true' : input.checked) :
      typeof value === 'number' ? input.valueAsNumber : input.value;
    if (typeof updated === 'number' && !Number.isFinite(updated)) {
      input.value = current;
      return;
    }
    current = updated;
    change(() => update(updated), false);
  });
  wrap.append(input);
  return wrap;
}

function fields(target, source, entries) {
  for (const [key,label,choices] of entries) {
    target.append(field(label, source[key], value => { source[key] = value; }, choices));
  }
}

function toolbar(target, ...buttons) {
  const wrap = element('div');
  wrap.className = 'controls';
  wrap.append(...buttons);
  target.append(wrap);
}

function nextId(type, prefix) {
  let n = 1;
  const ids = new Set((draft[type] ?? []).map(item => item.id));
  while (ids.has(prefix + n)) n++;
  return prefix + n;
}

function addObject(type, value) {
  change(() => {
    if (type === 'water' || type === 'cliffs' || type === 'courierSites') draft.schemaVersion = mapPackageVersion;
    (draft[type] ??= []).push(value);
    Object.assign(selection, { type, index:draft[type].length - 1, sub:0 });
  });
}

function addRoad() {
  const {minX,maxX,minZ,maxZ} = draft.bounds;
  const z = snap((minZ + maxZ) / 2), length = maxX - minX;
  addObject('roads', {id:nextId('roads','road-'),halfWidth:3.5,surface:'paved',
    points:[[snap(minX + length * .12),z],[snap(maxX - length * .12),z]]});
}

function addCourse() {
  const road = draft.roads[0];
  if (!road) return report('请先添加道路。',true);
  addObject('courses',{id:nextId('courses','course-'),name:'新赛线',sections:[{road:road.id,start:.2,end:.85}],
    gates:[{at:0,name:'起点',halfWidth:3},{at:1,name:'终点',halfWidth:3}]});
}

function addRegion(type) {
  const {minX,maxX,minZ,maxZ} = draft.bounds;
  const x = (minX + maxX) / 2, z = (minZ + maxZ) / 2, r = Math.min(maxX - minX,maxZ - minZ) * .08;
  addObject(type,{minX:snap(x-r),maxX:snap(x+r),minZ:snap(z-r),maxZ:snap(z+r),...(type === 'water' && {level:1})});
}

function resizeGrid(key, input) {
  const terrain = draft.terrain;
  const count = Math.max(2, Math.min(limits.terrainGrid, Math.round(input)));
  const {rows,columns,heights} = terrain;
  const newRows = key === 'rows' ? count : rows, newCols = key === 'columns' ? count : columns;
  terrain.heights = Array.from({length:newRows * newCols}, (_, i) => {
    const row = Math.round(Math.floor(i / newCols) / (newRows - 1) * (rows - 1));
    const col = Math.round((i % newCols) / (newCols - 1) * (columns - 1));
    return heights[row * columns + col];
  });
  terrain.rows = newRows;
  terrain.columns = newCols;
  terrainVersion++;
  renderInspector();
}

function nextTrafficId(list, prefix) {
  let n = 1;
  const ids = new Set((list ?? []).map(item => item.id));
  while (ids.has(prefix + n)) n++;
  return prefix + n;
}

function addTrafficRoute() {
  if (!draft.traffic) return;
  const used = new Set((draft.traffic.routes ?? []).map(route => route.road));
  const road = draft.roads.find(item => !used.has(item.id));
  if (!road) return report('没有可用的未绑定道路，请先添加道路。', true);
  change(() => {
    draft.traffic.routes.push({
      id: nextTrafficId(draft.traffic.routes, 'route-'),
      road: road.id,
      direction: 'both',
      vehicleKinds: ['bike', 'ebike'],
    });
    Object.assign(selection, { type: 'trafficRoutes', index: draft.traffic.routes.length - 1, sub: 0 });
  });
}

function addTrafficWork() {
  if (!draft.traffic) return;
  const twoWay = (draft.traffic.routes ?? []).find(route => route.direction === 'both');
  if (!twoWay) return report('施工点需要一条双向（both）交通路线。', true);
  change(() => {
    draft.traffic.works.push({
      id: nextTrafficId(draft.traffic.works, 'work-'),
      route: twoWay.id,
      fraction: 0.5,
      initialBarrierType: 'panel',
    });
    Object.assign(selection, { type: 'trafficWorks', index: draft.traffic.works.length - 1, sub: 0 });
  });
}

function renderMapFields(target) {
  fields(target,draft,[['name','地图名'],['station','旅行站'],['id','地图 ID'],['mapRevision','修订'],['assetVersion','资产版本'],['rotation','旋转 / rad']]);
  for (const [key,label,choices] of [
    ['music','地图配乐',{'跟随游戏':'','水坝暮色':'reservoir','第一束晨光':'firstlight','沿水慢行':'coastline','风从身后过':'slipstream'}],
    ['ambient','地图环境声',{'无附加环境声':'','水岸涟漪':'ripples'}],
  ]) {
    const selected = Object.keys(choices).find(name => choices[name] === (draft.audio?.[key] ?? ''));
    target.append(field(label,selected,value => {
      if (choices[value]) (draft.audio ??= {version:1})[key] = choices[value];
      else if (draft.audio) {
        delete draft.audio[key];
        if (!draft.audio.music && !draft.audio.ambient) delete draft.audio;
      }
    },Object.keys(choices)));
  }
  fields(target,draft.bounds,[['minX','最小 X'],['maxX','最大 X'],['minZ','最小 Z'],['maxZ','最大 Z']]);
  fields(target,draft.terrain,[['color','地表颜色']]);
  for (const [key,label] of [['rows','网格行'],['columns','网格列']]) {
    target.append(field(label,draft.terrain[key],value => resizeGrid(key,value)));
  }
  toolbar(target,button('添加道路',addRoad),button('添加赛线',addCourse),
    button('添加复位点',() => addObject('resetPoints', structuredClone(draft.spawn))),
    button('添加水域',() => addRegion('water')),button('添加落崖区',() => addRegion('cliffs')),
    button('添加闪送点',() => {
      if (!draft.courses.length) return report('请先创建赛线。',true);
      addObject('courierSites',{id:nextId('courierSites','delivery-'),name:'投递点',district:draft.name,courseId:draft.courses[0].id,gateIndex:1});
    }));
  target.append(element('h3', '交通与施工（候选 v3）'));
  if (!draft.traffic) {
    target.append(element('small', '未启用。保持 v1/v2 原格式与旧版兼容。'));
    toolbar(target, button('启用交通与施工 (v3)', () => change(() => {
      draft.schemaVersion = trafficMapPackageVersion;
      draft.traffic = { leftHand: false, routes: [], works: [] };
    }), { id: 'enable-traffic' }));
  } else {
    target.append(element('small', '候选格式 schemaVersion 3，当前已发行游戏暂不支持；实际车流、密度、种子与施工生成由游戏最终校验。'));
    target.append(field('左行交通', Boolean(draft.traffic.leftHand), value => { draft.traffic.leftHand = value; }));
    toolbar(target,
      button('添加交通路线', addTrafficRoute, { id: 'add-traffic-route' }),
      button('添加施工点', addTrafficWork, { id: 'add-traffic-work' }),
      button('关闭交通', () => change(() => {
        delete draft.traffic;
        Object.assign(selection, { type: 'map', index: 0, sub: 0 });
      }), { id: 'disable-traffic', class: 'danger' }));
  }
}

function renderRoad(target, road) {
  target.append(field('道路 ID',road.id,value => {
    for (const course of draft.courses) for (const section of course.sections) {
      if (section.road === road.id) section.road = value;
    }
    for (const route of draft.traffic?.routes ?? []) {
      if (route.road === road.id) route.road = value;
    }
    road.id = value;
  }));
  fields(target,road,[['halfWidth','半宽 / m'],['surface','路面',['paved','gravel']]]);
  const point = road.points[selection.sub];
  target.append(element('h3', '节点 ' + (selection.sub + 1) + ' / ' + road.points.length));
  fields(target,point,[[0,'X / m'],[1,'Z / m']]);
  toolbar(target,button('上一个',() => select('roads',selection.index,Math.max(0,selection.sub-1))),
    button('下一个',() => select('roads',selection.index,Math.min(road.points.length-1,selection.sub+1))),
    button('在图上添加节点',() => {
      setMode('select');
      placement = {type:'road-node'};
      report('点击图面，在当前节点后插入道路节点。');
    }),
    button('删除当前节点',() => change(() => {
      road.points.splice(selection.sub,1);
      selection.sub = Math.min(selection.sub, road.points.length - 1);
    }), road.points.length > 2 ? {} : { disabled:'' }));
}

function renderCourse(target, course) {
  target.append(field('赛线 ID',course.id,value => {
    for (const site of draft.courierSites ?? []) if (site.courseId === course.id) site.courseId = value;
    course.id = value;
  }));
  fields(target,course,[['name','名称'],['description','说明']]);
  target.append(field('使用桥面',Boolean(course.flyover),value => { course.flyover = value; }));
  target.append(element('h3','道路区间'));
  for (const [index,section] of course.sections.entries()) {
    const item = element('div');
    item.className = 'item';
    fields(item,section,[['road','道路',draft.roads.map(road => road.id)],['start','起点比例'],['end','终点比例']]);
    toolbar(item,button('删除区间',() => change(() => course.sections.splice(index,1)), course.sections.length > 1 ? {} : {disabled:''}));
    target.append(item);
  }
  toolbar(target,button('添加道路区间',() => change(() => course.sections.push({road:draft.roads[0].id,start:0,end:1})),
    draft.roads.length ? {} : {disabled:''}));
  target.append(element('h3','计时门'));
  for (const [index, gate] of course.gates.entries()) {
    const item = element('div');
    item.className = 'item';
    fields(item,gate,[['name','门名'],['at','里程比例'],['halfWidth','半宽 / m']]);
    if (index > 0 && index < course.gates.length - 1) {
      toolbar(item,button('删除计时门',() => change(() => {
        course.gates.splice(index,1);
        for (const site of draft.courierSites ?? []) if (site.courseId === course.id && site.gateIndex > index) site.gateIndex--;
      })));
    }
    target.append(item);
  }
  toolbar(target,button('在终点前加门',() => change(() => {
    const index = course.gates.length - 1;
    course.gates.splice(index,0,{at:(1+course.gates[index-1].at)/2,name:'检查点',halfWidth:3});
    for (const site of draft.courierSites ?? []) if (site.courseId === course.id && site.gateIndex >= index) site.gateIndex++;
  })));
}

function labeledSelect(labelText, value, options, update) {
  const wrap = element('label', labelText), input = element('select');
  wrap.className = 'field';
  for (const [optVal, optText] of options) input.add(new Option(optText, optVal));
  input.value = String(value ?? '');
  input.addEventListener('change', () => change(() => update(input.value), false));
  wrap.append(input);
  return wrap;
}

function renderTrafficRoute(target, route) {
  target.append(field('路线 ID', route.id, value => {
    for (const work of draft.traffic?.works ?? []) if (work.route === route.id) work.route = value;
    route.id = value;
  }));
  target.append(field('关联道路', route.road, value => { route.road = value; }, draft.roads.map(road => road.id)));
  target.append(labeledSelect('行驶方向', route.direction, mapTrafficDirections.map(d => [d, directionLabel[d]]), value => { route.direction = value; }));
  target.append(element('h3', '允许车型'));
  const group = element('div');
  group.className = 'check-group';
  for (const kind of mapTrafficVehicleKinds) {
    const label = element('label');
    const cb = element('input');
    cb.type = 'checkbox';
    cb.dataset.vehicleKind = kind;
    cb.checked = route.vehicleKinds.includes(kind);
    cb.addEventListener('change', () => change(() => {
      const nextKinds = new Set(route.vehicleKinds);
      if (cb.checked) nextKinds.add(kind);
      else nextKinds.delete(kind);
      route.vehicleKinds = mapTrafficVehicleKinds.filter(k => nextKinds.has(k));
    }, false));
    label.append(cb, element('span', vehicleKindLabel[kind] ?? kind));
    group.append(label);
  }
  target.append(group);
  target.append(element('small', '仅引用稳定车型 ID；物理参数与实际生成由游戏决定。'));
  toolbar(target, button('删除交通路线', () => change(() => {
    draft.traffic.works = (draft.traffic.works ?? []).filter(work => work.route !== route.id);
    draft.traffic.routes.splice(selection.index, 1);
    Object.assign(selection, { type: 'map', index: 0, sub: 0 });
  }), { class: 'danger' }));
}

function renderTrafficWork(target, work) {
  target.append(field('施工点 ID', work.id, value => { work.id = value; }));
  const routeIds = (draft.traffic?.routes ?? []).map(route => route.id);
  target.append(field('所属路线', work.route, value => { work.route = value; }, routeIds));
  target.append(field('沿路比例', work.fraction, value => { work.fraction = value; }));
  const liveWork = preview?.authoring.traffic?.works?.[selection.index];
  if (liveWork && liveWork.id === work.id) {
    const lane = preview.authoring.lanes[liveWork.laneIndex];
    target.append(element('small', `按弧长定位：${liveWork.at.toFixed(1)} / ${lane.path.length.toFixed(1)} m（可直接在图上拖动施工点）`));
  }
  target.append(labeledSelect('首轮围挡预设', work.initialBarrierType, mapTrafficBarrierTypes.map(t => [t, barrierTypeLabel[t]]),
    value => { work.initialBarrierType = value; }));
  target.append(element('small', '仅声明首轮围挡意图；实际轮换、锥桶间距与物理碰撞均由游戏控制。'));
  toolbar(target,
    button('在图上沿路定位', () => {
      setMode('select');
      placement = { type: 'trafficWork' };
      report('点击关联道路沿弧长定位施工点。');
    }),
    button('删除施工点', () => change(() => {
      draft.traffic.works.splice(selection.index, 1);
      Object.assign(selection, { type: 'map', index: 0, sub: 0 });
    }), { class: 'danger' }));
}

function renderInspector() {
  const {type,index} = selection, item = selected();
  byId('inspector-title').textContent = typeLabel[type];
  const content = element('div');
  content.className = 'fields';
  inspector.replaceChildren(content);
  if (type === 'map') return renderMapFields(content);
  if (type === 'terrain') {
    content.append(field('高程 / m',draft.terrain.heights[index],value => {
      draft.terrain.heights[index] = value;
      terrainVersion++;
    }));
    return;
  }
  if (!item) return;
  if (type === 'roads') renderRoad(content,item);
  if (type === 'courses') renderCourse(content,item);
  if (type === 'trafficRoutes') renderTrafficRoute(content,item);
  if (type === 'trafficWorks') renderTrafficWork(content,item);
  if (type === 'assets') {
    const asset = catalog.assets[item.id];
    content.append(button('查看三维模型',()=>{
      check();
      if(!checked || !preview) return;
      showAssetPreview(inspectPlacement(preview,index,checked.assets[index]),preview.provider.rideElevation);
    },{id:'inspect-asset'}));
    content.append(element('p',asset?.name ?? item.id),element('small',asset?.collision ?? '此目录未包含该资产。'));
    for (const [key, rule] of Object.entries(asset?.parameters ?? {})) {
      content.append(field(key + (rule.unit ? ' / ' + rule.unit : ''),item[key] ?? rule.default,
        value => { item[key] = value; }, rule.values?.some(value => typeof value === 'boolean') ? null : rule.values));
    }
  }
  if (type === 'spawn' || type === 'resetPoints') {
    fields(content,item,[['heading','朝向 / rad']]);
    fields(content,item.point,[[0,'X / m'],[1,'Z / m']]);
    toolbar(content,button('在图上定位',() => {
      setMode('select');
      placement = { type };
      report('点击地图选择位置。');
    }));
  }
  if (type === 'water' || type === 'cliffs') {
    fields(content,item,[['minX','最小 X'],['maxX','最大 X'],['minZ','最小 Z'],['maxZ','最大 Z']]);
    if (type === 'water') fields(content,item,[['level','水面高程 / m']]);
  }
  if (type === 'courierSites') {
    fields(content,item,[['id','地标 ID'],['name','地标名'],['district','分区'],['courseId','赛线',draft.courses.map(course => course.id)],['gateIndex','门序号（从 0 开始）']]);
  }
  if (groups.includes(type)) {
    toolbar(content,button('删除' + typeLabel[type],() => change(() => {
      if (type === 'roads' && draft.traffic) {
        const roadId = draft.roads[index].id;
        const removedRoutes = new Set(draft.traffic.routes.filter(route => route.road === roadId).map(route => route.id));
        draft.traffic.routes = draft.traffic.routes.filter(route => route.road !== roadId);
        draft.traffic.works = draft.traffic.works.filter(work => !removedRoutes.has(work.route));
      }
      draft[type].splice(index,1);
      Object.assign(selection,{type:'map',index:0,sub:0});
    }),{class:'danger'}));
  }
}

function dimensions() {
  const ratio = Math.min(window.devicePixelRatio || 1, 2);
  view.width = viewport.clientWidth;
  view.height = viewport.clientHeight;
  canvas.width = view.width * ratio;
  canvas.height = view.height * ratio;
  ctx.setTransform(ratio,0,0,ratio,0,0);
}

function fit() {
  dimensions();
  const {minX,maxX,minZ,maxZ} = draft.bounds;
  view.x = (minX + maxX) / 2;
  view.z = (minZ + maxZ) / 2;
  view.scale = Math.max(.01,Math.min((view.width - 44) / Math.max(1,maxX - minX),
    (view.height - 44) / Math.max(1,maxZ - minZ)));
  paint();
}

const screen = ([x,z]) => [(x-view.x)*view.scale+view.width/2,(z-view.z)*view.scale+view.height/2];
const world = ([x,y]) => [(x-view.width/2)/view.scale+view.x,(y-view.height/2)/view.scale+view.z];
const eventScreen = event => {
  const rect = canvas.getBoundingClientRect();
  return [event.clientX-rect.left,event.clientY-rect.top];
};

function line(points, stroke, width, fill) {
  if (!points.length) return;
  ctx.beginPath();
  ctx.moveTo(...screen(points[0]));
  for (const point of points.slice(1)) ctx.lineTo(...screen(point));
  if (fill) {
    ctx.closePath();
    ctx.fillStyle = fill;
    ctx.fill();
  }
  if (width) {
    ctx.strokeStyle = stroke;
    ctx.lineWidth = width;
    ctx.stroke();
  }
}

function marker(point, color, radius, label = '') {
  const [x,y] = screen(point);
  ctx.beginPath();
  ctx.arc(x,y,radius,0,Math.PI*2);
  ctx.fillStyle = color;
  ctx.fill();
  if (!label) return;
  ctx.font = '12px system-ui';
  ctx.fillStyle = '#eef5e7';
  ctx.fillText(label,x+radius+3,y-4);
}

function gridNodes() {
  const { bounds, terrain } = draft;
  return terrain.heights.map((height,index) => [
    bounds.minX + index % terrain.columns * (bounds.maxX - bounds.minX) / (terrain.columns - 1),
    bounds.minZ + Math.floor(index / terrain.columns) * (bounds.maxZ - bounds.minZ) / (terrain.rows - 1),
  ]);
}

function region(box, fill, stroke) {
  line([[box.minX,box.minZ],[box.minX,box.maxZ],[box.maxX,box.maxZ],[box.maxX,box.minZ]],stroke,1,fill);
}

function ensureTerrainHeatmap(rows, columns, heights) {
  const cols = Math.max(1, columns - 1), rws = Math.max(1, rows - 1);
  if (!terrainCanvas) {
    terrainCanvas = document.createElement('canvas');
    terrainCtx = terrainCanvas.getContext('2d');
  }
  if (cachedTerrainVersion === terrainVersion && terrainCanvas.width === cols && terrainCanvas.height === rws) {
    return terrainCanvas;
  }
  terrainCanvas.width = cols;
  terrainCanvas.height = rws;
  let min = Infinity, max = -Infinity;
  for (let k = 0; k < heights.length; k++) {
    const h = heights[k];
    if (h < min) min = h;
    if (h > max) max = h;
  }
  const spread = Math.max(1, max - min);
  const image = terrainCtx.createImageData(cols, rws);
  const data = image.data;
  for (let row = 0; row < rws; row++) {
    for (let col = 0; col < cols; col++) {
      const i = row * columns + col, j = i + columns;
      const opacity = Math.min(.45, (heights[i] + heights[i + 1] + heights[j] + heights[j + 1] - 4 * min) / spread * .13);
      const p = (row * cols + col) * 4;
      data[p] = 19;
      data[p + 1] = 51;
      data[p + 2] = 33;
      data[p + 3] = Math.round(opacity * 255);
    }
  }
  terrainCtx.putImageData(image, 0, 0);
  cachedTerrainVersion = terrainVersion;
  return terrainCanvas;
}

function paint() {
  ctx.clearRect(0,0,view.width,view.height);
  ctx.lineJoin = 'round';
  const bg = /^#[0-9a-f]{6}$/i.test(draft.terrain.color) ? draft.terrain.color : '#8d9b75';
  region(draft.bounds,bg,'#e0ecce');
  const {rows,columns,heights} = draft.terrain;
  const {minX,maxX,minZ,maxZ} = draft.bounds;
  const tl = screen([minX,minZ]), br = screen([maxX,maxZ]);
  const prevSmoothing = ctx.imageSmoothingEnabled;
  ctx.imageSmoothingEnabled = false;
  ctx.drawImage(ensureTerrainHeatmap(rows,columns,heights),tl[0],tl[1],br[0]-tl[0],br[1]-tl[1]);
  ctx.imageSmoothingEnabled = prevSmoothing;
  const cellPx = Math.min((br[0]-tl[0])/Math.max(1,columns-1),(br[1]-tl[1])/Math.max(1,rows-1));
  const showTerrainHandles = mode === 'terrain' && (rows * columns <= 1600 || cellPx >= 14);
  if (showTerrainHandles) {
    ctx.beginPath();
    for (let row = 0; row < rows; row++) {
      const z = minZ + row * (maxZ - minZ) / Math.max(1, rows - 1);
      const p0 = screen([minX, z]), p1 = screen([maxX, z]);
      ctx.moveTo(p0[0], p0[1]); ctx.lineTo(p1[0], p1[1]);
    }
    for (let col = 0; col < columns; col++) {
      const x = minX + col * (maxX - minX) / Math.max(1, columns - 1);
      const p0 = screen([x, minZ]), p1 = screen([x, maxZ]);
      ctx.moveTo(p0[0], p0[1]); ctx.lineTo(p1[0], p1[1]);
    }
    ctx.strokeStyle = '#dae8c956';
    ctx.lineWidth = 1;
    ctx.stroke();
  }
  for (const water of draft.water ?? []) region(water,'#236d85ac','#9adce8');
  for (const cliff of draft.cliffs ?? []) region(cliff,'#7d412aad','#f2b99c');
  ctx.lineCap = 'round';
  draft.roads.forEach((road,i) => {
    const exact = preview?.authoring.lanes[i]?.path.rows.map(({p:[x,,z]}) => [x,z]);
    const highlighted = selection.type === 'roads' && selection.index === i;
    line(exact ?? road.points,road.surface==='gravel'?'#7c6750':'#303b43',Math.max(2,road.halfWidth*2*view.scale));
    line(exact ?? road.points,highlighted?'#ecffa8':'#ffffff67',1.5);
    if (mode === 'select') road.points.forEach((point,j) =>
      marker(point,highlighted?'#edffa5':'#dde8df',highlighted && selection.sub===j?6:4));
  });
  for (const bridge of preview?.authoring.bridges ?? []) {
    const project = ([x,,z]) => [x,z];
    const {half,w,run,point} = bridge;
    for (const u of [-half,half]) line([project(point(u,0,0)),project(point(u,0,run))],'#acdafa',Math.max(2,w*2*view.scale));
    line([project(point(-half,0,0)),project(point(half,0,0))],'#acdafa',Math.max(2,w*2*view.scale));
  }
  for (const footprint of preview?.authoring.footprints ?? []) {
    line(footprintCorners(footprint).map(([x,,z]) => [x,z]),'#ffcdaf',1,'#963d2aaa');
  }
  draft.assets.forEach((asset,i) => {
    const active = selection.type==='assets' && selection.index===i;
    const point = [asset.x,asset.z], length = 8/view.scale, yaw = asset.yaw ?? 0;
    line([point,[asset.x+Math.cos(yaw)*length,asset.z-Math.sin(yaw)*length]],'#ffe2b0',2);
    marker(point,active?'#e9ff89':'#ffe2b0',active?6:4,active?asset.id:'');
  });
  [draft.spawn,...draft.resetPoints].forEach((item,i) => {
    marker(item.point,i?'#c6e1ff':'#aef6ab',5,i?'复位 '+i:'出生');
    line([item.point,[item.point[0]+Math.cos(item.heading)*10/view.scale,item.point[1]+Math.sin(item.heading)*10/view.scale]],'#e5f7c9',2);
  });
  if (selection.type==='courses') {
    const course = preview?.events[selection.index];
    if (course) {
      line(course.path.rows.map(({p:[x,,z]}) => [x,z]),'#f5db73',2);
      for (const gate of course.gates) {
        const [x,,z] = gate.p, [sx,,sz] = gate.side;
        line([[x-sx*gate.half,z-sz*gate.half],[x+sx*gate.half,z+sz*gate.half]],'#ffe994',3);
        marker([x,z],'#ffe994',3,gate.name);
      }
    }
  }
  const trafficPreview = preview?.authoring.traffic;
  if (trafficPreview) {
    trafficPreview.routes.forEach((route, i) => {
      const active = selection.type === 'trafficRoutes' && selection.index === i;
      const lane = preview.authoring.lanes[route.laneIndex];
      if (active && lane) {
        line(lane.path.rows.map(({ p: [x, , z] }) => [x, z]), '#7cf5d0', 3);
      }
      for (const arrow of route.arrows) {
        const [ax, az] = arrow.point, [fx, fz] = arrow.forward;
        const sx = -fz, sz = fx;
        const len = Math.max(2.2, Math.min(5, 10 / view.scale));
        const wing = len * 0.48;
        const color = active ? '#88ffdd' : '#a8e6cfcc';
        line([
          [ax - fx * wing + sx * wing, az - fz * wing + sz * wing],
          [ax + fx * len * 0.65, az + fz * len * 0.65],
          [ax - fx * wing - sx * wing, az - fz * wing - sz * wing],
        ], color, active ? 2.5 : 1.75);
      }
    });
    trafficPreview.works.forEach((work, i) => {
      const active = selection.type === 'trafficWorks' && selection.index === i;
      for (const cone of work.cones) {
        marker([cone.point[0], cone.point[2]], '#ff9933', active ? 4 : 3);
      }
      const { point: [bx, , bz], forward: [fx, , fz], initialBarrierType } = work.barrier;
      const sx = -fz, sz = fx;
      const hw = 0.76, hd = 0.24;
      const corners = [
        [bx - sx * hw - fx * hd, bz - sz * hw - fz * hd],
        [bx + sx * hw - fx * hd, bz + sz * hw - fz * hd],
        [bx + sx * hw + fx * hd, bz + sz * hw + fz * hd],
        [bx - sx * hw + fx * hd, bz - sz * hw + fz * hd],
      ];
      line(corners, active ? '#ffffff' : '#222222', active ? 2 : 1,
        initialBarrierType === 'ballast' ? '#f5c23b' : '#f25749');
      marker([work.anchor[0], work.anchor[2]], active ? '#ffffff' : '#ffd27f', active ? 6 : 4,
        active ? `${work.id} (${initialBarrierType})` : work.id);
    });
  }
  for (const site of draft.courierSites ?? []) {
    const gate = preview?.events.find(course => course.id === site.courseId)?.gates[site.gateIndex];
    if (gate) marker([gate.p[0],gate.p[2]],'#f2a9eb',5,site.name);
  }
  if (showTerrainHandles) {
    const nodes = gridNodes();
    nodes.forEach((point,i) => {
      const [sx,sy] = screen(point);
      if (sx < -16 || sx > view.width + 16 || sy < -16 || sy > view.height + 16) return;
      const active = selection.type==='terrain' && selection.index===i;
      marker(point,active?'#efefa2':'#315d42',active?6:3,active?heights[i].toFixed(1)+' m':'');
    });
  } else if (mode==='terrain' && selection.type==='terrain') {
    const i = selection.index, point = gridNodes()[i];
    if (point) marker(point,'#efefa2',6,heights[i].toFixed(1)+' m');
  }
}

function placeAsset(id, point) {
  if (!Object.hasOwn(catalog.assets,id)) return;
  const asset = catalog.assets[id];
  const spec = initialPlacement(id, asset, point);
  change(() => {
    draft.assetVersion = Math.max(draft.assetVersion,asset.since);
    draft.assets.push(spec);
    Object.assign(selection,{type:'assets',index:draft.assets.length-1,sub:0});
  });
}

function projectWorkFraction(work, worldPoint) {
  const route = draft.traffic?.routes?.find(item => item.id === work?.route);
  const roadIndex = route ? draft.roads.findIndex(item => item.id === route.road) : -1;
  const path = roadIndex >= 0 ? preview?.authoring.lanes?.[roadIndex]?.path : null;
  if (!path || path.length <= 0) return null;
  const d = pointDistance(path, worldPoint);
  const frac = Math.min(0.99, Math.max(0.01, d / path.length));
  return Math.round(frac * 10000) / 10000;
}

function place(point) {
  const pending = placement;
  placement = null;
  if (pending.type==='assets') return placeAsset(pending.id,point);
  if (pending.type==='road-node') {
    change(() => { selected().points.splice(++selection.sub,0,point); });
  } else if (pending.type==='trafficWork') {
    const work = selected();
    const frac = projectWorkFraction(work, point);
    if (frac === null) return report('请先关联有效的交通路线与道路。', true);
    change(() => { work.fraction = frac; });
  } else {
    change(() => { selected().point = point; });
  }
}

function nearestHandle(screenPoint) {
  let result = null, distance = 12;
  const probe = (point,type,index,sub=0) => {
    const mapped = screen(point);
    const gap = Math.hypot(mapped[0]-screenPoint[0],mapped[1]-screenPoint[1]);
    if (gap<distance) {
      distance = gap;
      result = {type,index,sub};
    }
  };
  if (mode==='terrain') {
    gridNodes().forEach((point,index) => probe(point,'terrain',index));
  } else {
    (preview?.authoring.traffic?.works ?? []).forEach((work,index) => probe([work.anchor[0],work.anchor[2]],'trafficWorks',index));
    draft.assets.forEach(({x,z},index) => probe([x,z],'assets',index));
    draft.roads.forEach((road,index) => road.points.forEach((point,sub) => probe(point,'roads',index,sub)));
    probe(draft.spawn.point,'spawn',0);
    draft.resetPoints.forEach((item,index) => probe(item.point,'resetPoints',index));
    for (const type of ['water','cliffs']) {
      (draft[type] ?? []).forEach((item,index) => {
        probe([item.minX,item.minZ],type,index,0);
        probe([item.maxX,item.maxZ],type,index,1);
      });
    }
  }
  return result;
}

canvas.addEventListener('pointerdown', event => {
  if (event.button!==0 && event.button!==1) return;
  event.preventDefault();
  const at = eventScreen(event);
  if (placement && event.button===0) return place(world(at).map(snap));
  if (mode==='pan' || event.button===1) {
    drag = {type:'pan',at,origin:[view.x,view.z]};
  } else {
    const hit = nearestHandle(at);
    if (!hit) return select('map');
    select(hit.type,hit.index,hit.sub);
    drag = {...hit,at,changed:false,height:draft.terrain.heights[hit.index]};
  }
  canvas.setPointerCapture(event.pointerId);
});

canvas.addEventListener('pointermove', event => {
  const at = eventScreen(event), point = world(at).map(snap);
  byId('coordinates').textContent = 'X '+point[0].toFixed(1)+' m  ·  Z '+point[1].toFixed(1)+' m';
  if (!drag) return;
  if (drag.type==='pan') {
    view.x = drag.origin[0] - (at[0]-drag.at[0])/view.scale;
    view.z = drag.origin[1] - (at[1]-drag.at[1])/view.scale;
    return paint();
  }
  if (!drag.changed) {
    if (Math.hypot(at[0]-drag.at[0],at[1]-drag.at[1])<2) return;
    remember();
    drag.changed = true;
  }
  const item = selected();
  switch (drag.type) {
    case 'assets': [item.x,item.z] = point; break;
    case 'roads': item.points[drag.sub] = point; break;
    case 'spawn':
    case 'resetPoints': item.point = point; break;
    case 'trafficWorks': {
      const frac = projectWorkFraction(item, world(at));
      if (frac !== null) item.fraction = frac;
      break;
    }
    case 'terrain': draft.terrain.heights[drag.index] = snap(drag.height + (drag.at[1]-at[1])*.1); terrainVersion++; break;
    case 'cliffs':
    case 'water':
      if (drag.sub===0) [item.minX,item.minZ] = point;
      else [item.maxX,item.maxZ] = point;
      break;
  }
  scheduleCheck();
});

function finishDrag() {
  if (drag?.changed) {
    renderInspector();
    check();
  }
  drag = null;
}

canvas.addEventListener('pointerup',finishDrag);
canvas.addEventListener('pointercancel',finishDrag);
canvas.addEventListener('wheel',event => {
  event.preventDefault();
  const at = eventScreen(event), before = world(at);
  view.scale = Math.min(70,Math.max(.01,view.scale * Math.exp(-event.deltaY*.0014)));
  const after = world(at);
  view.x += before[0]-after[0];
  view.z += before[1]-after[1];
  paint();
},{passive:false});

for (const item of modes) item.addEventListener('click',() => { setMode(item.dataset.mode); paint(); });
byId('fit').addEventListener('click',fit);
byId('undo').addEventListener('click',() => restore(previous,next));
byId('redo').addEventListener('click',() => restore(next,previous));
function applyCandidate(text, source) {
  const result = evaluateMapCandidate(text);
  const rejectHost = message => source.connect?.({
    changed() { return false; },
    read() { throw new Error(message); },
  });
  if (result.status === 'ok') {
    if (source.kind === 'local-map') {
      replaceDraft(result.pack, { recordHistory: false, prechecked: result });
    } else if (source.kind === 'host') {
      const original = JSON.stringify(result.pack);
      for (const id of ['new-map','open-map','open-catalog']) byId(id).hidden = true;
      document.querySelector('.top h1').textContent = result.pack.name;
      replaceDraft(result.pack, { recordHistory: false, prechecked: result });
      source.connect({
        changed() {
          document.activeElement?.blur();
          return JSON.stringify(draft) !== original;
        },
        read() {
          document.activeElement?.blur();
          check();
          if (!checked) throw new Error(byId('validation').textContent);
          return JSON.stringify(checked);
        },
      });
    } else {
      replaceDraft(result.pack, { recordHistory: hasEditableDraft, prechecked: result });
    }
    return { accepted: true, result };
  }
  if (result.status === 'invalid-scene') {
    if (source.kind === 'host') {
      rejectHost(result.error.message);
      if (hasEditableDraft) {
        reportRejection(result.error.message);
      } else {
        blockedMessage = result.error.message;
        checked = null;
        preview = null;
        byId('export-map').disabled = true;
        report(blockedMessage, true);
        paint();
      }
      return { accepted: false, result };
    }
    if (source.kind === 'local-map') {
      hasEditableDraft = false;
      blockedMessage = '内嵌地图场景校验失败：' + result.error.message + '。点击「进入修复」可载入修改，或点击「新建」/「打开地图」。';
      checked = null;
      preview = null;
      byId('export-map').disabled = true;
      showPendingRepair({ pack: result.pack, error: result.error, name: result.pack.name, fromInitial: true });
      report(blockedMessage, true);
      paint();
      return { accepted: false, result };
    }
    syncDraftStateSilent();
    showPendingRepair({ pack: result.pack, error: result.error, name: source.name || result.pack.name, fromInitial: !hasEditableDraft });
    report(`无法直接加载「${source.name || result.pack.name}」（场景校验失败：${result.error.message}）。当前草稿未改动；如需修复请点击「进入修复」。`, true);
    paint();
    return { accepted: false, result };
  }
  clearPendingRepair();
  if (source.kind === 'host') {
    rejectHost(result.error.message);
    if (hasEditableDraft) {
      reportRejection(result.error.message);
    } else {
      blockedMessage = result.error.message;
      checked = null;
      preview = null;
      byId('export-map').disabled = true;
      report(blockedMessage, true);
      paint();
    }
    return { accepted: false, result };
  }
  if (source.kind === 'local-map') {
    hasEditableDraft = false;
    blockedMessage = result.error.message;
    checked = null;
    preview = null;
    byId('export-map').disabled = true;
    report(blockedMessage, true);
    paint();
    return { accepted: false, result };
  }
  reportRejection(result.error.message);
  return { accepted: false, result };
}

byId('repair-accept').addEventListener('click', () => {
  if (!pendingRepair) return;
  ++openRequestId;
  const candidate = pendingRepair;
  clearPendingRepair();
  replaceDraft(candidate.pack, { recordHistory: !candidate.fromInitial && hasEditableDraft });
});
byId('repair-dismiss').addEventListener('click', () => {
  clearPendingRepair();
  check();
});

const localMap = document.getElementById('local-map');

byId('new-map').addEventListener('click', () => {
  ++openRequestId;
  replaceDraft(starter(), { recordHistory: hasEditableDraft });
});
byId('open-map').addEventListener('click',() => byId('map-file').click());
byId('open-catalog').addEventListener('click',() => byId('catalog-file').click());

async function readMap(file, kind = 'file') {
  const requestId = ++openRequestId;
  try {
    if (file.size>limits.bytes + 3) {
      clearPendingRepair();
      reportRejection('地图文件超出 '+limits.bytes+' 字节。');
      return;
    }
    const text = await file.text();
    if (requestId !== openRequestId) return;
    applyCandidate(text, { kind, name: file.name || '地图文件' });
  } catch (error) {
    if (requestId !== openRequestId) return;
    clearPendingRepair();
    reportRejection(error.message);
  }
}

byId('map-file').addEventListener('change',event => {
  const file = event.target.files[0];
  if (file) void readMap(file, 'file');
  event.target.value = '';
});

byId('catalog-file').addEventListener('change',async event => {
  const file = event.target.files[0];
  event.target.value = '';
  if (!file) return;
  try {
    if (file.size>limits.bytes) throw new Error('资产目录文件过大。');
    const data = JSON.parse(await file.text());
    const builtIn = JSON.parse(byId('asset-catalog').textContent);
    const keys = Object.keys(data.assets ?? {});
    if (!Number.isInteger(data.version) || data.version<1 || data.version>builtIn.version || !keys.length ||
        keys.some(id => !Object.hasOwn(builtIn.assets,id) || !data.assets[id]?.parameters ||
          data.assets[id].since !== builtIn.assets[id].since || data.assets[id].since>data.version)) {
      throw new Error('请选择同一作者套件或兼容旧版的 ASSETS.json。');
    }
    catalog = data;
    renderAssets();
    renderInspector();
    check();
  } catch (error) { reportRejection(error.message); }
});

canvas.addEventListener('dragover',event => { event.preventDefault(); });
canvas.addEventListener('drop',event => {
  event.preventDefault();
  const id = event.dataTransfer.getData('application/x-forzero-asset');
  if (id) return placeAsset(id,world(eventScreen(event)).map(snap));
  const file = event.dataTransfer.files[0];
  if (file) void readMap(file, 'drop');
});

byId('export-map').addEventListener('click',() => {
  check();
  if (!checked) return;
  const pretty = JSON.stringify(checked,null,2)+'\n';
  const output = new TextEncoder().encode(pretty).length<=limits.bytes ? pretty : JSON.stringify(checked);
  const url = URL.createObjectURL(new Blob([output],{type:'application/json'}));
  const link = element('a');
  link.href = url;
  link.download = checked.id+'-'+checked.mapRevision+'.json';
  link.click();
  setTimeout(() => URL.revokeObjectURL(url),1000);
});

// The host supplies data after the standalone page has loaded. Never interpolate a map into HTML.
document.addEventListener('forzero-edit-map', ({ detail }) => {
  ++openRequestId;
  applyCandidate(detail.text, { kind: 'host', name: '宿主地图', connect: detail.connect });
}, { once:true });

new ResizeObserver(() => { dimensions(); paint(); }).observe(viewport);
renderAssets();
setMode('select');
if (localMap) {
  applyCandidate(localMap.textContent, { kind: 'local-map', name: '内嵌地图' });
  if (!hasEditableDraft) {
    select('map');
    fit();
  }
} else {
  hasEditableDraft = true;
  select('map');
  fit();
  check();
}
}

if (typeof document !== 'undefined') initEditor();
