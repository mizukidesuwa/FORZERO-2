import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { internalSample } from './asset-examples.mjs';
import { exampleMap, inspectPlacement } from '../../src/ui/asset-inspection.js';
import { parseMapPackage } from '../../src/world/map-package-format.js';
import { createMapPackageScene } from '../../src/world/map-package-scene.js';

const root=resolve(import.meta.dirname,'../..');

export async function previewHtml(item) {
  let sample;
  if(item.kind==='public') {
    const map=exampleMap(item.id);
    const pack=parseMapPackage(JSON.stringify(map));
    sample=inspectPlacement(createMapPackageScene(pack),0,pack.assets[0]);
  } else sample=internalSample(item.symbol);
  const script = await previewScript();
  const data=JSON.stringify(sample).replaceAll('<','\\u003c');
  return '<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'+
    '<title>FORZERO · '+item.id+'</title><body style="background:#131b19"><script id="sample" type="application/json">'+data+
    '</script><script>'+script.replace(/<\/script/gi,'<\\/script')+'</script></body></html>';
}

export async function writeAssetPreview(item) {
  const directory=resolve(root,'asset-preview');
  await mkdir(directory,{recursive:true});
  const path=resolve(directory,item.id+'.html');
  await writeFile(path,await previewHtml(item));
  return path;
}

// The portable kit carries this browser bundle so preview works without npm.
export async function previewScript() {
  try {
    return await readFile(new URL('./preview-browser.js', import.meta.url), 'utf8');
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }
  const { build } = await import('esbuild');
  const script=await build({absWorkingDir:root,stdin:{resolveDir:root,
    contents:"import {showAssetPreview} from './src/ui/asset-preview.js';showAssetPreview(JSON.parse(document.getElementById('sample').textContent),undefined,true);"},
    bundle:true,write:false,target:'es2022',format:'iife',legalComments:'none'});
  return script.outputFiles[0].text;
}
