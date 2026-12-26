import { readFileSync, readdirSync } from 'node:fs';
import { resolve } from 'node:path';
import * as emitters from '../../src/world/assets/index.js';
import { mapAssetDefinitions } from '../../src/data/map-authoring.js';
import { Shape } from '../../src/core/shape.js';

const root = resolve(import.meta.dirname,'../..');
const read = path => readFileSync(resolve(root,path),'utf8');
const location = (file,source,index) => file + ':' + source.slice(0,index).split('\n').length;

// Search synonyms only. Public IDs, capabilities, versions and inputs come from the actual modules.
const aliases = [
  [/ellipseSections|loftRings/,'截面 轮廓 椭圆 放样 路径 曲面 接环 loft sweep profile'], [/appendModel/,'缓存 合并 追加 网格 变换 mesh transform'],
  [/localFrame|localModel/,'局部 坐标 旋转 缩放 碰撞 地形 接地 transform footprint'], [/faceNormal/,'法线 三角面 normal'],
  [/ParkBench|CourtyardBench|Seating/,'长椅 座椅 凳子 休息 seat'], [/Crane/,'门机 起重机 吊车 gantry'], [/LockGate/,'船闸 水闸'],
  [/TransferPlant/,'输送带 仓组 工业'], [/Sawtooth/,'厂房 工业'], [/RockBench|Cliff|Quarry/,'石料 岩壁 矿场 rock'],
  [/Carp/,'双鲤 鲤鱼 雕塑 地标 变截面 曲面 鱼 sculpture fish'], [/Pagoda/,'塔楼 双塔 地标'],
  [/Gate|Portal|Entrance|TrailArch/,'入口 门架 校门 通行 牌坊 entrance'], [/Pavilion/,'亭子 观景亭 凉亭'],
  [/MasonryArch|Parapet/,'水坝 石拱 石栏 拱圈 拱墙 dam'], [/Tower|Chimney/,'水塔 烟囱 水务'],
  [/Rail|Barrier|Median|Hedge/,'栅栏 栏杆 护栏 围挡 隔离带 fence'], [/Bridge|Footbridge|Jetty/,'桥 天桥 坡道 码头'],
  [/Palm|Tree|Grove|Deciduous|Pine/,'树 林木 树林 植被 tree'], [/Palm/,'棕榈'], [/Bed|Garden|Planter|Reed|Sedge|Woodland/,'庭园 花坛 花池 植被 芦苇 莎草 蕨丛'],
  [/Lamp|Lantern/,'照明 路灯 灯笼 light'], [/Sign|Chevron|Post|Hatching/,'标牌 导向 路标 标线'],
  [/Vehicle/,'车辆 车流 巴士 汽车 car'], [/WaterBasin/,'水面 湖岸 湖泊'], [/Hill/,'山脊 远山'],
  [/Frontage|Sash|Fanlight|Bay|Gable|Shaded|Teaching|Wall|House|Building|Infill/,'建筑 窗户 楼房 立面 墙面 建模 facade'],
  [/Whut(Canteen|Service|Dorm)Frontage|WhutZhiyuanGrounds/,'武理 智园 智苑 食堂 服务站 宿舍 智园二舍 沿街 铺装 whut zhiyuan canteen service dorm grounds'],
  [/box/i,'方盒 长方体 倒角'], [/tube|torus/,'直管 圆环 圆柱 梁'], [/ellipsoid/,'球体 椭球'],
  [/quad|triangle|vertex/,'顶点 法线 三角形 四边形 面片'], [/placement|transform|multiply/,'旋转 坐标 矩阵 变换'],
  [/ribbon|courseFrame/,'沿路 路径 带状 曲线'], [/facadeOf|lotPoint/,'立面 地块'],
];

const publicByEmitter = new Map(Object.entries(mapAssetDefinitions).map(([id,def])=>[def.emitter,{id,...def}]));
const sources = new Map();
const load = file => {
  if (!sources.has(file)) sources.set(file,read(file));
  return sources.get(file);
};

function entry(symbol,file,pattern,kind) {
  const source=load(file), found=pattern.exec(source);
  if (!found) throw Error('Missing declaration for '+symbol+' in '+file);
  const start=found.index, before=source.slice(0,start).trimEnd();
  const doc=before.endsWith('*/') ? before.slice(before.lastIndexOf('/**')+3,-2).replace(/\s*\n\s*\* ?/g,' ').trim() : '';
  const def=publicByEmitter.get(symbol);
  const words=aliases.filter(([re])=>re.test(symbol)).map(([,words])=>words).join(' ');
  const signature=found[0].trim().replace(/\s+/g,' ');
  return {kind:def?'public':kind,id:def?.id??symbol,symbol,source:location(file,source,start),
    keywords:words,signature,doc,definition:def};
}

export function assetIndex() {
  const rows=[];
  const manifest=read('src/world/assets/index.js');
  for(const [,symbols,name] of manifest.matchAll(/export\s*\{([^}]+)\}\s*from\s*'\.\/([^']+)'/g)) {
    for (const symbol of symbols.split(',').map(s=>s.trim()).filter(Boolean)) {
      if(typeof emitters[symbol]!=='function') continue;
      rows.push(entry(symbol,'src/world/assets/'+name,new RegExp('export function '+symbol+'\\([\\s\\S]*?\\)\\s*(?=\\{)'),
        symbol.startsWith('emit')?'internal':'helper'));
    }
  }
  for (const method of Object.getOwnPropertyNames(Shape.prototype).filter(n=>!['constructor','clearGeometry'].includes(n))) {
    rows.push(entry('Shape.'+method,'src/core/shape.js',new RegExp('^  '+method+'\\(.*\\)','m'),'helper'));
  }
  for(const [path,names] of [['core/math',['placement','transform','multiply']],['world/geometry',['ribbon','courseFrame','facadeOf','lotPoint']]]) {
    for(const name of names) rows.push(entry(name,'src/'+path+'.js',new RegExp('export function '+name+'\\(.*\\)'),'helper'));
  }
  return rows;
}

export function search(rows,query) {
  const terms=query.toLowerCase().split(/\s+/).filter(Boolean);
  return rows.filter(row=>{
    const text=[row.kind,row.id,row.symbol,row.source,row.keywords,row.signature,row.doc,JSON.stringify(row.definition??{})].join(' ').toLowerCase();
    return terms.every(term=>['public','internal','helper'].includes(term)?row.kind===term:text.includes(term));
  });
}

export function references(symbol) {
  const refs={calls:[],tests:[]};
  const name=symbol.replace('Shape.','');
  const re=new RegExp('\\b'+name+'\\s*\\(');
  for (const dir of ['src/world','scripts']) {
    const targets=dir==='scripts'?refs.tests:refs.calls;
    for (const file of readdirSync(resolve(root,dir),{recursive:true}).sort()) {
      const path=dir+'/'+file.replaceAll('\\','/');
      if (!(dir==='scripts'? /\/verify-[^/]+\.mjs$/:/\.js$/).test(path)) continue;
      const lines=load(path).split('\n');
      const i=lines.findIndex(line=>re.test(line)&&!line.includes('function '+name));
      if(i>=0) targets.push(path+':'+(i+1));
    }
  }
  return refs;
}
