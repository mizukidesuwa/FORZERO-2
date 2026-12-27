// @ts-check
import {readFileSync,statSync,mkdirSync,writeFileSync,renameSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {join,resolve,relative} from 'node:path';
import {TextDecoder} from 'node:util';
import {parseMapPackage} from '../src/world/map-package-format.js';
import {mapAuthoringLimits,trafficMapPackageVersion} from '../src/data/map-authoring.js';
import {compileScene} from './native/compile.mjs';
import {stockBike} from './native/bike.mjs';

// The independent ZIP can target a built checkout via FORZERO_ROOT.
const root=resolve(process.env.FORZERO_ROOT || resolve(import.meta.dirname,'../../..'));
function convert(file,convertOnly) {
  if(statSync(file).size>mapAuthoringLimits.bytes+3) throw Error('地图超过字节限制');
  const text=new TextDecoder('utf-8',{fatal:true}).decode(readFileSync(file));
  const pack=parseMapPackage(text);
  // A mesh and world alone omit traffic and author-supplied lighting.
  if(!convertOnly && (pack.schemaVersion===trafficMapPackageVersion ||
      Object.hasOwn(JSON.parse(text),'lightingTransfer'))) return resolve(file);
  if (pack.id==='tai-tam-tuk') {
    // The supplied Hong Kong example may be previewed, never overlaid on the official map.
    pack.id='preview-tai-tam-tuk';
    console.log('大潭笃示例使用独立试骑 ID '+pack.id);
  }
  const stock=join(root,'assets/maps/tai-tam-tuk/scene.fzmesh');
  if (!statSync(stock,{throwIfNoEntry:false})?.isFile())
    throw Error('需要已构建的二代源码目录。请设置 FORZERO_ROOT 并确认已恢复官方场景。');
  const bike=stockBike(stock);
  const {mesh,world,entries,spawns,data}=compileScene(pack,bike);
  const dir=join(root,'build/map-preview','map-'+pack.id);
  mkdirSync(dir,{recursive:true});
  for(const [name,bytes] of [['world.fzwq',world.buf],['scene.fzmesh',mesh.buf]]) {
    const dest=join(dir,name),tmp=dest+'.'+process.pid+'.tmp';
    writeFileSync(tmp,bytes,{flag:'wx'});
    renameSync(tmp,dest);
  }
  console.log('[OK]',pack.id+'@'+pack.mapRevision,entries.map(e=>e.name).join(','),
    'spawns='+spawns.length,'bridges='+data.bridges.length,'obstacles='+data.footprints.length,dir);
  return relative(root,dir);
}

try {
  const [file,...args]=process.argv.slice(2);
  if(!file || file==='--help') {
    console.log('node scripts/ride.mjs <map.json> [--convert-only] [--preset=reset-1] [--fullscreen]');
    if(!file) process.exitCode=1;
  } else {
    const convertOnly=args.includes('--convert-only');
    const preview=convert(file,convertOnly);
    if(!convertOnly) {
      const exe=join(root,'build',process.platform==='win32'?'FORZERO 2.exe':'FORZERO 2');
      console.log('[CLIENT]',exe);
      const run=spawnSync(exe,['--preview-map='+preview,
        '--save-dir=build/map-preview/sessions/compat',...args],{cwd:root,stdio:'inherit'});
      if(run.error) throw run.error;
      process.exitCode=run.status??1;
    }
  }
} catch(error) {
  console.error('[map-preview]',error.message);
  process.exitCode=1;
}
