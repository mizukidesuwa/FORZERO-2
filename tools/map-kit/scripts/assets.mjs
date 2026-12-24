import { readFileSync } from 'node:fs';
import { assetIndex, references, search } from './lib/asset-index.mjs';
import { probeStructure } from './lib/asset-probes.mjs';
import { helperExample, internalSample, recipes } from './lib/asset-examples.mjs';
import { exampleMap, inspectMap } from '../src/ui/asset-inspection.js';
import { mapAssetDefinitions, mapAuthoringLimits } from '../src/data/map-authoring.js';
import { starter } from '../src/data/asset-examples.js';

const usage = [
  'node scripts/assets.mjs search [关键词 ...] [--json]',
  'node scripts/assets.mjs preview <id|symbol> [--json]',
  'node scripts/assets.mjs describe <id|symbol> [--json]',
  'node scripts/assets.mjs example <id|symbol> [--map] [--json]',
  'node scripts/assets.mjs check <id|symbol|all|file.json|-> [--json]',
].join('\n');
const args=process.argv.slice(2);
const json=args.includes('--json');
const [command,...words]=args.filter(a=>!['--json','--map'].includes(a));
const key=words.join(' ');
const rows=assetIndex();
const print=value=>console.log(JSON.stringify(value,null,json?0:2));
const row=rows.find(r=>r.id===key || r.symbol===key);
const summary=({kind,id,symbol,source})=>({kind,id,symbol,source});
const internalCode=symbol=>[
  "import { "+symbol+" } from './src/world/assets/index.js';",
  "import { internalInputs } from './scripts/lib/asset-examples.mjs';",
  "const {spec,sinks,mesh}=internalInputs('"+symbol+"');",
  symbol+"(spec,sinks);",
  "console.log(mesh.indices.length/3);",
].join('\n');
function describe(item) {
  const {kind,id,symbol,definition}=item;
  const refs=references(symbol);
  if(kind!=='helper') refs.tests.push('scripts/verify-asset-authoring.mjs');
  const sample=kind==='public'?exampleMap(id).assets[0]:kind==='internal'?internalCode(symbol):helperExample(symbol);
  const units='米，弧度，Y 向上。地图包 +yaw 将 +X 转向 −Z。';
  const origin=kind==='public' ? ('y' in definition.parameters?'立面底边中心，y 是离地高度。':'放置点取地面高程，朝向及净空见 description。')
    : symbol==='emitLeapingCarp'?'水位为 y，保留雕塑原有 +yaw 从 +X 转向 +Z。':'坐标依该函数的局部约定，见签名和调用。';
  return {...item,units,origin,example:sample,
    terrain:id==='park-bench'?'groundAt 取脚部四角，地图包适配为相对高差，最后统一抬升。':undefined,
    recipe:kind==='internal'?recipes[symbol].toString():undefined,...refs,
    verify:kind==='helper'?'node scripts/verify-asset-authoring.mjs':'node scripts/assets.mjs check '+id};
}

let input;
function checkFile(file) {
  const text=readFileSync(file==='-'?0:file,'utf8').replace(/^\uFEFF/,'');
  if (Buffer.byteLength(text)>mapAuthoringLimits.bytes) throw Error('地图超过字节限制');
  const data=JSON.parse(text);
  const pack=data?.format!==undefined ? data : {...starter(),assets:[data],assetVersion:mapAssetDefinitions[data?.id]?.since??1};
  input=pack;
  const reports=inspectMap(JSON.stringify(pack));
  for (const [i,spec] of (pack.assets??[]).entries()) {
    const fields=mapAssetDefinitions[spec.id].parameters;
    for (const name of Object.keys(spec)) {
      if(name==='id'||name==='collides'||Object.hasOwn(fields,name)) continue;
      reports[i].issues.push({code:'FIELD',asset:spec.id,part:'assets['+i+'].'+name,input:spec,
        actual:name,expected:Object.keys(fields),hint:'移除地图包会忽略的属性，按 describe 查看可调参数。'});
    }
  }
  return reports;
}

function check() {
  const results=[];
  if(key==='-'||key.endsWith('.json')) results.push(...checkFile(key));
  else {
    const entries=key==='all'?rows.filter(r=>r.kind!=='helper'):[row];
    for(const item of entries) {
      if(!item||item.kind==='helper') throw Error('请指定资产 ID、发射器名或地图文件。');
      input=item.kind==='public'?exampleMap(item.id):{id:item.symbol};
      if(item.kind==='public') results.push(...inspectMap(JSON.stringify(input)));
      else results.push(internalSample(item.symbol).report);
    }
  }
  let cases=0;
  const checked=new Set();
  for(const report of results) {
    if(checked.has(report.asset)) continue;
    checked.add(report.asset);
    const probes=probeStructure(report.asset);
    cases+=probes.cases;
    report.issues.push(...probes.issues);
  }
  const issues=results.flatMap(r=>r.issues);
  const ok=issues.length===0;
  if(json) print({ok,count:results.length,cases,results});
  else if(!ok) print(issues);
  else if(results.length===1) print({...results[0],cases});
  else console.log(results.length+' 个资产的网格和足迹校验通过，另验 '+cases+' 个结构场景');
  if(!ok) process.exitCode=1;
}

try {
  if(args.includes('--map') && (command!=='example'||row?.kind!=='public')) throw Error('--map 仅用于公开资产的 example。');
  if(!command||command==='--help'||command==='help') console.log(usage);
  else if(command==='search') {
    const matches=search(rows,key).map(summary);
    if(json) print(matches);
    else console.log(matches.map(r=>[r.kind,r.id,r.symbol===r.id?'':r.symbol,r.source].join('\t')).join('\n')||'没有匹配项');
  } else if(command==='check') check();
  else if(!row) throw Error('未找到 '+key+'，请先用 search 查询。');
  else if(command==='preview' && row.kind!=='helper') {
    const {writeAssetPreview}=await import('./lib/asset-preview.mjs');
    const path=await writeAssetPreview(row);
    if(json) print({path}); else console.log(path);
  }
  else if(command==='describe') print(describe(row));
  else if(command==='example' && row.kind==='public'){
    const map=exampleMap(row.id);
    print(args.includes('--map')?map:map.assets[0]);
  } else if(command==='example' && row.kind==='helper' && !args.includes('--map') && helperExample(row.symbol)) {
    const code=helperExample(row.symbol);
    if(json) print({kind:row.kind,code}); else console.log(code);
  } else if(command==='example' && row.kind==='internal' && !args.includes('--map')) {
    if(json) print({kind:row.kind,code:internalCode(row.symbol)});
    else console.log(internalCode(row.symbol));
  } else throw Error('只有 public 资产可以导出地图。基础函数请用 describe 查看签名和调用。\n'+usage);
} catch(error) {
  const i=Number(error.path?.match(/^assets\[(\d+)\]/)?.[1]??0);
  const spec=input?.assets?.[i]??input;
  const asset=spec?.id??key;
  const part=error.path??command;
  const field=part?.split('.').at(-1);
  const problem={code:error.path?'MAP_PACKAGE':'INPUT',asset,part,input:spec??key,actual:spec?.[field]??null,
    expected:mapAssetDefinitions[asset]?.parameters?.[field]??error.message,
    hint:error.message+' · '+(Object.hasOwn(mapAssetDefinitions,asset)?'node scripts/assets.mjs describe '+asset:'node scripts/assets.mjs search public')};
  print({ok:false,issues:[problem]});
  process.exitCode=1;
}
